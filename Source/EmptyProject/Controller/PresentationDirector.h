#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "TimerManager.h"
#include "View/PresentationClip.h"
#include "PresentationDirector.generated.h"

class AActor;

UENUM(BlueprintType)
enum class EPresentationHook : uint8
{
    ZoneEntered, ActionCommitted, ClueReceived, HourAdvanced, BeforeOptions, ShiftEnded,
    DeliveryArrived, StationOpened, EventTriggered, ClueMatched, PowerLost, PowerRestored, ChoiceFailed, SuppliesDelivered, SuppliesCollected
};

// Row name is the stable cue ID. MatchId = None matches any target of this hook.
USTRUCT(BlueprintType)
struct FPresentationCueRow : public FTableRowBase
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bEnabled = true;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) EPresentationHook Hook = EPresentationHook::ZoneEntered;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName MatchId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TSoftClassPtr<UPresentationClip> Clip;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Order = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bOncePerRun = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bSkippable = true;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float DelaySeconds = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.1")) float TimeoutSeconds = 15.f;
};

// Controller-owned. Hook order follows the caller. Only rows for the same hook invocation are sorted.
UCLASS()
class EMPTYPROJECT_API UPresentationDirector : public UObject
{
    GENERATED_BODY()
public:
    void Initialize(APlayerController* Owner, UDataTable* Cues);
    void Enqueue(EPresentationHook Hook, FName MatchId);
    void Reset();
    bool IsBlocking() const { return Active != nullptr || bPumping || bStopping; }
    void Skip();

    TDelegate<bool(FName)> WasConsumed;
    TDelegate<void(FName)> MarkConsumed;
    FSimpleDelegate OnIdle;

private:
#if WITH_DEV_AUTOMATION_TESTS
    friend class FPresentationRoutingTest;
#endif
    struct FQueuedCue
    {
        FName Id;
        FName Target;
        FPresentationCueRow Rule;
    };

    TWeakObjectPtr<APlayerController> Player;
    TWeakObjectPtr<AActor> ReturnTarget;
    UPROPERTY() TObjectPtr<UDataTable> Table;
    UPROPERTY() TObjectPtr<UPresentationClip> Active;
    TArray<FQueuedCue> Pending;
    FQueuedCue Current;
    FTimerHandle Timer;
    bool bPumping = false;
    bool bStopping = false;
    bool bPlaying = false;
    uint32 Generation = 0;

    void Pump();
    void BeginPlayback();
    void EndPlayback(EPresentationEndReason Reason);
};
