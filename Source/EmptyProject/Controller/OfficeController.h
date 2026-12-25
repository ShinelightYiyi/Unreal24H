#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameModeBase.h"
#include "Model/ShiftSession.h"
#include "View/OfficeCamera.h"
#include "View/OfficeFixture.h"
#include "View/RoomStage.h"
#include "OfficeController.generated.h"

class UUserWidget;
class USoundBase;
class UPresentationDirector;
class URoomProfile;
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FDeskRefresh);

UCLASS()
class EMPTYPROJECT_API AOfficeMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    AOfficeMode();
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Office") FOfficeCameraStyle CameraStyle;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Office") TObjectPtr<URoomProfile> RoomProfile;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Office") TObjectPtr<UShiftSettings> Settings;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Office") TSubclassOf<UUserWidget> InterfaceClass;
    // One short non-looping cue, only when the new hour triggered a gameplay event.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Office") TObjectPtr<USoundBase> HourCue;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Presentation", meta=(RequiredAssetDataTags="RowStructure=/Script/EmptyProject.PresentationCueRow"))
    TObjectPtr<UDataTable> PresentationCues;
    // Event row ID -> panel. Unassigned events remain actionable in the notebook.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Office") TMap<FName,EDeskStation> EventStations;
};

UCLASS()
class EMPTYPROJECT_API AOfficeController : public APlayerController
{
    GENERATED_BODY()
public:
    AOfficeController();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void PlayerTick(float DeltaSeconds) override;
    virtual bool InputKey(const FInputKeyEventArgs& Params) override;

