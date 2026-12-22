#include "Model/ShiftModel.h"

bool FShiftModel::Compatible(const FShiftArchive& Candidate) const
{
    // Pre-v7 archive IDs are historical only. No evidence may be carried into a new cast.
    return Data && Candidate.Completed>=0;
}

bool FShiftModel::Compatible(const FShiftRun& R) const
{
    const auto& S = R.State;
    if (!Data || Data->RulesVersion != R.RulesVersion || S.EndHour != (S.bFullDay ? 24 : Data->EndHour) ||
        !S.RunId.IsValid() || S.CommitNo < 0 || S.Revision <= 0 || R.NextDeliveryId < 1 ||
        S.Hour < 0 || S.Hour > S.EndHour ||
        S.bEnded != (S.bDead || S.Hour == S.EndHour) || S.bDead != (S.Vitals.Satiety == 0) ||
        (S.bEnded && (!S.ActiveEvent.IsNone() || !R.Queue.IsEmpty()))) return false;
    if (S.Memory > EShiftMemory::Operator) return false;
    if (!S.Vitals.IsValid() || S.Vitals.Satiety>Data->Initial.Satiety || S.Vitals.Water>Data->Initial.Water) return false;
    if (!R.CasePlan.Compatible(Data->CaseRules,R.Seed)) return false;
    FCaseFiles Files;
    Files.Build(R.CasePlan,Data->CaseRules);
    if (!Files.ValidDisclosure(*Data,R)) return false;
    if (!R.EventPlan.Compatible(*Data,R.Seed) || !FStoryVariables::Compatible(*Data,R.StoryValues)) return false;
    TSet<FName> Seen;
    for (FName Id : R.Seen)
    {
        if (!Data->Event(Id) || Seen.Contains(Id)) return false;
        Seen.Add(Id);
    }
    for (FName Id : R.Excluded)
    {
        if (Seen.Contains(Id) || !Data->Event(Id) || Data->Event(Id)->IsCallback()) return false;
        Seen.Add(Id);
    }
    for (const auto& Pair:R.EventChoices)
        if (!R.Seen.Contains(Pair.Key) || !Data->Event(Pair.Key)->Choices.Contains(Pair.Value) ||
            Pair.Key==S.ActiveEvent) return false;
    for (FName Id:R.FailedEvents)
        if (!R.EventChoices.Contains(Id) || !Data->Choice(R.EventChoices.FindRef(Id)) ||
            !Data->Choice(R.EventChoices.FindRef(Id))->bSanityRisk) return false;
    if (!S.ActiveEvent.IsNone() && (!R.Seen.Contains(S.ActiveEvent) ||
        Data->Event(S.ActiveEvent)->Choices.IsEmpty())) return false;
    for (FName Id : R.Verified) if (!S.People.Contains(Id)) return false;
    for (FName Id : R.Redeemed) if (!S.People.Contains(Id)) return false;
    if (!R.HeardThisHour.IsNone() && !S.People.Contains(R.HeardThisHour)) return false;
    for (const auto& Entry : S.Depth)
        if (!S.People.Contains(Entry.Key) || Entry.Value < 1 || Entry.Value > 2) return false;
    for (const auto& Entry : S.Stock) if (!Data->Item(Entry.Key) || Entry.Value < 0) return false;
    for (const auto& Entry : S.Reports) if (!S.People.Contains(Entry.Key)) return false;
    for (const auto& Entry : S.DoorStock)
        if (!Data->Item(Entry.Key) || Entry.Key != Data->RewardItem || Entry.Value < 1 ||
            Entry.Value > S.CorrectReports() || Entry.Value > MAX_int32 - S.Stock.FindRef(Entry.Key)) return false;
    if (!R.Grid.IsValid(Data->Power)) return false;
    TSet<FName> Matched, Pinned;
    for (FName Id : S.MatchedClues)
    {
        if (!S.Evidence.Contains(Id) || !Files.Clues.Find(Id)->bCanPin || Matched.Contains(Id) ||
            (Files.Corrections.Contains(Id) && !R.CheckedLeads.Contains(Id))) return false;
        Matched.Add(Id);
    }
    for (const auto& Pin : S.Pins)
    {
        if (!S.People.Contains(Pin.Person) || !Matched.Contains(Pin.Clue) || Pinned.Contains(Pin.Clue) ||
            !Files.Clues.Find(Pin.Clue)->MatchPersonIds.Contains(Pin.Person)) return false;
        Pinned.Add(Pin.Clue);
    }

    int32 PreviousId = 0;
    TArray<FString> Promises;
    FString Consultation;
    for (const auto& D : R.Queue)
    {
        if (D.DeliveryId <= PreviousId || D.DeliveryId >= R.NextDeliveryId ||
            D.Due <= S.Hour || D.Due > S.EndHour || D.OriginId.IsNone() ||
            (!D.Clue.IsNone() && !Files.Clues.Find(D.Clue)) || !D.Reward.IsNone()) return false;
        if (D.Kind==EDeliveryKind::FollowUp)
        {
            if (!D.TriggerCost.IsEventCost() || (!D.GrantItem.IsNone() && !Data->Item(D.GrantItem)) ||
                !FStoryVariables::ValidChanges(*Data,D.Changes)) return false;
            for (FName Id:D.ExcludeEvents)
                if (!Data->Event(Id) || Data->Event(Id)->IsCallback()) return false;
        }
        else if (!D.LeadScene.IsNone() || !D.GrantItem.IsNone() || !D.TriggerCost.IsZero() || !D.Changes.IsEmpty() || !D.ExcludeEvents.IsEmpty()) return false;
        if (!D.ChoiceEvent.IsNone() || D.bFailed) return false;
        PreviousId = D.DeliveryId;
        // A completed command can leave only future consultations and callbacks.
        if (D.Kind == EDeliveryKind::Consultation)
        {
            const auto* A = Data->Action(D.OriginId);
            if (!A || (A->Verb != EDeskVerb::Verify && A->Verb != EDeskVerb::Consult && A->Verb != EDeskVerb::Hypothesis) ||
                D.Due != S.Hour + 1 || !Consultation.IsEmpty() || D.Promise.IsEmpty())
                return false;
            const auto* Person=Files.People.Find(D.Subject);
            if (Files.Corrections.Contains(D.Subject))
            {
                if (A->Verb!=EDeskVerb::Verify || !S.Evidence.Contains(D.Subject) || !D.Clue.IsNone() ||
                    R.CheckedLeads.Contains(D.Subject) || !D.Text.IsEmpty()) return false;
            }
            else if (!Person || !S.People.Contains(D.Subject) || (A->Verb==EDeskVerb::Verify && D.Clue!=Person->VerifyClue) ||
                (A->Verb==EDeskVerb::Consult && D.Clue!=Person->LockerClue) ||
                (A->Verb==EDeskVerb::Hypothesis && !D.Clue.IsNone())) return false;
            Consultation = D.Promise;
        }
        else if (D.Kind == EDeliveryKind::FollowUp)
        {
            const auto* E = Data->Event(D.OriginId);
            if (!E || !D.Clue.IsNone() || !E->IsCallback() || D.LeadScene!=E->LeadScene) return false;
        }
        else return false;
        if (!D.Promise.IsEmpty()) Promises.Add(D.Promise);
    }
    return Consultation == S.PendingConsult && Promises == S.Promises;
}
