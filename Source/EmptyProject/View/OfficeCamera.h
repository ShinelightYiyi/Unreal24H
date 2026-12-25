#pragma once

#include "CoreMinimal.h"
#include "View/RoomProfile.h"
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
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin=0.25, ClampMax=5)) float HourDisplaySeconds = .88f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin=0.1, ClampMax=4.95)) float EventSoundDelay = .38f;
};

// One committed hour. All offsets, including the sound, use the same presentation clock.
struct FHourTransition
{
    FHourTransition() = default;
    FHourTransition(const FOfficeCameraStyle& Style, int32 InHour, bool bEvent);
    bool IsActive() const { return Elapsed < End; }
    bool ReachedBlack() const { return Elapsed >= BlackAt; }
    bool Advance(float Seconds);
    float BlackOpacity() const;
    float TimeOpacity() const;

    int32 Hour = 0;
    bool bHasEvent = false;
    bool bSoundTriggered = false;
private:
    float Elapsed = 0;
    float BlackAt = 0;
    float TimeAt = 0;
    float SoundAt = 0;
    float RevealAt = 0;
    float End = 0;
};

class FOfficeCameraView
{
public:
    void Begin(APlayerController& Owner, const FOfficeCameraStyle& Settings);
    void ConfigureRoom(APlayerController& Owner, URoomProfile* InProfile);
    bool FocusZone(APlayerController& Owner, FName Zone, bool bTransition = false, int32 Direction = 0);
    void AdvanceTurn(APlayerController& Owner, float Remaining);
    void EndTurn(APlayerController& Owner);
    bool IsRoom() const { return bRoom; }
    float TravelDuration() const { return Travel; }
    FHourTransition HourTransition;
    void BeginHour(int32 Hour, bool bHasEvent);
    void AdvanceHour(APlayerController& Owner, float Dt, USoundBase* Cue);
    void Update(APlayerController& Owner, float Dt, bool bAtDesk, float TurnAxis, const AActor* Focus);
private:
    TWeakObjectPtr<ACameraActor> Camera;
    TWeakObjectPtr<ACameraActor> FixedZone;
    TWeakObjectPtr<URoomProfile> Profile;
    void SwitchView(APlayerController& Owner, ACameraActor* Target, FName View, bool bTransition, int32 Direction);
    TWeakObjectPtr<ACameraActor> TurnCamera;
    TWeakObjectPtr<ACameraActor> TurnTarget;
    FVector TurnStart = FVector::ZeroVector;
    FRotator TurnRotation = FRotator::ZeroRotator;
    float StartFov = 0;
    float YawSweep = 0;
    float TurnSeconds = 0;
    FRoomTurnCurve TurnCurve;
    FOfficeCameraStyle Style;
    bool bRoom = false;
    FVector Seat = FVector::ZeroVector;
    FRotator Forward = FRotator::ZeroRotator;
    float Pan = 0;
    float Travel = 0;
};
