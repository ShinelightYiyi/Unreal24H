#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "RoomStage.generated.h"

struct FOfficeSnapshot;
struct FPowerRules;

// The level owns the art. These are weak links to tagged lights, meshes and readouts.
class FRoomStage
{
public:
    void Bind(UWorld& World);
    void Display(const FOfficeSnapshot& S, const FPowerRules& Rules, bool bPrinterEvent);
    void Update(float DeltaSeconds);
private:
    TArray<TWeakObjectPtr<AActor>> Parts;
    TWeakObjectPtr<class ULightComponent> Alarm;
    float Pulse = 0.f;
};

UCLASS()
class ARoomHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
};
