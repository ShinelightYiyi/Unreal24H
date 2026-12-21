#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "RoomStage.generated.h"

struct FOfficeSnapshot;
struct FPowerRules;
class URoomProfile;

// The level owns the art. These are weak links to tagged lights, meshes and readouts.
class FRoomStage
{
public:
    void Bind(UWorld& World, URoomProfile* InProfile);
    void Display(const FOfficeSnapshot& S, const FPowerRules& Rules, bool bPrinterEvent);
    void Update(float DeltaSeconds);
private:
    TArray<TWeakObjectPtr<AActor>> Parts;
    TArray<TWeakObjectPtr<class ULightComponent>> MainLights;
    TWeakObjectPtr<class ULightComponent> Alarm;
    TWeakObjectPtr<URoomProfile> Profile;
    float Pulse = 0.f;
};

UCLASS()
class ARoomHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
};
