#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Model/ShiftModel.h"
#include "ShiftSession.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FShiftHourEvent, int32, Hour);

UCLASS()
class EMPTYPROJECT_API UShiftSession : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    void Configure(UShiftSettings* InSettings);
    const FOfficeSnapshot& Read() const { return Model.View(); }
    const FShiftArchive& History() const { return Model.Archive; }
    const UShiftSettings* Settings() const { return Rules; }
    const FString& Issue() const { return Problem; }
    int32 Seed() const { return Model.Run.Seed; }
    UFUNCTION(BlueprintPure, Category="Survivor") bool CanResume() const { return bResume; }
    UFUNCTION(BlueprintPure, Category="Survivor") bool IsSandbox() const { return bSandbox; }
    UFUNCTION(BlueprintPure, Category="Survivor") FShiftArchive GetArchive() const { return History(); }
    UFUNCTION(BlueprintPure, Category="Survivor") FString GetIssue() const { return Problem; }
    UFUNCTION(BlueprintPure, Category="Survivor") UShiftSettings* GetSettings() const { return Rules; }
    bool Start(EShiftMemory Memory, int32 Seed, bool bTest = false);
    bool Resume();
    bool Execute(const FDeskRequest& Request);
    void DebugEdit(FName Field, int32 Amount, FName Key = NAME_None);
    UFUNCTION(BlueprintPure, Category="Survivor") FOfficeSnapshot GetSnapshot() const { return Read(); }
    UFUNCTION(BlueprintPure, Category="Survivor") FDeskOffer PreviewAction(FDeskRequest Request) const { return Model.Preview(Request); }
    UPROPERTY(BlueprintAssignable, Category="Survivor") FShiftHourEvent OnHourResolved;
private:
#if WITH_DEV_AUTOMATION_TESTS
    friend class FOfficeDiskTest;
#endif
    FString OfficeSaveSlot = TEXT("Survivor_Office_01");
    UPROPERTY() TObjectPtr<UShiftSettings> Rules;
    FShiftModel Model;
    FString Problem;
    bool bResume = false;
    bool bSandbox = false;
    bool bProcessing = false;
    bool Check();
    void FlushHours();
    void Save();
};
