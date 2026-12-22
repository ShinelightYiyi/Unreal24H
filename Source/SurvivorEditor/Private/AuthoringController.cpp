#include "AuthoringController.h"
#include "AuthoringSimulation.h"
#include "AuthoringSnapshot.h"
#include "Controller/OfficeController.h"
#include "Editor.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"

const TCHAR* FAuthoringController::DefaultPath()
{
    return TEXT("/Game/Survivor/Data/DA_GameSettings.DA_GameSettings");
}

void FAuthoringController::Message(FString Text, bool bIsError)
{
    Notice = MoveTemp(Text);
    bError = bIsError;
}

UDataTable* FAuthoringController::Table(const UShiftSettings& D, FName Kind)
{
    if (Kind == "Events") return D.Events;
    if (Kind == "Options") return D.Options;
    if (Kind == "Actions") return D.Actions;
    if (Kind == "Items") return D.Items;
    if (Kind == "Characters") return D.Characters;
    if (Kind == "Clues") return D.Clues;
    return nullptr;
}

UObject* FAuthoringController::Asset(FName Kind) const
{
    if (!Original.IsValid()) return nullptr;
    if (Kind == "Settings") return Original.Get();
    return Table(*Original,Kind);
}

bool FAuthoringController::Open(UShiftSettings* Source)
{
    FString Error;
    auto* Profile=URoomProfile::LoadDefault();
    if (!Profile) { Message(TEXT("无法载入 DA_RoomProfile"),true); return false; }
    if (!Source || !Draft.Load(Source,Error,Profile))
    {
        Message(Source ? Error : TEXT("无法载入 DA_GameSettings"),true);
        return false;
    }
    Original.Reset(Source);
    Seed = Source->EventRules.FixedSeed;
    Normalize();
    ResetTrace();
    Message(TEXT("编辑草稿与正式资产分离。修改后前往「检查与应用」保存。"));
    return true;
}

FString FAuthoringController::Station(FName Id) const
{
    if (Data() && Data()->Event(Id))
    {
        const auto* E=Data()->Event(Id);
        if (E->IsCallback()) return TEXT("到期回执");
        if (E->Choices.IsEmpty()) return TEXT("即时播报 · 无需操作");
    }
    if (Draft.Room())
        if (const auto* Entry=Draft.Room()->EventStations.Find(Id))
            return *Entry==EDeskStation::Printer ? TEXT("工作桌 / 打印机") : URoomProfile::StationName(*Entry).ToString();
    return TEXT("笔记本 · 默认入口");
}

bool FAuthoringController::Reload()
{
    return Open(Original.Get());
}

void FAuthoringController::Normalize()
{
    auto* D = Data();
    if (!D) return;
    if (auto* Room=Draft.Room())
    {
        if (!Room->FindHotspot(HotspotId) && Room->Hotspots.Num())
        {
            auto* First=Room->Hotspots.FindByPredicate([](const auto& H){return H.Station==EDeskStation::Printer;});
            SelectHotspot(First ? First->ActorId : Room->Hotspots[0].ActorId);
        }
        if (!Room->Cues.Contains(CueId)) CueId=Room->Cues.Num() ? Room->Cues.CreateConstIterator().Key() : NAME_None;
        if (!D->Event(RoomEvent)) RoomEvent=EventId;
    }
    if (!D->Event(EventId))
    {
        auto Keys = D->Events->GetRowNames();
        EventId = Keys.IsEmpty() ? NAME_None : Keys[0];
    }
    const auto* Event = D->Event(EventId);
    if (!Event || !Event->Choices.Contains(OptionId))
        OptionId = Event && Event->Choices.Num() ? Event->Choices[0] : NAME_None;
    auto FirstAvailable=[](const UDataTable* Source,FName Id) -> FName {
        const auto& Rows=Source->GetRowMap();
        if (Rows.Contains(Id)) return Id;
        return Rows.IsEmpty() ? FName() : Rows.CreateConstIterator().Key();
    };
    Case.Clue=FirstAvailable(D->Clues,Case.Clue);
    Case.Person=FirstAvailable(D->Characters,Case.Person);
    if (const auto* Focus=Table(*D,Case.Table)) Case.Row=FirstAvailable(Focus,Case.Row);
    const auto Rows=LibraryRows();
    if (!Rows.Contains(LibraryRow)) LibraryRow=Rows.IsEmpty() ? NAME_None : Rows[0];
}

