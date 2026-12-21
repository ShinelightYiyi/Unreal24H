#include "Controller/PresentationDirector.h"
#include "Engine/LatentActionManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

bool FPresentationCueRow::IsValidTiming() const
{
    if (!FMath::IsFinite(DelaySeconds) || DelaySeconds < 0.f ||
        !FMath::IsFinite(TimeoutSeconds) || TimeoutSeconds <= 0.f) return false;
    if (!bBuiltIn) return true;
    return FMath::IsFinite(FieldOfView) && FieldOfView >= 5.f && FieldOfView <= 170.f &&
        FMath::IsFinite(BlendSeconds + HoldSeconds) && BlendSeconds >= 0.f && HoldSeconds >= 0.f &&
        BlendSeconds + HoldSeconds > 0.f && FMath::IsFinite(FlashStrength) &&
        FlashStrength >= 0.f && FlashStrength <= 1.f;
}

void UPresentationDirector::Initialize(APlayerController* Owner, UDataTable* Cues, const TMap<FName,FPresentationCueRow>* Extra)
{
    Reset();
    Player = Owner;
    Table = Cues;
    RoomCues.Reset();
    if (Extra) RoomCues = *Extra;
    if (Table && Table->GetRowStruct() != FPresentationCueRow::StaticStruct())
    {
        UE_LOG(LogTemp, Warning, TEXT("Presentation table %s has the wrong row type"), *GetNameSafe(Table));
        Table = nullptr;
    }
}

void UPresentationDirector::Enqueue(EPresentationHook Hook, FName MatchId, FName ActiveEvent)
{
    if (!Player.IsValid() || bStopping) return;
    TArray<FQueuedCue> Matches;
    auto Match = [&](FName Id, const FPresentationCueRow& Rule)
    {
        if (Rule.bEnabled && Rule.Hook == Hook && (Rule.MatchId.IsNone() || Rule.MatchId == MatchId)
            && (Rule.RequiredEvent.IsNone() || Rule.RequiredEvent == ActiveEvent))
            Matches.Add(FQueuedCue{Id, MatchId, Rule});
    };
    if (Table) Table->ForeachRow<FPresentationCueRow>(TEXT("Presentation"), Match);
    // Preserve the original table's precedence even for explicitly disabled rows.
    for (const auto& Pair : RoomCues)
        if (!Table || !Table->GetRowMap().Contains(Pair.Key)) Match(Pair.Key, Pair.Value);
    if (Matches.IsEmpty()) return;
    Matches.Sort([](const FQueuedCue& A, const FQueuedCue& B)
    {
        return A.Rule.Order == B.Rule.Order ? A.Id.LexicalLess(B.Id) : A.Rule.Order < B.Rule.Order;
    });
    Pending.Append(MoveTemp(Matches));
    Pump();
}

bool UPresentationDirector::Preview(FName Id)
{
    if (Id.IsNone() || IsBlocking() || !Pending.IsEmpty() || !Player.IsValid()) return false;
    const auto* Row = Table ? Table->FindRow<FPresentationCueRow>(Id, TEXT("Preview"), false) : nullptr;
    if (!Row) Row = RoomCues.Find(Id);
    if (!Row) return false;
    FQueuedCue PreviewCue{Id,Row->MatchId,*Row};
    PreviewCue.Rule.bOncePerRun = false;
    PreviewCue.Rule.bSkippable = true;
    Pending.Add(MoveTemp(PreviewCue));
    return Pump();
}

