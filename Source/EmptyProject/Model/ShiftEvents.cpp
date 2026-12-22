#include "Model/ShiftModel.h"

void FShiftModel::GrantSupply(FName Id, FString& Receipt, FShiftResult& Out)
{
    if (const auto* Item=Data->Item(Id))
    {
        auto& S=Run.State;
        auto& Count=S.Stock.FindOrAdd(Id);
        if (Count==MAX_int32) return;
        ++Count;
        Out.Add(EShiftFact::SuppliesCollected,S.Hour,Id);
        if (!Receipt.IsEmpty()) Receipt+=TEXT("  ");
        Receipt+=TEXT("获得  /  ")+Item->Label+(Item->IsPassive() ? TEXT("，已自动启用。") : TEXT(" × 1。"));
    }
}

// A callback pays only on arrival. A deferred briefing is not a second trigger.
bool FShiftModel::ApplyEventCost(const FShiftVitals& Cost, FString& Receipt, FShiftResult& Out)
{
    if (Cost.IsZero()) return true;
    auto& V=Run.State.Vitals;
    const FShiftVitals Before=V;
    V.Add(Cost,-1,Data->Initial);
    Receipt+=TEXT("  额外消耗");
    if (Cost.Satiety) Receipt+=FString::Printf(TEXT("  饱食 %.1f"),Before.Satiety-V.Satiety);
    if (Cost.Water) Receipt+=FString::Printf(TEXT("  水分 %.1f"),Before.Water-V.Water);
    if (V.Satiety>0.f) return true;
    Note(Receipt,Out);
    End(true,Out);
    return false;
}

void FShiftModel::ApplyStory(const TArray<FStoryChange>& Changes,const TArray<FName>& Exclusions)
{
    FStoryVariables::Apply(*Data,Run.StoryValues,Changes);
    for (FName Id : Exclusions)
        if (!Run.Seen.Contains(Id)) Run.Excluded.AddUnique(Id);
}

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
        FShiftDelivery D = MoveTemp(Run.Queue[I]);
        Run.Queue.RemoveAt(I);
        if (D.Kind == EDeliveryKind::Report && S.Reports.Contains(D.Subject)) continue;

        FShiftFact& Fact = Out.Add(EShiftFact::DeliveryArrived, S.Hour, D.OriginId, D.Subject);
        Fact.DeliveryId = D.DeliveryId;
        Fact.DeliveryKind = D.Kind;
        if (D.bRoster) Roster(Out);
        if (D.Kind == EDeliveryKind::FollowUp)
        {
            Run.Seen.AddUnique(D.OriginId);
            if (!ApplyEventCost(D.TriggerCost,D.Text,Out)) return {};
        }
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
        if (!D.ChoiceEvent.IsNone())
        {
            Run.EventChoices.Add(D.ChoiceEvent,D.Subject);
            if (D.bFailed) Run.FailedEvents.AddUnique(D.ChoiceEvent);
        }
        ApplyStory(D.Changes,D.ExcludeEvents);
        Give(D.Clue, Out);
        GrantSupply(D.GrantItem,D.Text,Out);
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
    RefreshPower();
}
#endif

void FShiftModel::Trigger(FName Id, FShiftResult& Out)
{
    const auto* E = Data->Event(Id);
    if (!E || !View().ActiveEvent.IsNone()) return;
    Run.Seen.AddUnique(Id);
    Out.Add(EShiftFact::EventTriggered, View().Hour, Id);
    FString Receipt=E->Title + TEXT("  /  ") + E->Message;
    if (!ApplyEventCost(E->TriggerCost,Receipt,Out)) return;
    ApplyStory(E->Changes,E->Plan.ExcludeEvents);
    GrantSupply(E->GrantItem,Receipt,Out);
    Give(E->GrantClue, Out);
    if (E->Choices.Num()) Run.State.ActiveEvent = Id;
    Note(Receipt, Out);
}

void FShiftModel::Arrive(FShiftResult& Out)
{
    const auto& S = View();
    const FName Hit = Run.EventPlan.Select(*Data,Run);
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