void FAuthoringController::SelectEvent(FName Id,FName Option)
{
    EventId = Id;
    OptionId = Option;
    Normalize();
    ResetTrace();
    const auto* O = Data()->Choice(OptionId);
    const auto* A = O ? Data()->Action(O->Action) : nullptr;
    if (A) Memory = A->Memory;
}

// One destination per top-level property. Other workspaces own the three seed fields and the fixed-case roster.
FName FAuthoringController::SettingsSection(FName Field)
{
    if (Field=="EventRules" || Field=="StoryVariables") return "Seeds";
    if (Field=="CaseRules") return "CaseSeeds";
    if (Field=="BagClue" || Field=="HourlyClues" || Field=="BackupRosterHour") return "Roster";
    if (Field=="EndHour" || Field=="RulesVersion") return "Shift";
    if (Field=="Seed" || Field=="Power") return "Power";
    if (Field=="Quiz") return "Quiz";
    if (Field=="MatchSanity" || Field=="LowTrust" || Field=="CorrectTrust" || Field=="WrongTrust" ||
        Field=="RewardItem" || Field=="LowSanity" || Field=="LowFailPercent" || Field=="CriticalFailPercent") return "Investigation";
    return "Survival";
}

TArray<FName> FAuthoringController::LibraryRows() const
{
    const auto* D=Data();
    if (!D || (LibrarySection!="Items" && LibrarySection!="Actions")) return {};
    auto Ids=Table(*D,LibrarySection)->GetRowNames();
    if (LibrarySection=="Actions")
        Ids.RemoveAll([D](FName Id){return D->Action(Id)->Verb==EDeskVerb::Option;});
    Ids.Sort(FNameLexicalLess());
    return Ids;
}

void FAuthoringController::SelectLibrary(FName Section,FName Row)
{
    LibrarySection=Section;
    LibraryRow=Row;
    Normalize();
}

bool FAuthoringController::FixedFreeAction(FName Id) const
{
    const auto* D=Data();
    const auto* Row=D->Action(Id);
    if (!Row || !Row->Unrestricted()) return false; // Allow repair of invalid drafts.
    if (Id=="Pin" || Id=="Collect" || Id=="AdjustVoltage") return true;
    if (Row->Verb!=EDeskVerb::Wait) return false;
    for (FName Other:D->Actions->GetRowNames())
    {
        const auto* A=D->Action(Other);
        if (Other!=Id && A->Verb==EDeskVerb::Wait && A->Unrestricted() && A->HasValidDuration()) return false;
    }
    return true;
}

void FAuthoringController::Changed()
{
    Normalize();
    ResetTrace();
    Message(TEXT("已更新草稿，正式资产不变。"));
}

bool FAuthoringController::Edit(TFunctionRef<void(UShiftSettings&)> Change)
{
    if (!Draft.Edit(Change)) return false;
    Changed();
    return true;
}

void FAuthoringController::History(bool bRedo)
{
    if (bRedo ? Draft.Redo() : Draft.Undo()) Changed();
}

bool FAuthoringController::Reorder(int32 Delta)
{
    const auto* E = Data()->Event(EventId);
    if (!E) return false;
    const int32 Index = E->Choices.IndexOfByKey(OptionId);
    if (Index < 0 || !E->Choices.IsValidIndex(Index+Delta)) return false;
    return Edit([&](UShiftSettings& D) {
        D.Events->FindRow<FDeskEventRow>(EventId,TEXT("Reorder"))->Choices.Swap(Index,Index+Delta);
    });
}

bool FAuthoringController::Link(FName Id)
{
    const auto* E = Data()->Event(EventId);
    if (!E || E->IsCallback() || E->Choices.Contains(Id) || !Data()->Choice(Id)) return false;
    if (!Edit([&](UShiftSettings& D){ D.Events->FindRow<FDeskEventRow>(EventId,TEXT("Link"))->Choices.Add(Id); })) return false;
    SelectEvent(EventId,Id);
    return true;
}

