#pragma once

#include "CoreMinimal.h"
#include "Model/ShiftData.h"
#include "Model/ShiftResult.h"
#include "GameFramework/SaveGame.h"
#include "ShiftModel.generated.h"

struct FShiftOpening
{
    bool bFullDay = false;
    int32 Answer = INDEX_NONE;
};

USTRUCT(BlueprintType)
struct FDeskRequest
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Action;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Subject;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Evidence;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Revision = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FGuid RunId;
};

USTRUCT(BlueprintType)
struct FDeskOffer
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) FString Reason;
    UPROPERTY(BlueprintReadOnly) int32 Hours = 0;
    UPROPERTY(BlueprintReadOnly) FShiftVitals Cost;
    UPROPERTY(BlueprintReadOnly) FShiftVitals After;
    UPROPERTY(BlueprintReadOnly) FString Warning;
    UPROPERTY(BlueprintReadOnly) int32 FailPercent = 0;
    UPROPERTY(BlueprintReadOnly) int32 FinishHour = 0;
    bool Allowed() const { return Reason.IsEmpty(); }
};

USTRUCT(BlueprintType)
struct FDeskPin
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) FName Person;
    UPROPERTY(BlueprintReadOnly) FName Clue;
};

USTRUCT(BlueprintType)
struct EMPTYPROJECT_API FOfficeSnapshot
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) int32 Revision = 0;
    UPROPERTY(BlueprintReadOnly) FGuid RunId;
    UPROPERTY(BlueprintReadOnly) int32 CommitNo = 0;
    UPROPERTY(BlueprintReadOnly) int32 Hour = 0;
    UPROPERTY(BlueprintReadOnly) int32 EndHour = 0;
    UPROPERTY(BlueprintReadOnly) bool bFullDay = false;
    UPROPERTY(BlueprintReadOnly) EShiftMemory Memory = EShiftMemory::None;
    UPROPERTY(BlueprintReadOnly) FShiftVitals Vitals;
    UPROPERTY(Transient, BlueprintReadOnly) bool bShowSanity = false;
    UPROPERTY(Transient, BlueprintReadOnly) bool bShowTrust = false;
    UPROPERTY(BlueprintReadOnly) TMap<FName, int32> Stock;
    // Only uncollected parcels. An existing save with an empty map never replays a receipt.
    UPROPERTY(BlueprintReadOnly) TMap<FName, int32> DoorStock;
    // Only disclosed cases. Derived cards omit the spy flag and every evidence answer.
    UPROPERTY(BlueprintReadOnly) TArray<FName> CaseScenes;
    UPROPERTY(Transient, BlueprintReadOnly) TMap<FName,FString> CaseLabels;
    UPROPERTY(Transient, BlueprintReadOnly) TMap<FName,FString> CaseBriefs;
    UPROPERTY(Transient, BlueprintReadOnly) TMap<FName,FName> CaseById;
    UPROPERTY(Transient, BlueprintReadOnly) TMap<FName,FPersonRow> CasePeople;
    UPROPERTY(Transient, BlueprintReadOnly) TMap<FName,FCaseClueRow> CaseEvidence;
    UPROPERTY(BlueprintReadOnly) TArray<FName> People;
    UPROPERTY(BlueprintReadOnly) TArray<FName> Evidence;
    UPROPERTY(BlueprintReadOnly) TArray<FDeskPin> Pins;
    UPROPERTY(BlueprintReadOnly) TArray<FName> MatchedClues;
    UPROPERTY(Transient, BlueprintReadOnly) FPowerReadout Power;
    UPROPERTY(BlueprintReadOnly) TMap<FName, bool> Reports;
    UPROPERTY(BlueprintReadOnly) TMap<FName, int32> Depth;
    UPROPERTY(BlueprintReadOnly) TArray<FString> Journal;
    UPROPERTY(BlueprintReadOnly) FName ActiveEvent;
    UPROPERTY(BlueprintReadOnly) bool bBagOpen = false;
    UPROPERTY(BlueprintReadOnly) bool bDead = false;
    UPROPERTY(BlueprintReadOnly) bool bEnded = false;
    UPROPERTY(BlueprintReadOnly) FString PendingConsult;
    UPROPERTY(BlueprintReadOnly) TArray<FString> Promises;

    bool Pinned(FName Person, FName EvidenceId) const;
    int32 CorrectReports() const;
};

USTRUCT()
struct FShiftDelivery
{
    GENERATED_BODY()
    UPROPERTY() int32 DeliveryId = 0;
    UPROPERTY() FName OriginId;
    UPROPERTY() FName Subject;
    UPROPERTY() EDeliveryKind Kind = EDeliveryKind::Action;
    UPROPERTY() int32 Due = 0;
    UPROPERTY() FName Clue;
    UPROPERTY() FString Text;
    UPROPERTY() bool bCorrect = false;
    UPROPERTY() int32 TrustChange = 0;
    UPROPERTY() FName Reward;
    UPROPERTY() FName GrantItem;
    UPROPERTY() FShiftVitals TriggerCost;
    UPROPERTY() FName LeadScene;
    UPROPERTY() FName ChoiceEvent;
    UPROPERTY() bool bFailed = false;
    UPROPERTY() TArray<FStoryChange> Changes;
    UPROPERTY() TArray<FName> ExcludeEvents;
    UPROPERTY() FString Promise;
};

