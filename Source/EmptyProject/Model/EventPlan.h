#pragma once

#include "CoreMinimal.h"
#include "EventPlan.generated.h"

class UShiftSettings;
struct FShiftRun;

// Period numbers in authoring are 1..4. A nonempty list opts a row into the random calendar.
USTRUCT(BlueprintType)
struct EMPTYPROJECT_API FEventPlacement
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) TArray<int32> Periods;
    UPROPERTY(EditAnywhere) FName Thread;
    UPROPERTY(EditAnywhere) FName RequireEvent;
    UPROPERTY(EditAnywhere) FName RequireChoice;
    UPROPERTY(EditAnywhere) TArray<FName> ExcludeEvents;
};

USTRUCT(BlueprintType)
struct EMPTYPROJECT_API FEventPeriod
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere,meta=(ClampMin=1,ClampMax=5)) int32 Min = 1;
    UPROPERTY(EditAnywhere,meta=(ClampMin=1,ClampMax=5)) int32 Max = 5;
};

USTRUCT(BlueprintType)
struct EMPTYPROJECT_API FEventThread
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) FName Id;
    UPROPERTY(EditAnywhere,meta=(ClampMin=0,ClampMax=100)) int32 Chance = 100;
};

USTRUCT(BlueprintType)
struct EMPTYPROJECT_API FEventScheduleRules
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) bool bRandomSeed = true;
    UPROPERTY(EditAnywhere) int32 FixedSeed = 240011;
    UPROPERTY(EditAnywhere) TArray<FEventPeriod> Periods = { FEventPeriod(), FEventPeriod(), FEventPeriod(), FEventPeriod() };
    UPROPERTY(EditAnywhere) TArray<FEventThread> Threads;
};

USTRUCT()
struct EMPTYPROJECT_API FEventHour
{
    GENERATED_BODY()
    UPROPERTY() bool bRandomSlot = false;
    UPROPERTY() TArray<FName> Fixed;
    UPROPERTY() TArray<FName> Candidates;
    UPROPERTY() TMap<FName,int32> ChoiceRolls;
};

// Immutable per-run schedule. Branches use stable IDs into the versioned settings.
USTRUCT()
struct EMPTYPROJECT_API FEventPlan
{
    GENERATED_BODY()
    UPROPERTY() int32 Seed = 0;
    UPROPERTY() TArray<FEventHour> Hours;
    UPROPERTY() TArray<FName> Threads;

    static FEventPlan Build(const UShiftSettings& Rules, int32 Seed);
    static void Validate(const UShiftSettings& Rules, TArray<FString>& Errors);
    bool Compatible(const UShiftSettings& Rules, int32 InSeed) const;
    FName Select(const UShiftSettings& Rules, const FShiftRun& Run) const;
    FString Status(const UShiftSettings& Rules, const FShiftRun& Run, FName Id) const;
};