    UPROPERTY(BlueprintReadOnly, Category="Office") TObjectPtr<UShiftSession> Session;
    UPROPERTY(Transient, BlueprintReadOnly, Category="Office") TObjectPtr<URoomProfile> RoomProfile;
    UPROPERTY(BlueprintReadOnly, Category="Office") EDeskStation Screen = EDeskStation::Home;
    UPROPERTY(BlueprintReadOnly, Category="Office") EDeskStation Hover = EDeskStation::Desk;
    // Selections are local to this controller. Only disclosed cases and received leads are selectable.
    UPROPERTY(BlueprintReadOnly, Category="Office") FName SelectedCase;
    UPROPERTY(BlueprintReadOnly, Category="Office") FName SelectedPerson;
    UPROPERTY(BlueprintReadOnly, Category="Office") FName SelectedLead;
    UPROPERTY(BlueprintReadOnly, Category="Office") int32 SelectedLine = 0;
    UFUNCTION(BlueprintCallable, Category="Office") void SelectLine(int32 Line);
    UFUNCTION(BlueprintCallable, Category="Office") void AdjustVoltage(bool bRaise);
    UPROPERTY(BlueprintReadOnly, Category="Office") FString Feedback;
    UPROPERTY(BlueprintReadOnly, Category="Office") int32 NewRecords = 0;
    UPROPERTY(BlueprintReadOnly, Category="Office") bool bConfirm = false;
    UPROPERTY(BlueprintReadOnly, Category="Office") FDeskRequest Pending;
    UPROPERTY(BlueprintAssignable, Category="Office") FDeskRefresh OnDisplay;
    UPROPERTY(BlueprintReadOnly, Category="Office") FName ActiveZone = TEXT("Desk");
    UPROPERTY(BlueprintReadOnly, Category="Office") FName HoverZone;
    UFUNCTION(BlueprintPure, Category="Office") bool IsRoom() const { return CameraView.IsRoom(); }
    UFUNCTION(BlueprintPure, Category="Office") FString SceneHint() const;
    UFUNCTION(BlueprintPure, Category="Office") bool IsRoomTurnVisible() const;
    // -1 turns left and +1 turns right. Both arrive at the other fixed view.
    UFUNCTION(BlueprintCallable, Category="Office") void TurnRoom(int32 Direction);
    UFUNCTION(BlueprintCallable, Category="Office") bool FocusZone(FName Zone);
    UFUNCTION(BlueprintPure, Category="Office") EDeskStation EventStation() const;
    UFUNCTION(BlueprintPure, Category="Presentation") bool IsPresenting() const;
    UFUNCTION(BlueprintPure, Category="Presentation") bool IsHourTransitionActive() const { return CameraView.HourTransition.IsActive(); }
    const FHourTransition& GetHourTransition() const { return CameraView.HourTransition; }
    UFUNCTION(BlueprintCallable, Category="Presentation") void SkipPresentation();
    UFUNCTION(BlueprintCallable, Category="Office") void RetrySave();
    UFUNCTION(BlueprintCallable, Category="Office") void OpenStation(EDeskStation Station);
    UFUNCTION(BlueprintCallable, Category="Office") void SelectCase(FName SceneId);
    UFUNCTION(BlueprintPure, Category="Office") TArray<FName> CasePeople() const;
    UFUNCTION(BlueprintCallable, Category="Office") void SelectPerson(FName Person);
    UFUNCTION(BlueprintPure, Category="Office") TArray<FName> UnverifiedLeads() const;
    UFUNCTION(BlueprintCallable, Category="Office") void SelectLead(FName Clue);
    UPROPERTY(BlueprintReadOnly, Category="Office") bool bFullDay = false;
    UPROPERTY(BlueprintReadOnly, Category="Office") bool bInStudio = false;
    UFUNCTION(BlueprintCallable, Category="Office") void ChooseDuration(bool bSurvival);
    UFUNCTION(BlueprintPure, Category="Office") int32 QuizSecondsLeft() const;
    UFUNCTION(BlueprintCallable, Category="Office") void AnswerQuiz(int32 Index);
    UFUNCTION(BlueprintCallable, Category="Office") void BeginShift(EShiftMemory Memory);
    UFUNCTION(BlueprintCallable, Category="Office") void ContinueShift();
    UFUNCTION(BlueprintCallable, Category="Office") void Submit(FDeskRequest Request);
    UFUNCTION(BlueprintCallable, Category="Office") void Confirm();
    UFUNCTION(BlueprintCallable, Category="Office") void Back();
    UFUNCTION(BlueprintCallable, Category="Office") void ReturnHome();
    void Debug(FName Field, int32 Amount, FName Key = NAME_None);
    void RestartTest();
private:
#if WITH_DEV_AUTOMATION_TESTS
    friend class FOfficeCueIntegration;
    friend class FConfiguredRoomTest;
    friend class FRoomPrinterInspectionTest;
#endif
    friend class ARoomHUD;
    FOfficeCameraView CameraView;
    FRoomStage Room;
    TWeakObjectPtr<AOfficeFixture> Hovered;
    TWeakObjectPtr<ARoomHotspot> Pressed;
    FName PressedKey;
    int32 PressedRevision = 0;
    FGuid PressedRun;
    float TurnRemaining = 0;
    bool bZoneCue = false;
    bool bStationCue = false;
    bool Turning() const { return TurnRemaining > 0.f; }
    void ApplyBindings();
    void DispatchNavigation();
    FName StationZone(EDeskStation Station) const;
    void ResetCamera();
    bool MoveTo(FName Zone, int32 Direction = 0);
    bool NavigateTo(FName Zone, int32 Direction);
    UPROPERTY() TObjectPtr<UPresentationDirector> Director;
    UPROPERTY() TObjectPtr<UUserWidget> Interface;
    UPROPERTY() TArray<TObjectPtr<AOfficeFixture>> Props;
    EDeskStation Previous = EDeskStation::Desk;
    bool bStarted = false;
    EShiftMemory StartingMemory = EShiftMemory::None;
    double QuizDeadline = 0;
    void StartOffice(int32 Answer);
    void RefreshSelection();
    void Changed();
    void Enter(const FShiftResult* Opening = nullptr, bool bAnswered = false);
    void Commit(FDeskRequest Request);
    AOfficeFixture* Trace() const;
    void OnPresentationIdle();
    void Present(const FShiftResult& Result);
    void DispatchFacts(const TArray<FShiftFact>& Facts);
    void AdvanceHourTransition(float Dt);
    TArray<FShiftFact> DeferredFacts;
    bool bDispatching = false;
    bool CanInteract() const { return !bDispatching && !Turning() && !IsHourTransitionActive() && !IsPresenting(); }
};