USTRUCT()
struct FShiftRun
{
    GENERATED_BODY()
    UPROPERTY() FOfficeSnapshot State;
    UPROPERTY() FShiftPower Grid;
    UPROPERTY() int32 RulesVersion = 0;
    UPROPERTY() int32 Seed = 0;
    UPROPERTY() int32 GridSeed = 0;
    UPROPERTY() FCasePlan CasePlan;
    UPROPERTY() TMap<FName,int32> CaseHours;
    UPROPERTY() FEventPlan EventPlan;
    UPROPERTY() TMap<FName,FString> StoryValues;
    UPROPERTY() TMap<FName,FName> EventChoices;
    UPROPERTY() TArray<FName> FailedEvents;
    UPROPERTY() TArray<FName> Excluded;
    UPROPERTY() FName HeardThisHour;
    UPROPERTY() TArray<FName> Seen;
    UPROPERTY() TArray<FName> Verified;
    UPROPERTY() TArray<FName> CheckedLeads;
    UPROPERTY() TMap<FName,FName> EarlyLeads;
    UPROPERTY() TArray<FName> Redeemed;
    UPROPERTY() int32 NextDeliveryId = 1;
    UPROPERTY() TArray<FShiftDelivery> Queue;
};

USTRUCT(BlueprintType)
struct FShiftArchive
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) int32 Completed = 0;
    UPROPERTY(BlueprintReadOnly) TArray<FName> Keepsakes;
};

UCLASS()
class UOfficeSave : public USaveGame
{
    GENERATED_BODY()
public:
    UPROPERTY() int32 SchemaVersion = 0;
    UPROPERTY() int64 SaveSerial = 0;
    UPROPERTY() TSet<FName> ConsumedCues;
    UPROPERTY() FShiftRun Run;
    UPROPERTY() FShiftArchive Archive;
};

// Derived lookup tables, rebuilt from the saved truth. Never inserted into the authored tables.
struct EMPTYPROJECT_API FCaseFiles
{
    TMap<FName,FPersonRow> People;
    TMap<FName,FCaseClueRow> Clues;
    TMap<FName,FName> Locations;
    TMap<FName,TArray<FName>> Leads;
    TMap<FName,FString> Traits;
    TMap<FName,FString> Corrections;
    static FName LeadId(FName Scene,int32 Index);
    void Build(const FCasePlan& Plan,const FCaseRules& Rules);
    bool ValidDisclosure(const UShiftSettings& Data,const FShiftRun& Candidate) const;
};

// World-independent gameplay. Only the owner holds GC references to settings.
class EMPTYPROJECT_API FShiftModel
{
public:
    const UShiftSettings* Data = nullptr;
    FShiftRun Run;
    FShiftArchive Archive;
    const FOfficeSnapshot& View() const { return Run.State; }
    FShiftResult Start(EShiftMemory Memory, int32 Seed, FShiftOpening Options = {});
    FDeskOffer Preview(const FDeskRequest& Request) const;
    FShiftResult Execute(const FDeskRequest& Request);
    void RefreshPower();
    void RefreshVisibility();
    void RestoreCases();
    void RevealCases(FShiftResult& Out);
    bool Compatible(const FShiftRun& Candidate) const;
    bool Compatible(const FShiftArchive& Candidate) const;
#if !UE_BUILD_SHIPPING
    void DebugTrigger(FName Id);
#endif
private:
    FCaseFiles Cases;
    void ProjectCases();
    void GrantLead(FName Scene,FName Source,FString& Receipt,FShiftResult& Out);
    void Apply(const FDeskRequest& Request, const FDeskOffer& Offer, FShiftResult& Out);
    void Step(const FDeskOffer& Offer, FShiftResult& Out);
    void Give(FName Id, FShiftResult& Out);
    void GrantSupply(FName Item, FString& Receipt, FShiftResult& Out);
    void ApplyStory(const TArray<FStoryChange>& Changes, const TArray<FName>& ExcludeEvents);
    bool ApplyEventCost(const FShiftVitals& Cost, FString& Receipt, FShiftResult& Out);
    void Schedule(FShiftDelivery D);
    FString Resolve(FShiftResult& Out);
    void RefreshPromises();
    void Trigger(FName Id, FShiftResult& Out);
    void Arrive(FShiftResult& Out);
    void End(bool bDied, FShiftResult& Out);
    void Note(const FString& Text, FShiftResult& Out);
    int32 Sources(FName Person, bool bOnlySupporting) const;
};
