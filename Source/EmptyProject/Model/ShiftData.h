#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Engine/DataTable.h"
#include "Model/ShiftPower.h"
#include "Model/EventPlan.h"
#include "Model/CasePlan.h"
#include "Model/StoryVariables.h"
#include "ShiftData.generated.h"

UENUM(BlueprintType)
enum class EShiftMemory : uint8 { None, Worker, Operator };

UENUM(BlueprintType)
enum class EDeskVerb : uint8
{
    Wait, OpenBag, UseItem, Verify, Hypothesis, Pin, Search, Report, Listen, Deepen, Original, Consult, Option, AdjustVoltage,
    Collect, Rest
};

USTRUCT(BlueprintType)
struct EMPTYPROJECT_API FShiftVitals
{
    GENERATED_BODY()
    // Half points are exact in binary. Only multiples of 0.5 are accepted by the rules.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0",ClampMax="5",Delta="0.5")) float Satiety = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0",ClampMax="5",Delta="0.5")) float Water = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Trust = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Sanity = 0;

    void Add(const FShiftVitals& Delta, int32 Sign, const FShiftVitals& Limits);
    static bool ValidMeter(float Value, float Limit = 5.f);
    bool IsValid() const;
    bool IsEventCost() const { return IsValid() && !Trust && !Sanity; }
    bool CanPay(const FShiftVitals& Cost) const;
    bool IsZero() const { return !Satiety && !Water && !Trust && !Sanity; }
};

USTRUCT(BlueprintType)
struct EMPTYPROJECT_API FSupplyRow : public FTableRowBase
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Label;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin=0)) int32 Initial = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin=0)) int32 InBag = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FShiftVitals Restore;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bRevealSanity = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bRevealTrust = false;
    bool IsPassive() const {return bRevealSanity || bRevealTrust;}
};

USTRUCT(BlueprintType)
struct EMPTYPROJECT_API FDeskActionRow : public FTableRowBase
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Label;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) EDeskVerb Verb = EDeskVerb::Wait;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin=0, ClampMax=1)) int32 Hours = 0;
    // Retained for existing tables and Blueprint readers. Hydration never changes the duration.
    UPROPERTY(BlueprintReadOnly) bool bStrenuous = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 MinTrust = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FShiftVitals Cost;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) EShiftMemory Memory = EShiftMemory::None;
    bool HasValidDuration() const;
    bool Unrestricted() const { return Memory == EShiftMemory::None && !MinTrust && Cost.IsZero(); }
};

USTRUCT(BlueprintType)
struct EMPTYPROJECT_API FPersonRow : public FTableRowBase
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Label;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Profile;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FString> Tags;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bOnFirstCard = false;
    UPROPERTY(EditAnywhere) bool bTarget = false;
    UPROPERTY(EditAnywhere) FName VerifyClue;
    UPROPERTY(EditAnywhere) FName SearchClue;
    UPROPERTY(EditAnywhere) FName LockerClue;
    UPROPERTY(EditAnywhere) FString Voice;
    UPROPERTY(EditAnywhere) FString Memory;
};

USTRUCT(BlueprintType)
struct EMPTYPROJECT_API FCaseClueRow : public FTableRowBase
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Label;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Body;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName SourceId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bCanPin = true;
    // Who the clue concerns. A true association may even be an alibi.
    UPROPERTY(EditAnywhere) TArray<FName> MatchPersonIds;
    // For assessment only. Never expose the case solution in the player snapshot.
    UPROPERTY(EditAnywhere) TArray<FName> Supports;
};

USTRUCT(BlueprintType)
struct EMPTYPROJECT_API FDeskChoiceRow : public FTableRowBase
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Action;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Warning;
    UPROPERTY(EditAnywhere) bool bSanityRisk = false;
    UPROPERTY(EditAnywhere) bool bNeedsPower = false;
    UPROPERTY(EditAnywhere) FString FailureText;
    UPROPERTY(EditAnywhere) FString Result;
    UPROPERTY(EditAnywhere) FName GrantClue;
    UPROPERTY(EditAnywhere) FName GrantItem;
    UPROPERTY(EditAnywhere) FName FollowUp;
    UPROPERTY(EditAnywhere) int32 FollowHour = 0;
    UPROPERTY(EditAnywhere) TArray<FStoryChange> Changes;
    UPROPERTY(EditAnywhere) TArray<FName> ExcludeEvents;
};

