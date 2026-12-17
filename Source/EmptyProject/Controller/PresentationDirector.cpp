#include "Controller/PresentationDirector.h"
#include "Engine/LatentActionManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

void UPresentationDirector::Initialize(APlayerController* Owner, UDataTable* Cues)
{
    Reset();
    Player = Owner;
    Table = Cues;
    if (Table && Table->GetRowStruct() != FPresentationCueRow::StaticStruct())
    {
        UE_LOG(LogTemp, Warning, TEXT("Presentation table %s has the wrong row type"), *GetNameSafe(Table));
        Table = nullptr;
    }
}

void UPresentationDirector::Enqueue(EPresentationHook Hook, FName MatchId)
{
    if (!Table || !Player.IsValid() || bStopping) return;
    TArray<FQueuedCue> Matches;
    Table->ForeachRow<FPresentationCueRow>(TEXT("Presentation"), [&](FName Id, const FPresentationCueRow& Rule)
    {
        if (Rule.bEnabled && Rule.Hook == Hook && (Rule.MatchId.IsNone() || Rule.MatchId == MatchId))
            Matches.Add(FQueuedCue{Id, MatchId, Rule});
    });
    if (Matches.IsEmpty()) return;
    Matches.Sort([](const FQueuedCue& A, const FQueuedCue& B)
    {
        return A.Rule.Order == B.Rule.Order ? A.Id.LexicalLess(B.Id) : A.Rule.Order < B.Rule.Order;
    });
    Pending.Append(MoveTemp(Matches));
    Pump();
}

void UPresentationDirector::Pump()
{
    if (bPumping || Active || bStopping) return;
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
            UClass* Class = Cue.Clip.LoadSynchronous();
            if (!Class || !Class->IsChildOf(UPresentationClip::StaticClass()) || Class->HasAnyClassFlags(CLASS_Abstract) ||
                !FMath::IsFinite(Cue.DelaySeconds) || Cue.DelaySeconds < 0.f ||
                !FMath::IsFinite(Cue.TimeoutSeconds) || Cue.TimeoutSeconds <= 0.f)
            {
                UE_LOG(LogTemp, Warning, TEXT("Skipping invalid presentation cue %s"), *Current.Id.ToString());
                continue;
            }
            if (StartedIn != Generation || !Player.IsValid()) return;
            Active = NewObject<UPresentationClip>(Player.Get(), Class);
            if (Cue.bOncePerRun) MarkConsumed.ExecuteIfBound(Current.Id);
            if (!Active) continue;
            if (Cue.DelaySeconds > 0.f)
                Player->GetWorldTimerManager().SetTimer(Timer, this, &UPresentationDirector::BeginPlayback, Cue.DelaySeconds);
            else
                BeginPlayback();
        }
    }
    if (!Active && StartedIn == Generation) OnIdle.ExecuteIfBound();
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
            Active->Stop(Reason);
            if (auto* World = Active->GetWorld())
            {
                // A delayed Blueprint node must not take back the camera after a skip.
                World->GetLatentActionManager().RemoveActionsForObject(Active.Get());
                World->GetTimerManager().ClearAllTimersForObject(Active.Get());
            }
            if (Player.IsValid() && ReturnTarget.IsValid()) Player->SetViewTarget(ReturnTarget.Get());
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