bool UPresentationDirector::Pump()
{
    if (bPumping || Active || bStopping) return false;
    bool bStarted = false;
    const uint32 StartedIn = Generation;
    {
        // A Blueprint may finish immediately. Drain those clips iteratively, not recursively.
        TGuardValue<bool> Guard(bPumping, true);
        while (!Active && !Pending.IsEmpty() && Player.IsValid())
        {
            Current = MoveTemp(Pending[0]);
            Pending.RemoveAt(0, 1, EAllowShrinking::No);
            const auto& Cue = Current.Rule;
            if (Cue.bOncePerRun && WasConsumed.IsBound() && WasConsumed.Execute(Current.Id)) continue;
            UClass* Class = Cue.bBuiltIn ? URoomShotClip::StaticClass() : Cue.Clip.LoadSynchronous();
            if (!Class || !Class->IsChildOf(UPresentationClip::StaticClass()) || Class->HasAnyClassFlags(CLASS_Abstract) ||
                !Cue.IsValidTiming() || (!Cue.bBuiltIn && Class == URoomShotClip::StaticClass()))
            {
                UE_LOG(LogTemp, Warning, TEXT("Skipping invalid presentation cue %s"), *Current.Id.ToString());
                continue;
            }
            if (StartedIn != Generation || !Player.IsValid()) return false;
            Active = NewObject<UPresentationClip>(Player.Get(), Class);
            if (Cue.bBuiltIn && !CastChecked<URoomShotClip>(Active)->Prepare(Cue))
            {
                UE_LOG(LogTemp, Warning, TEXT("Skipping unavailable room shot %s"), *Current.Id.ToString());
                Active = nullptr;
                continue;
            }
            if (StartedIn != Generation || !Player.IsValid()) return false;
            bStarted = true;
            if (Cue.bOncePerRun) MarkConsumed.ExecuteIfBound(Current.Id);
            if (!Active) continue;
            if (Cue.DelaySeconds > 0.f)
                Player->GetWorldTimerManager().SetTimer(Timer, this, &UPresentationDirector::BeginPlayback, Cue.DelaySeconds);
            else
                BeginPlayback();
        }
    }
    if (!Active && StartedIn == Generation) OnIdle.ExecuteIfBound();
    return bStarted;
}

void UPresentationDirector::BeginPlayback()
{
    if (!Active || !Player.IsValid()) { Reset(); return; }
    bPlaying = true;
    ReturnTarget = Player->GetViewTarget();
    Active->OnFinished.BindUObject(this, &UPresentationDirector::EndPlayback, EPresentationEndReason::Completed);
    Player->GetWorldTimerManager().SetTimer(Timer,
        FTimerDelegate::CreateUObject(this, &UPresentationDirector::EndPlayback, EPresentationEndReason::TimedOut),
        Current.Rule.TimeoutSeconds, false);
    Active->Play(Player.Get(), Current.Id, Current.Target);
}

void UPresentationDirector::EndPlayback(EPresentationEndReason Reason)
{
    if (!Active || bStopping) return;
    {
        TGuardValue<bool> Guard(bStopping, true);
        if (Player.IsValid()) Player->GetWorldTimerManager().ClearTimer(Timer);
        Active->OnFinished.Unbind();
        if (bPlaying)
        {
            // Cancel even a pending camera blend before destroying the transient camera.
            if (Current.Rule.bBuiltIn && !Current.Rule.CameraId.IsNone() && Player.IsValid() && ReturnTarget.IsValid())
                Player->SetViewTarget(ReturnTarget.Get());
            Active->Stop(Reason);
            if (auto* World = Active->GetWorld())
            {
                // A delayed Blueprint node must not take back the camera after a skip.
                World->GetLatentActionManager().RemoveActionsForObject(Active.Get());
                World->GetTimerManager().ClearAllTimersForObject(Active.Get());
            }
            if (!Current.Rule.bBuiltIn && Player.IsValid() && ReturnTarget.IsValid()) Player->SetViewTarget(ReturnTarget.Get());
        }
        Active = nullptr;
        bPlaying = false;
        ReturnTarget.Reset();
    }
    if (Reason != EPresentationEndReason::Cancelled) Pump();
}

void UPresentationDirector::Skip()
{
    if (Active && Current.Rule.bSkippable) EndPlayback(EPresentationEndReason::Skipped);
}

void UPresentationDirector::Reset()
{
    ++Generation;
    Pending.Reset();
    EndPlayback(EPresentationEndReason::Cancelled);
}
