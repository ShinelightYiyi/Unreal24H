#include "Model/ShiftSession.h"
#include "Kismet/GameplayStatics.h"

namespace
{
    bool IsRoomRehearsal()
    {
#if WITH_EDITOR
        FString Token;
        return FParse::Value(FCommandLine::Get(),TEXT("RoomPreview="),Token);
#else
        return false;
#endif
    }
}

bool UShiftSession::Check()
{
    Problem = Rules ? FString::Join(Rules->CheckRules(), TEXT("  /  ")) : TEXT("缺少 DA_GameSettings");
    return Problem.IsEmpty();
}

void UShiftSession::BindScene(UShiftSettings* InSettings)
{
    if (!HasRun()) Configure(InSettings);
    else if (!bProcessing) ++Model.Run.State.Revision; // Discard requests belonging to the previous controller.
}

void UShiftSession::Configure(UShiftSettings* InSettings)
{
    if (bProcessing || HasRun()) return;
    TGuardValue<bool> Guard(bProcessing,true);
    bSandbox = bResume = bUnsaved = false;
    ConsumedCues.Reset();
    Model = FShiftModel();
    NextTestSeed.Reset();
    Rules = InSettings;
#if WITH_EDITOR
    // Changes made to tables in an open editor apply on the next visit to the menu.
    if (InSettings)
    {
        Rules = DuplicateObject<UShiftSettings>(InSettings,this);
        for (auto* Ref : {&Rules->Items,&Rules->Actions,&Rules->Options,&Rules->Events})
            if (*Ref) *Ref = DuplicateObject<UDataTable>(Ref->Get(),Rules);
    }
#endif
    Model.Data = Rules;
    SaveSerial = 0;
    if (!Check()) return;
    if (IsRoomRehearsal()) { bSandbox=true; return; }
    if (const auto* Old = LoadLatest())
    {
        SaveSerial = Old->SaveSerial;
        Model.Archive = Old->Archive;
        Model.Archive.Keepsakes.Reset();
        if (Model.Compatible(Old->Run)) bResume = !Old->Run.State.bEnded;
        else Problem = TEXT("本轮配置已改变，无法继续上次值班。已保留有效的跨轮档案。");
    }
}

UOfficeSave* UShiftSession::LoadLatest()
{
    // Alternate checkpoints. Never write over the most recent successful save.
    UOfficeSave* Latest = nullptr;
    bool bInvalid = false;
    for (int32 Index : {1,2})
    {
        const FString Slot = SlotFor(Index);
        if (!UGameplayStatics::DoesSaveGameExist(Slot,0)) continue;
        auto* Old = Cast<UOfficeSave>(UGameplayStatics::LoadGameFromSlot(Slot,0));
        if (!Old || Old->SchemaVersion != CurrentSchema || Old->SaveSerial <= 0 ||
            Old->SaveSerial == MAX_int64 || SlotFor(Old->SaveSerial) != Slot || !Model.Compatible(Old->Archive))
        {
            bInvalid = true;
            continue;
        }
        if (!Latest || Old->SaveSerial > Latest->SaveSerial) Latest = Old;
    }
    if (bInvalid)
        Problem = Latest ? TEXT("一份存档不可用，已读取另一份有效进度。") : TEXT("无法读取存档，请保留备份后再开始。");
    return Latest;
}

bool UShiftSession::LeaveToMenu(UShiftSettings* InSettings)
{
    if (bProcessing || !RetrySave()) return false;
    LastRevision = FMath::Max(LastRevision,Read().Revision);
    Model.Run = FShiftRun();
    Configure(InSettings);
    return true;
}

bool UShiftSession::Start(EShiftMemory Memory, int32 InSeed, bool bTest, FShiftResult* Opening, FShiftOpening Options)
{
    if (bProcessing || bUnsaved || (HasRun() && !bTest) || !Check() || Memory > EShiftMemory::Operator) return false;
    TGuardValue<bool> Guard(bProcessing,true);
    bSandbox = bTest || IsRoomRehearsal();
    ConsumedCues.Reset();
    auto Initial = Model.Start(Memory, InSeed, Options);
    if (!Initial.bAccepted) { Problem=Initial.Reason; return false; }
    NextTestSeed.Reset();
    Initial.SaveStatus = Save();
    if (Opening) *Opening = MoveTemp(Initial);
    return true;
}

bool UShiftSession::Resume()
{
    if (!bResume || HasRun() || bProcessing || !Check()) return false;
    TGuardValue<bool> Guard(bProcessing,true);
    const auto* Old = LoadLatest();
    if (!Old || !Model.Compatible(Old->Run) || Old->Run.State.bEnded) { bResume = false; return false; }
    bSandbox = false;
    SaveSerial = Old->SaveSerial;
    Model.Run = Old->Run;
    Model.RestoreCases();
    Model.RefreshPower();
    Model.Archive = Old->Archive;
    Model.Archive.Keepsakes.Reset();
    ConsumedCues = Old->ConsumedCues;
    Model.Run.State.Revision = FMath::Max(LastRevision,Read().Revision) + 1;
    return true;
}

