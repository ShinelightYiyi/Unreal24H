#include "AuthoringController.h"

using AuthoringCase::EKind;

void FAuthoringController::ResetTrace()
{
    Trace.Reset();
    Playback.Frames.Reset();
    Case.bPlayer=false;
    Case.Frame=0;
}

bool FAuthoringController::PlayerPreview()
{
    if (Playback.Frames.IsEmpty() && !Simulate()) return false;
    Case.Frame=0;
    Case.bPlayer=true;
    Page=EWorkbenchPage::Case;
    return true;
}

void FAuthoringController::FocusCase(FName Kind,FName Id,FName Option)
{
    const auto& D=*Data();
    if ((Kind!="Characters" && Kind!="Events" && Kind!="Clues") || !Table(D,Kind)->GetRowMap().Contains(Id)) return;
    Case.Table=Kind;
    Case.Row=Id;
    Case.bPlayer=false;
    Case.Port={EKind::Bag};
    Page=EWorkbenchPage::Case;
    if (Kind=="Characters") Case.Person=Id;
    if (Kind=="Clues") Case.Clue=Id;
    const auto Graph=AuthoringCase::Build(D);
    int32 Best=-1;
    for (const AuthoringCase::FEdge& Edge : Graph.Edges)
    {
        if (Kind=="Events" && Edge.Event!=Id) continue;
        if (Kind=="Clues" && Edge.Clue!=Id) continue;
        if (Kind=="Characters" && Edge.Person!=Id) continue;
        if (Edge.Kind==EKind::Match || Edge.Kind==EKind::Support) continue;
        const int32 Score=(!Option.IsNone() && Edge.Option==Option ? 4 : 0) +
            (Edge.Clue==Case.Clue ? 2 : 0) + (Edge.Kind!=EKind::Require ? 1 : 0);
        if (Score>Best) {Best=Score; Case.Port=Edge;}
    }
    if (Best>=0 && Kind!="Clues") Case.Clue=Case.Port.Clue;
    if (Kind=="Characters")
        for (const auto& Edge : Graph.Edges)
            if (Edge.Person==Id && Edge.Kind==EKind::Match && D.Clue(Edge.Clue))
            { Case.Clue=Edge.Clue; break; }
    if (const auto* Clue=D.Clue(Case.Clue); Kind!="Characters" && Clue &&
        !Clue->MatchPersonIds.Contains(Case.Person) && !Clue->MatchPersonIds.IsEmpty())
        Case.Person=Clue->MatchPersonIds[0];
    Normalize();
}

bool FAuthoringController::SetRelation(FName Clue,FName Person,EKind Kind,bool bConnect)
{
    const auto* Row=Data()->Clue(Clue);
    if (Case.bPlayer || !Row || !Data()->Person(Person) || (Kind!=EKind::Match && Kind!=EKind::Support)) return false;
    if (bConnect && !Row->bCanPin)
    {
        Message(TEXT("这份材料仅供阅读。先开启允许匹配，再编辑人物关系。"),true);
        return false;
    }
    return Edit([=](UShiftSettings& D){
        auto* Target=D.Clues->FindRow<FCaseClueRow>(Clue,TEXT("CaseRelation"));
        auto& List=Kind==EKind::Match ? Target->MatchPersonIds : Target->Supports;
        if (bConnect) List.AddUnique(Person);
        else List.Remove(Person);
    });
}

