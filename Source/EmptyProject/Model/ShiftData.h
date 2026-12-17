#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Engine/DataTable.h"
#include "ShiftData.generated.h"

UENUM(BlueprintType)
enum class EShiftMemory : uint8 { None, Worker, Operator };

UENUM(BlueprintType)
enum class EDeskVerb : uint8
{
    Wait, OpenBag, UseItem, Verify, Hypothesis, Pin, Search, Report, Listen, Deepen, Original, Consult, Option
};

USTRUCT(BlueprintType)
struct FShiftVitals
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Satiety = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Water = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Trust = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Sanity = 0;

    void Add(const FShiftVitals& Delta, int32 Sign = 1);
    bool CanPay(const FShiftVitals& Cost) const;
    bool IsZero() const { return !Satiety && !Water && !Trust && !Sanity; }
};

USTRUCT(BlueprintType)
struct FSupplyRow : public FTableRowBase
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Label;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin=0)) int32 Initial = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin=0)) int32 InBag = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FShiftVitals Restore;
};

USTRUCT(BlueprintType)
struct FDeskActionRow : public FTableRowBase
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
struct FPersonRow : public FTableRowBase
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Label;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Profile;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bOnFirstCard = false;
    UPROPERTY(EditAnywhere) bool bTarget = false;
    UPROPERTY(EditAnywhere) FName VerifyClue;
    UPROPERTY(EditAnywhere) FName SearchClue;
    UPROPERTY(EditAnywhere) FName LockerClue;
    UPROPERTY(EditAnywhere) FString Voice;
    UPROPERTY(EditAnywhere) FString Memory;
};

USTRUCT(BlueprintType)
struct FCaseClueRow : public FTableRowBase
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Label;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Body;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName SourceId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bCanPin = true;
    // For assessment only. Never expose the case solution in the player snapshot.
    UPROPERTY(EditAnywhere) TArray<FName> Supports;
};

USTRUCT(BlueprintType)
struct FDeskChoiceRow : public FTableRowBase
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Action;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Warning;
    UPROPERTY(EditAnywhere) FString Result;
    UPROPERTY(EditAnywhere) FName GrantClue;
    UPROPERTY(EditAnywhere) FName FollowUp;
    UPROPERTY(EditAnywhere) int32 FollowHour = 0;
};

USTRUCT(BlueprintType)
struct FDeskEventRow : public FTableRowBase
{
    GENERATED_BODY()
    // -1 is reserved for callbacks. Equal hours form one mutually exclusive group.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin=-1, ClampMax=23)) int32 Hour = -1;
    UPROPERTY(EditAnywhere) int32 Priority = 0;
    UPROPERTY(EditAnywhere, meta=(ClampMin=0, ClampMax=100)) int32 Chance = 100;
    UPROPERTY(EditAnywhere) FName RequireClue;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Title;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(MultiLine=true)) FString Message;
    UPROPERTY(EditAnywhere) FName GrantClue;
    UPROPERTY(EditAnywhere) bool bHoldBrief = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> Choices;
};

UCLASS(BlueprintType)
class EMPTYPROJECT_API UShiftSettings : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shift", meta=(ClampMin=1, ClampMax=24)) int32 EndHour = 6;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shift") int32 Seed = 240011;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shift") int32 RulesVersion = 1;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shift") FShiftVitals Initial = {40, 48, 50, 80};
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shift") FShiftVitals HourlyCost = {4, 3, 0, 0};
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shift") int32 DryBelow = 24;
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

    UFUNCTION(BlueprintPure, Category="Survivor") bool IsDehydrated(int32 Water) const { return Water < DryBelow; }
    UFUNCTION(BlueprintPure, Category="Survivor") TArray<FString> CheckRules() const;
};
