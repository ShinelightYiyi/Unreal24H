#pragma once

#include "CoreMinimal.h"
#include "OfficeCamera.generated.h"

class ACameraActor;
class APlayerController;
class USoundBase;

// Tunable in BP_OfficeMode. The physical seat and FOV come from the level camera.
USTRUCT(BlueprintType)
struct FOfficeCameraStyle
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin=0, ClampMax=90)) float TurnLimit = 34.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin=0)) float TurnSpeed = 32.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin=0, ClampMax=0.9)) float FocusRatio = .26f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin=-60, ClampMax=60)) float PanelOffset = 15.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin=0)) float EaseSpeed = 5.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin=0)) float FadeOut = .16f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin=0)) float BlackHold = .26f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin=0)) float FadeIn = .35f;
};

class FOfficeCameraView
{
public:
    void Begin(APlayerController& Owner, const FOfficeCameraStyle& Settings);
    bool FocusZone(APlayerController& Owner, FName Zone);
    bool IsRoom() const { return bRoom; }
    bool TurnRoom(APlayerController& Owner, int32 Direction);
    void ResetHeading() { Heading = 0; }
    void OnClockChanged(APlayerController& Owner, USoundBase* Cue);
    void CancelFade(APlayerController& Owner);
    void Update(APlayerController& Owner, float Dt, bool bAtDesk, float TurnAxis, const AActor* Focus);
private:
    TWeakObjectPtr<ACameraActor> Camera;
    TWeakObjectPtr<ACameraActor> FixedZone;
    FOfficeCameraStyle Style;
    bool bRoom = false;
    int32 Heading = 0;
    FVector Seat = FVector::ZeroVector;
    FRotator Forward = FRotator::ZeroRotator;
    float Pan = 0;
    float FadeClock = 0;
};
