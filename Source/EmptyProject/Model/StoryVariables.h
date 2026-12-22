#pragma once

#include "CoreMinimal.h"
#include "StoryVariables.generated.h"

class UShiftSettings;
struct FShiftRun;
struct FDeskEventRow;

UENUM(BlueprintType)
enum class EStoryType : uint8 { Boolean, Integer, Decimal, Enum, Text };

UENUM(BlueprintType)
enum class EStorySource : uint8 { Variable, Satiety, Water, Sanity, Trust, Stock, Clue, Power };

UENUM(BlueprintType)
enum class EStoryCompare : uint8 { Equal, NotEqual, Less, LessEqual, Greater, GreaterEqual };

UENUM(BlueprintType)
enum class EStoryOp : uint8 { Set, Add, Subtract };

// Stable IDs identify a run's private variables. Only numeric types use Min/Max.
USTRUCT(BlueprintType)
struct EMPTYPROJECT_API FStoryVariable
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) FName Id;
    UPROPERTY(EditAnywhere) FString Label;
    UPROPERTY(EditAnywhere) EStoryType Type = EStoryType::Integer;
    UPROPERTY(EditAnywhere) FString Initial = TEXT("0");
    UPROPERTY(EditAnywhere) FString Min = TEXT("0");
    UPROPERTY(EditAnywhere) FString Max = TEXT("100");
    UPROPERTY(EditAnywhere) TArray<FString> Choices;
};

USTRUCT(BlueprintType)
struct EMPTYPROJECT_API FStoryCondition
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) EStorySource Source = EStorySource::Variable;
    UPROPERTY(EditAnywhere) FName Key;
    UPROPERTY(EditAnywhere) EStoryCompare Compare = EStoryCompare::Equal;
    UPROPERTY(EditAnywhere) FString Value = TEXT("0");
};

USTRUCT(BlueprintType)
struct EMPTYPROJECT_API FStoryChange
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) FName Key;
    UPROPERTY(EditAnywhere) EStoryOp Op = EStoryOp::Set;
    UPROPERTY(EditAnywhere) FString Value = TEXT("0");
};

struct EMPTYPROJECT_API FStoryVariables
{
    static void Validate(const UShiftSettings& Data, TArray<FString>& Errors);
    static void Initialize(const UShiftSettings& Data, TMap<FName,FString>& Values);
    static bool Compatible(const UShiftSettings& Data, const TMap<FName,FString>& Values);
    static bool ValidChanges(const UShiftSettings& Data, const TArray<FStoryChange>& Changes);
    static bool ValidConditionFor(const UShiftSettings& Data,const FStoryCondition& Condition);
    static bool Matches(const UShiftSettings& Data,const FShiftRun& Run,const TArray<FStoryCondition>& Conditions,
        bool bAny,FString* Reason = nullptr);
    static bool Matches(const UShiftSettings& Data, const FShiftRun& Run, const FDeskEventRow& Event, FString* Reason = nullptr);
    static void Apply(const UShiftSettings& Data, TMap<FName,FString>& Values, const TArray<FStoryChange>& Changes);
};