USTRUCT(BlueprintType)
struct EMPTYPROJECT_API FDeskEventRow : public FTableRowBase
{
    GENERATED_BODY()
    // Without periods, -1 is a callback and 0..23 are fixed hours.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin=-1, ClampMax=23)) int32 Hour = -1;
    UPROPERTY(EditAnywhere) int32 Priority = 0;
    UPROPERTY(EditAnywhere, meta=(ClampMin=0, ClampMax=100)) int32 Chance = 100;
    UPROPERTY(EditAnywhere) FName RequireClue;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Title;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(MultiLine=true)) FString Message;
    UPROPERTY(EditAnywhere) FName GrantClue;
    UPROPERTY(EditAnywhere) FName GrantItem;
    UPROPERTY(EditAnywhere) FShiftVitals TriggerCost;
    UPROPERTY(EditAnywhere) bool bHoldBrief = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> Choices;
    UPROPERTY(EditAnywhere) FEventPlacement Plan;
    UPROPERTY(EditAnywhere) TArray<FStoryCondition> Conditions;
    UPROPERTY(EditAnywhere) bool bAnyCondition = false;
    UPROPERTY(EditAnywhere) TArray<FStoryChange> Changes;

    bool IsRandom() const { return !Plan.Periods.IsEmpty(); }
    bool IsCallback() const { return !IsRandom() && Hour == -1; }
    bool AllowsHour(int32 H) const;
    int32 FirstHour() const;
    int32 LastHour() const;
};

// A single timed opening question for the demo. Set Seconds to zero to skip the studio.
USTRUCT(BlueprintType)
struct EMPTYPROJECT_API FStudioQuestion
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin=0, ClampMax=120)) int32 Seconds = 15;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(MultiLine=true)) FString Prompt =
        TEXT("安全范围为 215 至 225 V。\n一号 220 V，二号 230 V，三号 215 V。\n哪条线路需要降压？");
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FString> Answers = { TEXT("一号线路"), TEXT("二号线路"), TEXT("三号线路") };
    UPROPERTY(EditAnywhere, meta=(ClampMin=0)) int32 CorrectIndex = 1;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Prize = TEXT("Bread");
};

UCLASS(BlueprintType)
class EMPTYPROJECT_API UShiftSettings : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shift") FStudioQuestion Quiz;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shift", meta=(ClampMin=1, ClampMax=24)) int32 EndHour = 6;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shift") int32 Seed = 240011;
    UPROPERTY(EditAnywhere, Category="Case") FCaseRules CaseRules;
    UPROPERTY(EditAnywhere, Category="Events") FEventScheduleRules EventRules;
    UPROPERTY(EditAnywhere, Category="Events") TArray<FStoryVariable> StoryVariables;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shift") int32 RulesVersion = 1;
    // Food and water start full. Their initial values also define the refill caps.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shift") FShiftVitals Initial = {5.f, 5.f, 50, 80};
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shift") FShiftVitals HourlyCost = {.5f, .5f, 0, 0};
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shift",meta=(ClampMin="0",ClampMax="5",Delta="0.5")) float DryBelow = 2.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shift") bool bShowSanityByDefault = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shift") bool bShowTrustByDefault = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shift", meta=(ClampMin=0, ClampMax=100)) int32 RestSanity = 6;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shift") FPowerRules Power;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Case", meta=(ClampMin=0, ClampMax=100)) int32 MatchSanity = 15;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Case", meta=(ClampMin=0, ClampMax=100)) int32 LowSanity = 45;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Case", meta=(ClampMin=0, ClampMax=100)) int32 LowFailPercent = 45;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Case", meta=(ClampMin=0, ClampMax=100)) int32 CriticalFailPercent = 75;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Case") int32 LowTrust = 30;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Case", meta=(ClampMin=0, ClampMax=24)) int32 BackupRosterHour = 4;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Case") int32 CorrectTrust = 15;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Case") int32 WrongTrust = -25;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Case") FName RewardItem;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Case") FName BagClue;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Case") TArray<FName> HourlyClues;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tables", meta=(RequiredAssetDataTags="RowStructure=/Script/EmptyProject.SupplyRow")) TObjectPtr<UDataTable> Items;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tables") TObjectPtr<UDataTable> Actions;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tables") TObjectPtr<UDataTable> Characters;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tables") TObjectPtr<UDataTable> Clues;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tables") TObjectPtr<UDataTable> Events;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tables") TObjectPtr<UDataTable> Options;

    template<class T> static const T* Row(const UDataTable* Table, FName Id)
    {
        return Table && !Id.IsNone() ? Table->FindRow<T>(Id, TEXT("Office"), false) : nullptr;
    }
    const FDeskActionRow* Action(FName Id) const { return Row<FDeskActionRow>(Actions, Id); }
    const FPersonRow* Person(FName Id) const { return Row<FPersonRow>(Characters, Id); }
    const FCaseClueRow* Clue(FName Id) const { return Row<FCaseClueRow>(Clues, Id); }
    const FDeskEventRow* Event(FName Id) const { return Row<FDeskEventRow>(Events, Id); }
    const FDeskChoiceRow* Choice(FName Id) const { return Row<FDeskChoiceRow>(Options, Id); }
    const FSupplyRow* Item(FName Id) const { return Row<FSupplyRow>(Items, Id); }

    UFUNCTION(BlueprintPure, Category="Survivor") bool IsDehydrated(float Water) const { return Water < DryBelow; }
    UFUNCTION(BlueprintPure, Category="Survivor") TArray<FString> CheckRules() const;
    void CheckCaseRules(TArray<FString>& Errors) const;
};