bool FAuthoringController::Unlink()
{
    if (OptionId.IsNone()) return false;
    return Edit([&](UShiftSettings& D){
        if (auto* E = D.Events->FindRow<FDeskEventRow>(EventId,TEXT("Unlink"))) E->Choices.Remove(OptionId);
    });
}

bool FAuthoringController::ValidId(const FString& Text)
{
    if (Text.IsEmpty() || Text.Len()>64 || Text.Equals(TEXT("None"),ESearchCase::IgnoreCase)) return false;
    for (TCHAR C : Text) if (!FChar::IsAlnum(C) && C!='_') return false;
    return true;
}

bool FAuthoringController::Duplicate(FName NewId, bool bEvent)
{
    const auto* D = Data();
    const auto* E = D->Event(EventId);
    if (!E || !ValidId(NewId.ToString())) { Message(TEXT("请先填写新 ID，限 64 个字母、数字或下划线。"),true); return false; }
    if (bEvent)
    {
        if (D->Event(NewId)) { Message(TEXT("事件 ID 已存在。"),true); return false; }
        FDeskEventRow Copy = *E;
        Copy.Title += TEXT(" · 副本");
        if (!Copy.IsCallback()) Copy.Chance = 0;
        if (!Edit([&](UShiftSettings& DraftData){ DraftData.Events->AddRow(NewId,Copy); })) return false;
        SelectEvent(NewId);
        Message(TEXT("已复制事件。沿用原选项引用，普通事件默认概率为 0。需要独立调整时请复制分支。"));
        return true;
    }
    if (E->IsCallback() || D->Choice(NewId) || D->Action(NewId))
    {
        Message(TEXT("需要一个未被选项与行动占用的 ID，回访不能添加分支。"),true);
        return false;
    }
    FDeskChoiceRow Option;
    FDeskActionRow Action;
    if (const auto* O = D->Choice(OptionId))
    {
        Option = *O;
        if (const auto* A = D->Action(O->Action)) Action = *A;
    }
    Option.Action = NewId;
    Action.Verb = EDeskVerb::Option;
    Action.Label = Action.Label.IsEmpty() ? TEXT("离开") : Action.Label+TEXT(" · 副本");
    if (!Edit([&](UShiftSettings& Target){
        Target.Actions->AddRow(NewId,Action);
        Target.Options->AddRow(NewId,Option);
        Target.Events->FindRow<FDeskEventRow>(EventId,TEXT("Copy"))->Choices.Add(NewId);
    })) return false;
    SelectEvent(EventId,NewId);
    return true;
}

bool FAuthoringController::CopyContent(FName Kind,FName SourceId,FName NewId)
{
    auto* Source = Table(*Data(),Kind);
    if (!Source || !Source->GetRowMap().Contains(SourceId) || !ValidId(NewId.ToString()) || Source->GetRowMap().Contains(NewId))
    {
        Message(TEXT("请填写未被使用的新 ID，限 64 个字母、数字或下划线。"),true);
        return false;
    }
    if (Kind != "Clues" && Kind != "Items" && Kind != "Characters") return false;
    if (!Edit([&](UShiftSettings& D){
        if (Kind=="Items") { auto Row = *D.Item(SourceId); Row.Initial = Row.InBag = 0; D.Items->AddRow(NewId,Row); }
        if (Kind=="Characters") { auto Row = *D.Person(SourceId); Row.bTarget = Row.bOnFirstCard = false; D.Characters->AddRow(NewId,Row); }
        if (Kind=="Clues") { auto Row = *D.Clue(SourceId); D.Clues->AddRow(NewId,Row); }
    })) return false;
    if (Kind=="Items") SelectLibrary(Kind,NewId);
    Message(TEXT("已复制。请核对来源、人物归属和物品投放量。"));
    return true;
}