bool FAuthoringController::SetPort(const AuthoringCase::FEdge& Port,FName Clue)
{
    if (Case.bPlayer || (!Clue.IsNone() && !Data()->Clue(Clue))) return false;
    const bool bRequired=Port.Kind==EKind::Bag || Port.Kind==EKind::Verify ||
        Port.Kind==EKind::Search || Port.Kind==EKind::Locker;
    if (bRequired && Clue.IsNone())
    {
        Message(TEXT("这是必填入口。请选择另一份材料替换。"),true);
        return false;
    }
    // Resolve both the source and its old value against the new revision before writing.
    return Edit([&](UShiftSettings& D){
        FName* Dest=nullptr;
        if (Port.Kind==EKind::Bag) Dest=&D.BagClue;
        if (Port.Kind==EKind::Hourly && Port.Hour>0 && Port.Hour<=D.HourlyClues.Num()) Dest=&D.HourlyClues[Port.Hour-1];
        if (const auto* E=D.Event(Port.Event))
        {
            auto* Event=D.Events->FindRow<FDeskEventRow>(Port.Event,TEXT("CaseEvent"));
            if (Port.Kind==EKind::Require && !E->IsCallback()) Dest=&Event->RequireClue;
            if (Port.Kind==EKind::Grant || (Port.Kind==EKind::Callback && E->IsCallback())) Dest=&Event->GrantClue;
            if (Port.Kind==EKind::Choice && E->Choices.Contains(Port.Option) && D.Choice(Port.Option))
                Dest=&D.Options->FindRow<FDeskChoiceRow>(Port.Option,TEXT("CaseChoice"))->GrantClue;
        }
        if (D.Person(Port.Person))
        {
            auto* Person=D.Characters->FindRow<FPersonRow>(Port.Person,TEXT("CaseInvestigation"));
            if (Port.Kind==EKind::Verify) Dest=&Person->VerifyClue;
            if (Port.Kind==EKind::Search) Dest=&Person->SearchClue;
            if (Port.Kind==EKind::Locker) Dest=&Person->LockerClue;
        }
        if (Dest && *Dest==Port.Clue) *Dest=Clue;
    });
}

bool FAuthoringController::TogglePersonFlag(bool bTarget)
{
    if (Case.bPlayer || !Data()->Person(Case.Person)) return false;
    return Edit([&](UShiftSettings& D){
        auto* Person=D.Characters->FindRow<FPersonRow>(Case.Person,TEXT("CaseIdentity"));
        bool& Flag=bTarget ? Person->bTarget : Person->bOnFirstCard;
        Flag=!Flag;
    });
}

bool FAuthoringController::ExampleEvidence()
{
    const auto& D=*Data();
    const auto* Paper=D.Clue("Third");
    const auto* Event=D.Event("EVT_PRINT_03");
    const auto* Call=D.Event("Union");
    const auto* Take=D.Choice("TakeSheet");
    if (!Paper || !Event || !Event->Choices.Contains("TakeSheet") || Event->IsRandom() || Event->Hour!=3 ||
        !D.Person("Aaron") || D.Clue("PaperMargin") || !Call || !Call->IsCallback() || !Call->GrantClue.IsNone() ||
        !Take || Take->GrantClue!="Third" || Take->FollowUp!="Union" || (Take->FollowHour!=6 && Take->FollowHour!=5))
    {
        Message(TEXT("示例需要原有第三联、空的旧同事回访奖励和未占用的 PaperMargin。未覆盖现有内容。"),true);
        return false;
    }
    FCaseClueRow Copy=*Paper;
    Copy.Label=TEXT("纸边压痕");
    Copy.Body=TEXT("旧同事送来了第三联的拓印。23 号工卡在纸边留过压痕，看不出是谁拿着它。");
    Copy.bCanPin=true;
    Copy.MatchPersonIds={"Aaron"};
    Copy.Supports.Reset();
    if (!Edit([&](UShiftSettings& DraftData){
        DraftData.Clues->AddRow("PaperMargin",Copy);
        DraftData.Events->FindRow<FDeskEventRow>("Union",TEXT("Example"))->GrantClue="PaperMargin";
        DraftData.Options->FindRow<FDeskChoiceRow>("TakeSheet",TEXT("Example"))->FollowHour=5;
    })) return false;
    FocusCase("Events","Union","TakeSheet");
    SelectEvent("EVT_PRINT_03","TakeSheet");
    Message(TEXT("已在草稿中新增纸边压痕。05:00 旧同事回访发放，可归属亚伦，不能印证指控。一次撤销可还原。"));
    return true;
}
