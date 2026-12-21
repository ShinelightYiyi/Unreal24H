#pragma once

#include "CoreMinimal.h"
#include "ShiftPower.generated.h"

USTRUCT(BlueprintType)
struct EMPTYPROJECT_API FPowerRules
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin=0, ClampMax=100)) int32 CriticalSanity = 25;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin=0, ClampMax=100)) int32 DarkSanityCost = 8;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin=1, ClampMax=1000)) int32 NominalVolts = 220;
    // One click changes the selected line by one step. The safe band is nominal +/- one step.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin=1, ClampMax=50)) int32 StepVolts = 5;

    bool IsValid() const;
};

USTRUCT(BlueprintType)
struct FPowerReadout
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) TArray<int32> Volts;
    UPROPERTY(BlueprintReadOnly) bool bWarning = false;
    UPROPERTY(BlueprintReadOnly) bool bBlackout = false;
    UPROPERTY(BlueprintReadOnly) bool bDistorted = false;
};

// Only the readout is player-facing. Each step is relative to nominal voltage.
USTRUCT()
struct EMPTYPROJECT_API FShiftPower
{
    GENERATED_BODY()
    UPROPERTY() bool bBlackout = false;

    bool IsValid(const FPowerRules& Rules) const;
    bool CanAdjust(int32 Line, int32 Direction) const;
    bool Adjust(int32 Line, int32 Direction);
    void Advance(int32 Seed, int32 Hour, bool bRollNew = true);
    FPowerReadout Read(int32 Seed, int32 Hour, int32 Sanity, const FPowerRules& Rules) const;

private:
    UPROPERTY() int32 Steps[3] = {};
    bool Unbalanced() const;
};
