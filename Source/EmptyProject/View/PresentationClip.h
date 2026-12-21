#pragma once

#include "CoreMinimal.h"
#include "PresentationClip.generated.h"

class APlayerController;
class ACameraActor;
class UAudioComponent;
class UGameViewportClient;
class USoundBase;
class SWidget;
struct FPresentationCueRow;

UENUM(BlueprintType)
enum class EPresentationEndReason : uint8
{
    Completed, Skipped, TimedOut, Cancelled
};

// A fresh instance is created for each playback. The instance itself is the completion token.
UCLASS(Blueprintable, BlueprintType)
class EMPTYPROJECT_API UPresentationClip : public UObject
{
    GENERATED_BODY()
public:
    virtual UWorld* GetWorld() const override;

    // Override in Blueprint. Call Finish once the player can continue.
    UFUNCTION(BlueprintNativeEvent, Category="Presentation")
    void Play(APlayerController* Controller, FName CueId, FName MatchId);

    // Release sounds, overlays, sequences and other resources immediately, even on cancellation.
    UFUNCTION(BlueprintNativeEvent, Category="Presentation")
    void Stop(EPresentationEndReason Reason);

    UFUNCTION(BlueprintCallable, Category="Presentation")
    void Finish();

private:
    friend class UPresentationDirector;
    FSimpleDelegate OnFinished;
};

// Per-playback resources only. Never edit the source actor or the controller's clock fade.
UCLASS(Transient, NotBlueprintable)
class URoomShotClip final : public UPresentationClip
{
    GENERATED_BODY()
public:
    bool Prepare(const FPresentationCueRow& Cue);
    virtual void Play_Implementation(APlayerController* Controller, FName CueId, FName MatchId) override;
    virtual void Stop_Implementation(EPresentationEndReason Reason) override;

private:
#if WITH_DEV_AUTOMATION_TESTS
    friend class FBuiltInPresentationTest;
#endif
    TWeakObjectPtr<ACameraActor> Source;
    FName AimZone;
    TWeakObjectPtr<ACameraActor> Shot;
    UPROPERTY() TObjectPtr<USoundBase> Sound;
    TWeakObjectPtr<UAudioComponent> Audio;
    TWeakObjectPtr<UGameViewportClient> Viewport;
    TSharedPtr<SWidget> Flash;
    float Fov = 0.f;
    float Blend = 0.f;
    float Duration = 0.f;
    float Strength = 0.f;
    bool bUseCamera = false;
};
