#include "AuthoringController.h"

FCaseSlice FAuthoringController::CaseSlice(const AuthoringCase::FGraph& Graph) const
{
    using AuthoringCase::EKind;
    using FLink=AuthoringCase::FEdge;
    const auto& D=*Data();
    FCaseSlice Out;
    auto Include=[&](FName Clue){
        if (D.Clue(Clue)) Out.Clues.AddUnique(Clue);
    };
    auto Same=[](const FLink& L,const FLink& R){
        return L.Kind==R.Kind && L.Event==R.Event && L.Person==R.Person && L.Option==R.Option &&
            (L.Kind!=EKind::Hourly || L.Hour==R.Hour);
    };
    auto Add=[&](const FLink& Edge){
        if (Out.Ports.ContainsByPredicate([&](const FLink& P){return Same(P,Edge);})) return;
        const int32 Idx=Out.Ports.Add(Edge);
        if (Same(Case.Port,Edge)) Out.Selected=Idx;
        Include(Edge.Clue);
    };
    // Preserve vacant slots for wiring without creating phantom links in the exported graph.
    if (Case.Table=="Events")
    {
        if (const auto* E=D.Event(Case.Row))
        {
            if (!E->IsCallback())
            {
                const int32 Hour=E->IsRandom() ? INDEX_NONE : E->Hour;
                Add({EKind::Grant,E->GrantClue,{},Case.Row,{},Hour});
                for (FName Id : E->Choices)
                {
                    auto* Opt=D.Choice(Id);
                    if (!Opt) continue;
                    const auto* A=D.Action(Opt->Action);
                    const int32 Due=A && A->HasValidDuration() && Hour>=0 && Hour<24 ? Hour+A->Hours : -1;
                    Add({EKind::Choice,Opt->GrantClue,{},Case.Row,Id,Due});
                    if (const auto* Later=D.Event(Opt->FollowUp); Later && !Later->GrantClue.IsNone())
                        Add({EKind::Callback,Later->GrantClue,{},Opt->FollowUp,Id,Opt->FollowHour});
                }
                if (E->bHoldBrief)
                    for (int32 H=1;H<=D.HourlyClues.Num() && H<24;++H)
                        if (E->AllowsHour(H)) Add({EKind::Hourly,D.HourlyClues[H-1],{},{},{},H});
                Add({EKind::Require,E->RequireClue,{},Case.Row,{},Hour});
            }
            else
            {
                for (FName Id : D.Options->GetRowNames())
                {
                    const auto* Opt=D.Choice(Id);
                    if (Opt && Opt->FollowUp==Case.Row)
                        Add({EKind::Callback,E->GrantClue,{},Case.Row,Id,Opt->FollowHour});
                }
                if (Out.Ports.IsEmpty()) Add({EKind::Callback,E->GrantClue,{},Case.Row});
            }
        }
    }
    else
    {
        if (Case.Table=="Characters")
        {
            if (auto* P=D.Person(Case.Row))
            {
                Add({EKind::Verify,P->VerifyClue,Case.Row});
                Add({EKind::Search,P->SearchClue,Case.Row});
                Add({EKind::Locker,P->LockerClue,Case.Row});
                for (const FLink& Edge : Graph.Edges)
                    if (Edge.Person==Case.Row) Include(Edge.Clue);
            }
        }
        else if (const auto* Paper=D.Clue(Case.Row))
        {
            Include(Case.Row);
            if (const auto* Group=Graph.SourceGroups.Find(Paper->SourceId))
                for (FName Id : *Group) Include(Id);
        }
        for (const FLink& Edge : Graph.Edges)
            if (Out.Clues.Contains(Edge.Clue) && Edge.Kind!=EKind::Match && Edge.Kind!=EKind::Support) Add(Edge);
    }
    Include(Case.Clue);
    if (Out.Selected==INDEX_NONE && Out.Ports.Num())
    {
        Out.Selected=Out.Ports.IndexOfByPredicate([&](const FLink& E){return E.Clue==Case.Clue;});
        if (Out.Selected==INDEX_NONE) Out.Selected=0;
    }
    return Out;
}

// A projection of possible pins, not a verdict. Count only evidence held
// together while the suspect is known and the shift is still playable.
FCaseCoverage FAuthoringController::Coverage(FName Person) const
{
    FCaseCoverage Result;
    if (!Data() || !Data()->Person(Person)) return Result;
    auto Count=[&](const TArray<FName>& Clues,int32& All,int32& Supporting){
        TSet<FName> Sources,Reasons;
        for (FName Id : Clues)
        {
            const auto* Row=Data()->Clue(Id);
            if (!Row || !Row->bCanPin || Row->SourceId.IsNone() || !Row->MatchPersonIds.Contains(Person)) continue;
            Sources.Add(Row->SourceId);
            if (Row->Supports.Contains(Person)) Reasons.Add(Row->SourceId);
        }
        All=Sources.Num();
        Supporting=Reasons.Num();
    };
    Count(Data()->Clues->GetRowNames(),Result.Sources,Result.Supporting);
    for (const auto& Frame : Playback.Frames)
    {
        if (Frame.bEnded || !Frame.People.Contains(Person)) continue;
        Count(Frame.Evidence,Result.Observed,Result.ObservedSupporting);
        if (Result.PairHour==INDEX_NONE && Result.Observed>=2) Result.PairHour=Frame.Hour;
        if (Result.CorroboratedHour==INDEX_NONE && Result.ObservedSupporting>=2) Result.CorroboratedHour=Frame.Hour;
    }
    return Result;
}
