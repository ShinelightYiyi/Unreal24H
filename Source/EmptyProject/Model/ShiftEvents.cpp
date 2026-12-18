#include "Model/ShiftModel.h"

void FShiftModel::Schedule(FShiftDelivery D)
{
    D.DeliveryId = Run.NextDeliveryId++;
    Run.Queue.Add(MoveTemp(D));
}

// The queue is authoritative. Labels can coincide and are never used as keys.
void FShiftModel::RefreshPromises()
{
    auto& S = Run.State;
    S.Promises.Reset();
    S.PendingConsult.Reset();
    for (const auto& D : Run.Queue)
    {
        if (!D.Promise.IsEmpty()) S.Promises.Add(D.Promise);
        if (D.Kind == EDeliveryKind::Consultation) S.PendingConsult = D.Promise;
    }
}

FString FShiftModel::Resolve(FShiftResult& Out)
{
    FString Outcome;
    auto& S = Run.State;
    for (int32 I = 0; I < Run.Queue.Num();)
    {
        if (Run.Queue[I].Due > S.Hour) { ++I; continue; }
        const FShiftDelivery D = MoveTemp(Run.Queue[I]);
        Run.Queue.RemoveAt(I);
        if (D.Kind == EDeliveryKind::Report && S.Reports.Contains(D.Subject)) continue;

        FShiftFact& Fact = Out.Add(EShiftFact::DeliveryArrived, S.Hour, D.OriginId, D.Subject);
        Fact.DeliveryId = D.DeliveryId;
        Fact.DeliveryKind = D.Kind;
        if (D.bRoster) Roster(Out);
        if (D.Kind == EDeliveryKind::FollowUp) Run.Seen.AddUnique(D.OriginId);
        if (D.Kind == EDeliveryKind::Report)
        {
            S.Reports.Add(D.Subject, D.bCorrect);
            S.Vitals.Trust = FMath::Clamp(S.Vitals.Trust + D.TrustChange, 0, 100);
            if (!D.Reward.IsNone())
            {
                ++S.DoorStock.FindOrAdd(D.Reward);
                Out.Add(EShiftFact::SuppliesDelivered,S.Hour,D.Reward,D.Subject);
            }
        }
        Give(D.Clue, Out);
        Note(D.Text, Out);
        if ((D.Kind == EDeliveryKind::Action || D.Kind == EDeliveryKind::Report) && !D.Text.IsEmpty())
            Outcome = Out.Feedback;
    }
    RefreshPromises();
    return Outcome;
}

#if !UE_BUILD_SHIPPING
void FShiftModel::DebugTrigger(FName Id)
{
    FShiftResult Ignored;
    Trigger(Id, Ignored);
}
#endif

void FShiftModel::Trigger(FName Id, FShiftResult& Out)
{
    const auto* E = Data->Event(Id);
    if (!E || !View().ActiveEvent.IsNone()) return;
    Run.Seen.AddUnique(Id);
    Out.Add(EShiftFact::EventTriggered, View().Hour, Id);
    Give(E->GrantClue, Out);
    if (E->Choices.Num()) Run.State.ActiveEvent = Id;
    Note(E->Title + TEXT("  /  ") + E->Message, Out);
}

void FShiftModel::Arrive(FShiftResult& Out)
{
    const auto& S = View();
    TArray<FName> Keys = Data->Events->GetRowNames();
    Keys.Sort([&](FName A, FName B)
    {
        const auto& Left = *Data->Event(A);
        const auto& Right = *Data->Event(B);
        if (Left.Priority != Right.Priority) return Left.Priority > Right.Priority;
        // At equal priority a guaranteed event is the fallback for probabilistic ones.
        if ((Left.Chance == 100) != (Right.Chance == 100)) return Left.Chance != 100;
        return A.LexicalLess(B);
    });
    FRandomStream Dice(HashCombineFast(uint32(Run.Seed), uint32(S.Hour)));
    FName Hit;
    for (FName Id : Keys)
    {
        const auto& E = *Data->Event(Id);
        if (E.Hour == S.Hour && !Run.Seen.Contains(Id)
            && (E.RequireClue.IsNone() || S.Evidence.Contains(E.RequireClue))
            && Dice.RandRange(1,100) <= E.Chance) { Hit = Id; break; }
    }
    const auto* E = Data->Event(Hit);
    if (Data->HourlyClues.IsValidIndex(S.Hour-1))
    {
        FName Brief = Data->HourlyClues[S.Hour-1];
        if (E && E->bHoldBrief && !Brief.IsNone())
        {
            FShiftDelivery Held;
            Held.Kind = EDeliveryKind::Supplement;
            Held.OriginId = Hit;
            Held.Due = S.Hour + 1;
            Held.Clue = Brief;
            Held.Text = TEXT("缺件已经补发，见线索板。");
            Held.Promise = FString::Printf(TEXT("%02d:00  缺件补发"),Held.Due);
            Schedule(Held);
        }
        else Give(Brief, Out);
    }
    if (S.Hour == Data->BackupRosterHour) Roster(Out);
    if (E) Trigger(Hit, Out);
    RefreshPromises();
}
