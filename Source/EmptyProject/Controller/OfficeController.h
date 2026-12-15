#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameModeBase.h"
#include "Model/ShiftSession.h"
#include "View/OfficeCamera.h"
#include "View/OfficeFixture.h"
#include "OfficeController.generated.h"

class UUserWidget;
class USoundBase;
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FDeskRefresh);

UCLASS()
class EMPTYPROJECT_API AOfficeMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    AOfficeMode();
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Office") FOfficeCameraStyle CameraStyle;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Office") TObjectPtr<UShiftSettings> Settings;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Office") TSubclassOf<UUserWidget> InterfaceClass;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Office") TObjectPtr<USoundBase> HourCue;
};

UCLASS()
class EMPTYPROJECT_API AOfficeController : public APlayerController
{
    GENERATED_BODY()
public:
    AOfficeController();
    virtual void BeginPlay() override;
    virtual void PlayerTick(float DeltaSeconds) override;
    virtual bool InputKey(const FInputKeyEventArgs& Params) override;

    UPROPERTY(BlueprintReadOnly, Category="Office") TObjectPtr<UShiftSession> Session;
    UPROPERTY(BlueprintReadOnly, Category="Office") EDeskStation Screen = EDeskStation::Home;
    UPROPERTY(BlueprintReadOnly, Category="Office") EDeskStation Hover = EDeskStation::Desk;
    UPROPERTY(BlueprintReadOnly, Category="Office") FName SelectedPerson;
    UPROPERTY(BlueprintReadOnly, Category="Office") FString Feedback;
    UPROPERTY(BlueprintReadOnly, Category="Office") int32 NewRecords = 0;
    UPROPERTY(BlueprintReadOnly, Category="Office") bool bConfirm = false;
    UPROPERTY(BlueprintReadOnly, Category="Office") FDeskRequest Pending;
    UPROPERTY(BlueprintAssignable, Category="Office") FDeskRefresh OnDisplay;
    UFUNCTION(BlueprintCallable, Category="Office") void OpenStation(EDeskStation Station);
    UFUNCTION(BlueprintCallable, Category="Office") void SelectPerson(FName Person);
    UFUNCTION(BlueprintCallable, Category="Office") void BeginShift(EShiftMemory Memory);
    UFUNCTION(BlueprintCallable, Category="Office") void ContinueShift();
    UFUNCTION(BlueprintCallable, Category="Office") void Submit(FDeskRequest Request);
    UFUNCTION(BlueprintCallable, Category="Office") void Confirm();
    UFUNCTION(BlueprintCallable, Category="Office") void Back();
    UFUNCTION(BlueprintCallable, Category="Office") void ReturnHome();
    void Debug(FName Field, int32 Amount, FName Key = NAME_None);
    void RestartTest();
private:
    FOfficeCameraView CameraView;
    UPROPERTY() TObjectPtr<UUserWidget> Interface;
    UPROPERTY() TArray<TObjectPtr<AOfficeFixture>> Props;
    EDeskStation Previous = EDeskStation::Desk;
    bool bStarted = false;
    void Changed();
    void Enter();
    void Commit(FDeskRequest Request);
    EDeskStation Trace() const;
};
