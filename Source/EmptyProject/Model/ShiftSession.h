#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Model/ShiftModel.h"
#include "ShiftSession.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FShiftHourEvent, int32, Hour);

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FShiftCommitted, const FShiftResult&, Result);

UCLASS()
class EMPTYPROJECT_API UShiftSession : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    // Scene binding never starts a new run or discards one already in progress.
    void BindScene(UShiftSettings* InSettings);
    void Configure(UShiftSettings* InSettings);
    bool LeaveToMenu(UShiftSettings* InSettings);
    bool HasRun() const { return Read().RunId.IsValid(); }
    const FOfficeSnapshot& Read() const { return Model.View(); }
    const FPersonRow* Person(FName Id) const
    {
        if (!Rules || !Read().People.Contains(Id)) return nullptr;
        if (const auto* Card=Read().CasePeople.Find(Id)) return Card;
        return Rules->Person(Id);
    }
    const FCaseClueRow* Clue(FName Id) const
    {
        if (!Rules || !Read().Evidence.Contains(Id)) return nullptr;
        if (const auto* Card=Read().CaseEvidence.Find(Id)) return Card;
        return Rules->Clue(Id);
    }
    const FShiftArchive& History() const { return Model.Archive; }
    const UShiftSettings* Settings() const { return Rules; }
    const FString& Issue() const { return Problem; }
    int32 Seed() const { return Model.Run.Seed; }
    int32 RestartSeed() const { return NextTestSeed.Get(Seed()); }
    FString EventStatus(FName Id) const
    {
        return Rules ? Model.Run.EventPlan.Status(*Rules,Model.Run,Id) : FString();
    }
    UFUNCTION(BlueprintPure, Category="Survivor") bool CanResume() const { return bResume; }
    UFUNCTION(BlueprintPure, Category="Survivor") bool IsSandbox() const { return bSandbox; }
    UFUNCTION(BlueprintPure, Category="Survivor") FShiftArchive GetArchive() const { return History(); }
    UFUNCTION(BlueprintPure, Category="Survivor") FString GetIssue() const { return Problem; }
    UFUNCTION(BlueprintPure, Category="Survivor") UShiftSettings* GetSettings() const { return Rules; }
    bool Start(EShiftMemory Memory, int32 Seed, bool bTest = false, FShiftResult* Opening = nullptr, FShiftOpening Options = {});
    bool Resume();
    FShiftResult Execute(const FDeskRequest& Request);
    bool HasConsumedCue(FName CueId) const { return ConsumedCues.Contains(CueId); }
    void ConsumeCue(FName CueId);
    UFUNCTION(BlueprintPure, Category="Survivor") FDeskRequest MakeRequest(FName Action, FName Subject, FName Evidence) const;
    UFUNCTION(BlueprintPure, Category="Survivor") bool HasUnsavedChanges() const { return bUnsaved; }
    UFUNCTION(BlueprintCallable, Category="Survivor") bool RetrySave();
    void DebugEdit(FName Field, int32 Amount, FName Key = NAME_None);
    UFUNCTION(BlueprintPure, Category="Survivor") FOfficeSnapshot GetSnapshot() const { return Read(); }
    UFUNCTION(BlueprintPure, Category="Survivor") FDeskOffer PreviewAction(FDeskRequest Request) const { return Model.Preview(Request); }
    UPROPERTY(BlueprintAssignable, Category="Survivor") FShiftCommitted OnCommitted;
    UPROPERTY(BlueprintAssignable, Category="Survivor") FShiftHourEvent OnHourResolved;
private:
#if WITH_DEV_AUTOMATION_TESTS
    friend class FOfficeDiskTest;
    friend class FSessionLifecycle;
    bool bFailSaveForTest = false;
#endif
    static constexpr int32 CurrentSchema = 3;
    FString OfficeSaveSlot = TEXT("Survivor_Office_03");
    TSet<FName> ConsumedCues;
    UPROPERTY() TObjectPtr<UShiftSettings> Rules;
    FShiftModel Model;
    TOptional<int32> NextTestSeed;
    FString Problem;
    bool bResume = false;
    bool bSandbox = false;
    bool bProcessing = false;
    bool Check();
    bool bUnsaved = false;
    int32 LastRevision = 0;
    int64 SaveSerial = 0;
    FString SlotFor(int64 Serial) const { return (Serial & 1) ? OfficeSaveSlot : OfficeSaveSlot + TEXT("_B"); }
    UOfficeSave* LoadLatest();
    EShiftSaveStatus Save();
};
