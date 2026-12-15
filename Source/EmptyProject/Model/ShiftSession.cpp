#include "Model/ShiftSession.h"
#include "Kismet/GameplayStatics.h"

bool UShiftSession::Check()
{
    Problem = Rules ? FString::Join(Rules->CheckRules(), TEXT("  /  ")) : TEXT("缺少 DA_GameSettings");
    return Problem.IsEmpty();
}

void UShiftSession::Configure(UShiftSettings* InSettings)
{
    Model = FShiftModel();
    bSandbox = false;
    Rules = InSettings;
#if WITH_EDITOR
    // Changes made to tables in an open editor apply on the next visit to the menu.
    if (InSettings)
    {
        Rules = DuplicateObject<UShiftSettings>(InSettings,this);
        for (auto* Ref : {&Rules->Items,&Rules->Actions,&Rules->Characters,&Rules->Clues,&Rules->Options,&Rules->Events})
            if (*Ref) *Ref = DuplicateObject<UDataTable>(Ref->Get(),Rules);
    }
#endif
    Model.Data = Rules;
    bResume = false;
    if (!Check() || !UGameplayStatics::DoesSaveGameExist(OfficeSaveSlot,0)) return;
    if (const auto* Old = Cast<UOfficeSave>(UGameplayStatics::LoadGameFromSlot(OfficeSaveSlot,0)))
    {
        Model.Archive = Old->Archive;
        if (Model.Compatible(Old->Run))
        {
            bResume = !Old->Run.State.bEnded;
            return;
        }
    }
    Problem = TEXT("旧存档与当前配置不兼容。开始新一轮将覆盖旧进度。");
}

bool UShiftSession::Start(EShiftMemory Memory, int32 InSeed, bool bTest)
{
    if (bProcessing || !Check()) return false;
    TGuardValue<bool> Guard(bProcessing,true);
    bSandbox = bTest;
    Model.Start(Memory, InSeed);
    Save();
    return true;
}

bool UShiftSession::Resume()
{
    if (!bResume || bProcessing || !Check()) return false;
    TGuardValue<bool> Guard(bProcessing,true);
    const auto* Old = Cast<UOfficeSave>(UGameplayStatics::LoadGameFromSlot(OfficeSaveSlot,0));
    if (!Old || !Model.Compatible(Old->Run)) { Problem = TEXT("存档不可用"); return false; }
    bSandbox = false;
    Model.Run = Old->Run;
    Model.Archive = Old->Archive;
    ++Model.Run.State.Revision;
    FlushHours();
    return true;
}

void UShiftSession::Save()
{
    if (bSandbox) return;
    auto* Out = NewObject<UOfficeSave>(this);
    Out->Run = Model.Run;
    Out->Archive = Model.Archive;
    if (UGameplayStatics::SaveGameToSlot(Out,OfficeSaveSlot,0))
    {
        bResume = !Model.View().bEnded;
        Problem.Reset();
    }
    else Problem = TEXT("未能写入本地存档，请检查磁盘与权限");
}

void UShiftSession::FlushHours()
{
    while (Model.Step())
    {
        Save();
        OnHourResolved.Broadcast(Read().Hour);
    }
}

bool UShiftSession::Execute(const FDeskRequest& Request)
{
    if (bProcessing || !Rules || !Model.Accept(Request)) return false;
    TGuardValue<bool> Guard(bProcessing,true);
    Save();
    FlushHours();
    return true;
}

void UShiftSession::DebugEdit(FName Field, int32 Amount, FName Key)
{
#if !UE_BUILD_SHIPPING
    if (!Rules || !Read().EndHour || bProcessing) return;
    if (Field == "Check") { if (Check()) Problem = TEXT("配置校验通过"); return; }
    bSandbox = true;
    auto& Run = Model.Run;
    auto& S = Run.State;
    ++S.Revision;
    auto Change = [Amount](int32& V){ V = FMath::Clamp(V+Amount,0,100); };
    if (Field == "Food") S.Vitals.Satiety = FMath::Clamp(S.Vitals.Satiety+Amount,1,100);
    if (Field == "Water") Change(S.Vitals.Water);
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
        S.Remaining = 0;
    }
    if (Field == "Event" && Rules->Event(Key))
    {
        S.ActiveEvent = NAME_None;
        Model.Trigger(Key);
    }
    if (Field == "Memory") S.Memory = EShiftMemory((int32(S.Memory)+1)%3);
    if (Field == "Seed") Run.Seed += Amount;
#endif
}
