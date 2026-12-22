#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "TimerManager.h"
#include "View/PresentationClip.h"
#include "PresentationDirector.generated.h"

class AActor;
class USoundBase;

UENUM(BlueprintType)
enum class EPresentationHook : uint8
{
    ZoneEntered, ActionCommitted, ClueReceived, HourAdvanced, BeforeOptions, ShiftEnded,
    DeliveryArrived, StationOpened, EventTriggered, ClueMatched, PowerLost, PowerRestored, ChoiceFailed, SuppliesDelivered, SuppliesCollected,
    ResourceBandEntered, CaseRevealed, PersonRevealed
};

// Row name is the stable cue ID. MatchId = None matches any target of this hook.
USTRUCT(BlueprintType)
struct EMPTYPROJECT_API FPresentationCueRow : public FTableRowBase
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bEnabled = true;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) EPresentationHook Hook = EPresentationHook::ZoneEntered;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName MatchId;
    // Optional second predicate, e.g. only when the printer is opened for a pending paper jam.
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName RequiredEvent;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bBuiltIn = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(EditCondition="!bBuiltIn")) TSoftClassPtr<UPresentationClip> Clip;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(EditCondition="bBuiltIn")) FName CameraId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(EditCondition="bBuiltIn")) bool bAimAtStation = true;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(EditCondition="bBuiltIn", ClampMin="5", ClampMax="170")) float FieldOfView = 55.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(EditCondition="bBuiltIn", ClampMin="0")) float BlendSeconds = .12f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(EditCondition="bBuiltIn", ClampMin="0")) float HoldSeconds = .65f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(EditCondition="bBuiltIn", ClampMin="0", ClampMax="1")) float FlashStrength = .12f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(EditCondition="bBuiltIn")) TSoftObjectPtr<USoundBase> Sound;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Order = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bOncePerRun = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bSkippable = true;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float DelaySeconds = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.1")) float TimeoutSeconds = 15.f;

    bool IsValidTiming() const;
};

// Controller-owned. Hook order follows the caller. Only rows for the same hook invocation are sorted.
UCLASS()
class EMPTYPROJECT_API UPresentationDirector : public UObject
{
    GENERATED_BODY()
public:
    void Initialize(APlayerController* Owner, UDataTable* Cues, const TMap<FName,FPresentationCueRow>* Extra = nullptr);
    void Enqueue(EPresentationHook Hook, FName MatchId, FName ActiveEvent = NAME_None);
    bool Preview(FName Id);
    void Reset();
    bool IsBlocking() const { return Active != nullptr || bPumping || bStopping; }
    void Skip();

    TDelegate<bool(FName)> WasConsumed;
    TDelegate<void(FName)> MarkConsumed;
    FSimpleDelegate OnIdle;

private:
#if WITH_DEV_AUTOMATION_TESTS
    friend class FPresentationRoutingTest;
    friend class FBuiltInPresentationTest;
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
    TMap<FName,FPresentationCueRow> RoomCues;
    UPROPERTY() TObjectPtr<UPresentationClip> Active;
    TArray<FQueuedCue> Pending;
    FQueuedCue Current;
    FTimerHandle Timer;
    bool bPumping = false;
    bool bStopping = false;
    bool bPlaying = false;
    uint32 Generation = 0;

    bool Pump();
    void BeginPlayback();
    void EndPlayback(EPresentationEndReason Reason);
};
