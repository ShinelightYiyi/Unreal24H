#pragma once

#include "CoreMinimal.h"
#include "PresentationClip.generated.h"

class APlayerController;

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
    UFUNCTION(BlueprintImplementableEvent, Category="Presentation")
    void Stop(EPresentationEndReason Reason);

    UFUNCTION(BlueprintCallable, Category="Presentation")
    void Finish();

private:
    friend class UPresentationDirector;
    FSimpleDelegate OnFinished;
};
