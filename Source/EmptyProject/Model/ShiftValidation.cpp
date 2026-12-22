#include "Model/ShiftModel.h"

bool FShiftModel::Compatible(const FShiftArchive& Candidate) const
{
    if (!Data || Candidate.Completed < 0) return false;
    for (FName Id : Candidate.Keepsakes)
        if (!Data->Clue(Id)) return false;
    return true;
}

bool FShiftModel::Compatible(const FShiftRun& R) const
{
    const auto& S = R.State;
    if (!Data || Data->RulesVersion != R.RulesVersion || S.EndHour != (S.bFullDay ? 24 : Data->EndHour) ||
        !S.RunId.IsValid() || S.CommitNo < 0 || S.Revision <= 0 || R.NextDeliveryId < 1 ||
        S.Hour < 0 || S.Hour > S.EndHour || S.People.IsEmpty() ||
        S.bEnded != (S.bDead || S.Hour == S.EndHour) || S.bDead != (S.Vitals.Satiety == 0) ||
        (S.bEnded && (!S.ActiveEvent.IsNone() || !R.Queue.IsEmpty()))) return false;
    if (S.Memory > EShiftMemory::Operator) return false;
    if (!S.Vitals.IsValid() || S.Vitals.Satiety>Data->Initial.Satiety || S.Vitals.Water>Data->Initial.Water) return false;
    for (FName Id : S.People) if (!Data->Person(Id)) return false;
    for (FName Id : S.Evidence) if (!Data->Clue(Id)) return false;
    for (FName Id : R.Seen) if (!Data->Event(Id)) return false;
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
        if (!S.Evidence.Contains(Id) || !Data->Clue(Id)->bCanPin || Matched.Contains(Id)) return false;
        Matched.Add(Id);
    }
    for (const auto& Pin : S.Pins)
    {
        if (!S.People.Contains(Pin.Person) || !Matched.Contains(Pin.Clue) || Pinned.Contains(Pin.Clue) ||
            !Data->Clue(Pin.Clue)->MatchPersonIds.Contains(Pin.Person)) return false;
        Pinned.Add(Pin.Clue);
    }

    int32 PreviousId = 0;
    TArray<FString> Promises;
    FString Consultation;
    for (const auto& D : R.Queue)
    {
        if (D.DeliveryId <= PreviousId || D.DeliveryId >= R.NextDeliveryId ||
            D.Due <= S.Hour || D.Due > S.EndHour || D.OriginId.IsNone() ||
            (!D.Clue.IsNone() && !Data->Clue(D.Clue)) || !D.Reward.IsNone()) return false;
        if (D.Kind==EDeliveryKind::FollowUp)
        {
            if (!D.TriggerCost.IsEventCost() || (!D.GrantItem.IsNone() && !Data->Item(D.GrantItem))) return false;
        }
        else if (!D.GrantItem.IsNone() || !D.TriggerCost.IsZero()) return false;
        PreviousId = D.DeliveryId;
        // A completed command can leave only future consultation, callback or supplement deliveries.
        if (D.Kind == EDeliveryKind::Consultation)
        {
            const auto* A = Data->Action(D.OriginId);
            if (!A || (A->Verb != EDeskVerb::Verify && A->Verb != EDeskVerb::Consult && A->Verb != EDeskVerb::Hypothesis) ||
                !S.People.Contains(D.Subject) || D.Due != S.Hour + 1 || !Consultation.IsEmpty() || D.Promise.IsEmpty())
                return false;
            Consultation = D.Promise;
        }
        else if (D.Kind == EDeliveryKind::FollowUp || D.Kind == EDeliveryKind::Supplement)
        {
            const auto* E = Data->Event(D.OriginId);
            if (!E || (D.Kind == EDeliveryKind::FollowUp) != (E->Hour == -1)) return false;
        }
        else return false;
        if (!D.Promise.IsEmpty()) Promises.Add(D.Promise);
    }
    return Consultation == S.PendingConsult && Promises == S.Promises;
}
