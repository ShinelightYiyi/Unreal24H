#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Model/ShiftModel.h"
#include "OfficeFixture.generated.h"

UENUM(BlueprintType)
enum class EDeskStation : uint8
{
    Desk, Clock, Terminal, Board, Phone, Printer, Supplies, Notebook, Home, Pause, Debug, Summary, Power, Door, Rest
};

// A visual station can be replaced by a blueprint with the same Station binding.
UCLASS(Blueprintable)
class EMPTYPROJECT_API AOfficeFixture : public AActor
{
    GENERATED_BODY()
public:
    AOfficeFixture();
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Office") EDeskStation Station = EDeskStation::Desk;
    // Optional navigation hotspot. None preserves the existing station/panel behavior.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Office") FName TargetZone;
    UFUNCTION(BlueprintImplementableEvent, Category="Office") void OnDisplayChanged(const FOfficeSnapshot& Snapshot);
    void Display(const FOfficeSnapshot& Snapshot, bool bEventHere);

private:
    void ApplyBlackout(bool bBlackout);
    bool bWasBlackout = false;
    TArray<TWeakObjectPtr<USceneComponent>> SwitchedOff;
};

// Separate navigation volumes from scenery, so swapping a model does not change its click target.
UCLASS()
class EMPTYPROJECT_API ARoomHotspot : public AOfficeFixture
{
    GENERATED_BODY()
public:
    ARoomHotspot();
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Office") TObjectPtr<class UBoxComponent> Bounds;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Office") FName FromZone = TEXT("Hall");
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Office") FString Prompt;
};