bool FAuthoringController::Example()
{
    const auto* E = Data()->Event("EVT_PRINT_03");
    const auto* O = Data()->Choice("TakeSheet");
    if (!E || !E->Choices.Contains("TakeSheet") || !O || O->FollowUp != "Union")
    {
        Message(TEXT("当前配置没有《第三联》取纸与旧同事回访的关联，示例未修改草稿。"),true);
        return false;
    }
    SelectEvent("EVT_PRINT_03","TakeSheet");
    Page = EWorkbenchPage::Flow;
    const bool bChanged = Edit([](UShiftSettings& D){
        D.Options->FindRow<FDeskChoiceRow>("TakeSheet",TEXT("Example"))->FollowHour = 5;
    });
    Message(TEXT("练习配置 · 旧同事改在 05:00 回访。可试跑、撤销或检查差异。"));
    return bChanged;
}

TArray<FString> FAuthoringController::Problems() const
{
    auto Errors = Draft.Validate();
    if (Draft.Room())
    {
        // Recheck bindings on the current map, even if the author moved or renamed an actor.
        FRoomCatalog Current;
        Current.Read();
        Errors.Append(Current.Check(*Draft.Room()));
    }
    if (!Data()) return Errors;
    const auto& D=*Data();
    if (D.BackupRosterHour < 0 || D.BackupRosterHour > 24)
        Errors.Add(TEXT("BackupRosterHour  名单时刻应在 0 至 24 之间"));
    if (D.RulesVersion < 1) Errors.Add(TEXT("RulesVersion  规则版本应为正整数"));
    if (D.CorrectTrust>MAX_int32-100 || D.WrongTrust>MAX_int32-100)
        Errors.Add(TEXT("举报后信任值会溢出，请降低信任奖励。"));
    for (FName Id : Data()->Events->GetRowNames())
    {
        const auto* E = Data()->Event(Id);
        if (E->Title.TrimStartAndEnd().IsEmpty()) Errors.Add(Id.ToString()+TEXT("  缺少事件标题"));
        TSet<FName> Seen;
        for (const FName Key : E->Choices)
        {
            if (Seen.Contains(Key)) Errors.Add(Id.ToString()+TEXT("  重复选项  ")+Key.ToString());
            Seen.Add(Key);
            const auto* Choice = Data()->Choice(Key);
            const auto* A = Choice ? Data()->Action(Choice->Action) : nullptr;
            if (A && A->Label.TrimStartAndEnd().IsEmpty()) Errors.Add(Key.ToString()+TEXT("  缺少选项文字"));
        }
    }
    return Errors;
}

bool FAuthoringController::Simulate()
{
    ResetTrace();
    const auto Errors = Problems();
    if (!Errors.IsEmpty()) { Message(Errors[0],true); Trace = FString::Join(Errors,TEXT("\n")); return false; }
    Trace = AuthoringSimulation::Run(Draft.Get(),EventId,OptionId,Memory,Seed,Sanity,bBlackout,bFullDay,&Playback);
    if (Playback.Frames.IsEmpty()) { Message(TEXT("未生成可用轨迹，请检查试跑事件与设置。"),true); return false; }
    Message(TEXT("已试跑草稿。仅使用隔离模型，不写玩家存档。"));
    return true;
}

bool FAuthoringController::Save()
{
    const auto Errors = Problems();
    if (!Errors.IsEmpty()) { Message(Errors[0],true); return false; }
    if (GEditor && GEditor->PlayWorld) { Message(TEXT("请先结束 PIE 再应用。"),true); return false; }
    FString Reason;
    if (!Draft.Apply(Reason)) { Message(Reason,true); return false; }
    Changed();
    Message(TEXT("已保存到 UE 资产并重新读取。重新开始班次以使用新规则。"));
    return true;
}

bool FAuthoringController::Export()
{
    const auto Errors = Problems();
    if (!Errors.IsEmpty()) { Message(Errors[0],true); return false; }
    const auto Dir = FPaths::ProjectSavedDir()/TEXT("Authoring");
    IFileManager::Get().MakeDirectory(*Dir,true);
    const auto Path = Dir/TEXT("Draft.json");
    const auto Json = AuthoringSnapshot::Export(*Data(),Draft.Room());
    const bool bOK = !Json.IsEmpty() && FFileHelper::SaveStringToFile(Json,*Path,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    Message(bOK ? TEXT("已导出只读快照 · Saved/Authoring/Draft.json（含案件答案）") : TEXT("快照写入失败"),!bOK);
    return bOK;
}
