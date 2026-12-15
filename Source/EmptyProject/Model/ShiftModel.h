#pragma once

#include "CoreMinimal.h"
#include "Model/ShiftData.h"
#include "GameFramework/SaveGame.h"
#include "ShiftModel.generated.h"

USTRUCT(BlueprintType)
struct FDeskRequest
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Action;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Subject;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Evidence;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Revision = 0;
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
struct FOfficeSnapshot
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) int32 Revision = 0;
    UPROPERTY(BlueprintReadOnly) int32 Hour = 0;
    UPROPERTY(BlueprintReadOnly) int32 EndHour = 0;
    UPROPERTY(BlueprintReadOnly) EShiftMemory Memory = EShiftMemory::None;
    UPROPERTY(BlueprintReadOnly) FShiftVitals Vitals;
    UPROPERTY(BlueprintReadOnly) TMap<FName, int32> Stock;
    UPROPERTY(BlueprintReadOnly) TArray<FName> People;
    UPROPERTY(BlueprintReadOnly) TArray<FName> Evidence;
    UPROPERTY(BlueprintReadOnly) TArray<FDeskPin> Pins;
    UPROPERTY(BlueprintReadOnly) TMap<FName, bool> Reports;
    UPROPERTY(BlueprintReadOnly) TMap<FName, int32> Depth;
    UPROPERTY(BlueprintReadOnly) TArray<FString> Journal;
    UPROPERTY(BlueprintReadOnly) FName ActiveEvent;
    UPROPERTY(BlueprintReadOnly) bool bBagOpen = false;
    UPROPERTY(BlueprintReadOnly) bool bRosterOpen = false;
    UPROPERTY(BlueprintReadOnly) bool bDead = false;
    UPROPERTY(BlueprintReadOnly) bool bEnded = false;
    UPROPERTY(BlueprintReadOnly) int32 Remaining = 0;
    UPROPERTY(BlueprintReadOnly) FString PendingConsult;
    UPROPERTY(BlueprintReadOnly) TArray<FString> Promises;

    bool Pinned(FName Person, FName EvidenceId) const;
    int32 CorrectReports() const;
};

USTRUCT()
struct FShiftDelivery
{
    GENERATED_BODY()
    UPROPERTY() int32 Due = 0;
    UPROPERTY() FName Clue;
    UPROPERTY() FString Text;
    UPROPERTY() FName Report;
    UPROPERTY() bool bCorrect = false;
    UPROPERTY() int32 TrustChange = 0;
    UPROPERTY() FName Reward;
    UPROPERTY() bool bRoster = false;
    UPROPERTY() bool bConsult = false;
    UPROPERTY() FString Promise;
};

USTRUCT()
struct FShiftRun
{
    GENERATED_BODY()
    UPROPERTY() FOfficeSnapshot State;
    UPROPERTY() int32 RulesVersion = 0;
    UPROPERTY() int32 Seed = 0;
    UPROPERTY() FName HeardThisHour;
    UPROPERTY() TArray<FName> Seen;
    UPROPERTY() TArray<FName> Verified;
    UPROPERTY() TArray<FName> Redeemed;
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
    UPROPERTY() FShiftRun Run;
    UPROPERTY() FShiftArchive Archive;
};

// World-independent gameplay. Only the owner holds GC references to settings.
class FShiftModel
{
public:
    const UShiftSettings* Data = nullptr;
    FShiftRun Run;
    FShiftArchive Archive;
    const FOfficeSnapshot& View() const { return Run.State; }
    void Start(EShiftMemory Memory, int32 Seed);
    FDeskOffer Preview(const FDeskRequest& Request) const;
    bool Accept(const FDeskRequest& Request);
    bool Step();
    bool NeedsStep() const;
    bool Compatible(const FShiftRun& Candidate) const;
    void Trigger(FName Id);
    void Note(const FString& Text);
private:
    void Give(FName Id);
    void Roster();
    void Schedule(FShiftDelivery D);
    void Resolve();
    void Arrive();
    void End(bool bDied);
    int32 Sources(FName Person, bool bOnlySupporting) const;
};