EShiftSaveStatus UShiftSession::Save()
{
    if (bSandbox) return EShiftSaveStatus::Sandbox;
    auto* Out = NewObject<UOfficeSave>(this);
    Out->SchemaVersion = CurrentSchema;
    Out->SaveSerial = SaveSerial + 1;
    Out->Run = Model.Run;
    Out->Archive = Model.Archive;
    Out->ConsumedCues = ConsumedCues;
    bUnsaved = false;
#if WITH_DEV_AUTOMATION_TESTS
    bUnsaved = bFailSaveForTest;
#endif
    if (!bUnsaved) bUnsaved = !UGameplayStatics::SaveGameToSlot(Out,SlotFor(Out->SaveSerial),0);
    if (bUnsaved)
    {
        Problem = TEXT("当前进度尚未保存。请检查磁盘与权限，随后重试保存。");
        return EShiftSaveStatus::Failed;
    }
    SaveSerial = Out->SaveSerial;
    bResume = !Model.View().bEnded;
    Problem.Reset();
    return EShiftSaveStatus::Saved;
}

bool UShiftSession::RetrySave()
{
    if (!bUnsaved) return true;
    if (!HasRun() || bProcessing || bSandbox) return false;
    TGuardValue<bool> Guard(bProcessing,true);
    return Save() == EShiftSaveStatus::Saved;
}

void UShiftSession::ConsumeCue(FName CueId)
{
    if (bProcessing || !HasRun() || CueId.IsNone() || ConsumedCues.Contains(CueId)) return;
    TGuardValue<bool> Guard(bProcessing,true);
    ConsumedCues.Add(CueId);
    Save();
}

FDeskRequest UShiftSession::MakeRequest(FName Action, FName Subject, FName Evidence) const
{
    return {Action,Subject,Evidence,Read().Revision,Read().RunId};
}

FShiftResult UShiftSession::Execute(const FDeskRequest& Request)
{
    if (bProcessing || !Rules || !HasRun())
    {
        FShiftResult Out;
        Out.Reason = TEXT("当前无法受理行动。");
        return Out;
    }
    TGuardValue<bool> Guard(bProcessing,true);
    FShiftResult Result = Model.Execute(Request);
    if (!Result.bAccepted) return Result;
    Result.SaveStatus = Save();
    // Publish only the final snapshot. Reentrant submissions are denied until publication ends.
    OnCommitted.Broadcast(Result);
    for (const auto& Fact : Result.Facts)
        if (Fact.Type == EShiftFact::HourAdvanced) OnHourResolved.Broadcast(Fact.Hour);
    return Result;
}

void UShiftSession::DebugEdit(FName Field, int32 Amount, FName Key)
{
#if !UE_BUILD_SHIPPING
    if (!Rules || !Read().EndHour || bProcessing || bUnsaved) return;
    if (Field == "Check") { if (Check()) Problem = TEXT("配置校验通过"); return; }
    bSandbox = true;
    auto& Run = Model.Run;
    auto& S = Run.State;
    ++S.Revision;
    auto Change = [Amount](int32& V){ V = FMath::Clamp(V+Amount,0,100); };
    if (Field == "Food") S.Vitals.Satiety = FMath::Clamp(S.Vitals.Satiety+Amount*.5f,.5f,Rules->Initial.Satiety);
    if (Field == "Water") S.Vitals.Water = FMath::Clamp(S.Vitals.Water+Amount*.5f,0.f,Rules->Initial.Water);
    if (Field == "Trust") Change(S.Vitals.Trust);
    if (Field == "Sanity") Change(S.Vitals.Sanity);
    if (Field == "Item" && Rules->Item(Key)) Change(S.Stock.FindOrAdd(Key));
    if (Field == "Hour")
    {
        S.Hour = FMath::Clamp(S.Hour+Amount,0,S.EndHour-1);
        S.PendingConsult.Reset();
        S.Promises.Reset();
        Run.HeardThisHour = S.ActiveEvent = NAME_None;
        Run.Queue.Reset();
    }
    if (Field == "Event" && Rules->Event(Key))
    {
        S.ActiveEvent = NAME_None;
        Model.DebugTrigger(Key);
    }
    if (Field == "Memory") S.Memory = EShiftMemory((int32(S.Memory)+1)%3);
    // A new seed takes effect on restart only. Never rewrite the active plan in place.
    if (Field == "Seed") NextTestSeed = int32(FMath::Clamp<int64>(int64(RestartSeed())+Amount,MIN_int32,MAX_int32));
    Model.RefreshPower();
    FShiftResult Ignored;
    Model.RevealCases(Ignored);
#endif
}
