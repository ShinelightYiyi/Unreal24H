#include "Controller/OfficeController.h"
#include "View/OfficeView.h"
#include "Controller/PresentationDirector.h"
#include "EngineUtils.h"
#include "InputKeyEventArgs.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

using EStation = EDeskStation;

AOfficeMode::AOfficeMode()
{
    PlayerControllerClass = AOfficeController::StaticClass();
    DefaultPawnClass = nullptr;
    InterfaceClass = UOfficeView::StaticClass();
    EventStations.Add("EVT_PRINT_03", EStation::Printer);
    static ConstructorHelpers::FObjectFinderOptional<USoundBase> Ping(TEXT("/Engine/EngineSounds/1kSineTonePing.1kSineTonePing"));
    HourCue = Ping.Get();
}

AOfficeController::AOfficeController()
{
    bAutoManageActiveCameraTarget = false;
    bShowMouseCursor = true;
}

void AOfficeController::BeginPlay()
{
    Super::BeginPlay();
    if (!IsLocalController()) return;
    const auto* Mode = GetWorld()->GetAuthGameMode<AOfficeMode>();
    if (!Mode) return;
    Session = GetGameInstance()->GetSubsystem<UShiftSession>();
    Session->BindScene(Mode->Settings);
    Director = NewObject<UPresentationDirector>(this);
    Director->Initialize(this,Mode->PresentationCues);
    Director->WasConsumed.BindUObject(Session.Get(), &UShiftSession::HasConsumedCue);
    Director->MarkConsumed.BindUObject(Session.Get(), &UShiftSession::ConsumeCue);
    Director->OnIdle.BindUObject(this, &AOfficeController::OnPresentationIdle);
    for (TActorIterator<AOfficeFixture> It(GetWorld()); It; ++It) Props.Add(*It);
    CameraView.Begin(*this,Mode->CameraStyle);
    SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
    if (Mode->InterfaceClass)
    {
        Interface = CreateWidget<UUserWidget>(this, Mode->InterfaceClass);
        if (Interface) Interface->AddToViewport();
    }
    if (Session->HasRun()) Enter();
    else Changed();
}

void AOfficeController::EndPlay(const EEndPlayReason::Type Reason)
{
    if (Director)
    {
        Director->OnIdle.Unbind();
        Director->Reset();
    }
    if (Interface) Interface->RemoveFromParent();
    Super::EndPlay(Reason);
}

bool AOfficeController::IsPresenting() const
{
    return Director && Director->IsBlocking();
}

void AOfficeController::SkipPresentation()
{
    if (Director && !bDispatching) Director->Skip();
}

void AOfficeController::OnPresentationIdle()
{
    if (bDispatching) return; // Synchronous clips finish inside a batch.
    SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
    bShowMouseCursor = true;
    Changed();
}

void AOfficeController::Changed()
{
    if (Interface) Interface->SetVisibility(IsPresenting() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
    if (IsPresenting()) { CameraView.CancelFade(*this); return; }
    TGuardValue<bool> Guard(bDispatching,true);
    if (Session)
    {
        const auto Target = EventStation();
        for (AOfficeFixture* Prop : Props)
            if (IsValid(Prop)) Prop->Display(Session->Read(), Target == Prop->Station);
    }
    OnDisplay.Broadcast();
}

EStation AOfficeController::EventStation() const
{
    if (!Session || Session->Read().ActiveEvent.IsNone()) return EStation::Desk;
    if (const auto* Mode = GetWorld()->GetAuthGameMode<AOfficeMode>())
    {
        const auto Value = Mode->EventStations.FindRef(Session->Read().ActiveEvent);
        if (Value >= EStation::Clock && Value <= EStation::Notebook) return Value;
    }
    return EStation::Notebook;
}

void AOfficeController::Enter(const FShiftResult* Opening)
{
    Director->Reset();
    CameraView.FocusZone(*this, "Desk");
    ActiveZone = "Desk";
    HoverZone = NAME_None;
    bStarted = true;
    NewRecords = 0;
    bConfirm = false;
    const auto& S = Session->Read();
    bInStudio = false;
    bFullDay = S.bFullDay;
    SelectedLine = 0;
    SelectedPerson = S.People.IsEmpty() ? NAME_None : S.People[0];
    Screen = S.bEnded ? EStation::Summary : EventStation();
    Feedback = S.bBagOpen ? TEXT("本班次已恢复，查看笔记确认待办。") : TEXT("点 6 补给架，拆开密封纸袋。");
    if (Opening)
    {
        if (!Opening->Feedback.IsEmpty()) Feedback = Opening->Feedback + TEXT("  ") + Feedback;
        TGuardValue<bool> Guard(bDispatching,true);
        Present(*Opening);
    }
    Changed();
}

void AOfficeController::ChooseDuration(bool bSurvival)
{
    if (!CanInteract() || bInStudio || Screen != EStation::Home) return;
    bFullDay = bSurvival;
    OnDisplay.Broadcast();
}

void AOfficeController::BeginShift(EShiftMemory Memory)
{
    if (!CanInteract() || bInStudio || Screen != EStation::Home || !Session->Settings()) return;
    StartingMemory = Memory;
    const int32 Duration = Session->Settings()->Quiz.Seconds;
    if (Duration <= 0) { StartOffice(INDEX_NONE); return; }
    bInStudio = true;
    QuizDeadline = FPlatformTime::Seconds() + Duration;
    Changed();
}

int32 AOfficeController::QuizSecondsLeft() const
{
    return bInStudio ? FMath::Max(0,FMath::CeilToInt32(QuizDeadline-FPlatformTime::Seconds())) : 0;
}

void AOfficeController::AnswerQuiz(int32 Index)
{
    if (!CanInteract() || !bInStudio || Screen != EStation::Home) return;
    bInStudio = false;
    StartOffice(FPlatformTime::Seconds() < QuizDeadline ? Index : INDEX_NONE);
}

void AOfficeController::StartOffice(int32 Answer)
{
    FShiftResult Opening;
    bool bSandbox = false;
#if WITH_DEV_AUTOMATION_TESTS
    // Offscreen input tests can exercise the actual opening without touching player saves.
    bSandbox = FParse::Param(FCommandLine::Get(),TEXT("OfficeClicks"));
#endif
    if (Session->Start(StartingMemory,Session->Settings()->Seed,bSandbox,&Opening,{bFullDay,Answer})) Enter(&Opening);
    else Changed();
}

void AOfficeController::ContinueShift()
{
    if (!CanInteract() || bInStudio || Screen != EStation::Home) return;
    if (Session->Resume()) Enter();
    else Changed();
}

void AOfficeController::ReturnHome()
{
    if (!CanInteract()) return;
    const auto* Mode = GetWorld()->GetAuthGameMode<AOfficeMode>();
    if (!Mode || !Session->LeaveToMenu(Mode->Settings)) { Changed(); return; }
    Director->Reset();
    CameraView.FocusZone(*this,"Desk");
    ActiveZone = "Desk";
    bInStudio = bStarted = bConfirm = false;
    Screen = EStation::Home;
    Changed();
}

void AOfficeController::RetrySave()
{
    if (!CanInteract() || !Session) return;
    Session->RetrySave();
    Changed();
}

bool AOfficeController::FocusZone(FName Zone)
{
    if (!CanInteract() || !bStarted || bConfirm || Session->Read().bEnded || Zone == ActiveZone ||
        Screen == EStation::Pause || Screen == EStation::Debug || !CameraView.FocusZone(*this,Zone)) return false;
    ActiveZone = Zone;
    HoverZone = NAME_None;
    Screen = Hover = EStation::Desk;
    {
        TGuardValue<bool> Guard(bDispatching,true);
        Director->Enqueue(EPresentationHook::ZoneEntered,Zone);
    }
    Changed();
    return true;
}

void AOfficeController::OpenStation(EStation NewScreen)
{
    if (!CanInteract() || !bStarted || bConfirm || Screen == NewScreen ||
        NewScreen > EStation::Power || Session->Read().bEnded || NewScreen == EStation::Home || NewScreen == EStation::Summary) return;
#if UE_BUILD_SHIPPING
    if (NewScreen == EStation::Debug) return;
#endif
    if (NewScreen == EStation::Pause || NewScreen == EStation::Debug)
    {
        if (Screen != EStation::Pause && Screen != EStation::Debug) Previous = Screen;
    }
    const bool bRestoring = (Screen == EStation::Pause || Screen == EStation::Debug) && Previous == NewScreen;
    Screen = NewScreen;
    if (Screen == EStation::Notebook) NewRecords = 0;
    if (Screen != EStation::Desk) { HoverZone = NAME_None; Hover = EStation::Desk; CurrentMouseCursor = EMouseCursor::Default; }
    if (!bRestoring && Screen == EStation::Power)
        Feedback = TEXT("选择线路，升降电压，让三根指针回到绿区。");
    if (!bRestoring && ((Screen >= EStation::Clock && Screen <= EStation::Notebook) || Screen == EStation::Power))
    {
        TGuardValue<bool> Guard(bDispatching,true);
        Director->Enqueue(EPresentationHook::StationOpened, FName(*StaticEnum<EDeskStation>()->GetNameStringByValue(int64(Screen))));
    }
    Changed();
}

void AOfficeController::Back()
{
    if (!CanInteract()) return;
    if (Screen == EStation::Desk && ActiveZone != "Desk" && !bConfirm) { FocusZone("Desk"); return; }
    if (bConfirm) { bConfirm = false; OnDisplay.Broadcast(); return; }
    if (Screen == EStation::Summary) { ReturnHome(); return; }
    if (Screen == EStation::Home)
    {
        if (bInStudio) { bInStudio = false; Changed(); }
        return;
    }
    OpenStation((Screen == EStation::Pause || Screen == EStation::Debug) ? Previous : EStation::Desk);
}

void AOfficeController::SelectPerson(FName Person)
{
    if (!CanInteract() || !bStarted || bConfirm || !Session->Read().People.Contains(Person)) return;
    SelectedPerson = Person;
    OnDisplay.Broadcast();
}

void AOfficeController::SelectLine(int32 Line)
{
    if (!CanInteract() || Screen != EStation::Power || bConfirm || !Session->Read().Power.Volts.IsValidIndex(Line)) return;
    SelectedLine = Line;
    OnDisplay.Broadcast();
}

void AOfficeController::AdjustVoltage(bool bRaise)
{
    if (Screen == EStation::Power)
        Submit(Session->MakeRequest("AdjustVoltage",FName(*FString::Printf(TEXT("Line%d"),SelectedLine+1)),bRaise ? "Raise" : "Lower"));
}

void AOfficeController::Submit(FDeskRequest Request)
{
    if (!CanInteract() || bConfirm || !bStarted || Screen == EStation::Pause || Screen == EStation::Debug) return;
    auto Offer = Session->PreviewAction(Request);
    if (!Offer.Allowed()) { Feedback = Offer.Reason; OnDisplay.Broadcast(); return; }
    if (Offer.Hours || !Offer.Warning.IsEmpty() || !Offer.Cost.IsZero())
    {
        bConfirm = true;
        Pending = Request;
        OnDisplay.Broadcast();
    }
    else Commit(Request);
}

void AOfficeController::Confirm()
{
    if (!CanInteract() || !bConfirm) return;
    bConfirm = false;
    Commit(Pending);
}

void AOfficeController::Commit(FDeskRequest Q)
{
    TGuardValue<bool> Guard(bDispatching,true);
    const FShiftResult Result = Session->Execute(Q);
    if (!Result.bAccepted) { Feedback = Result.Reason; Changed(); return; }
    if (Q.Action == "Pin" && Session->Read().Pinned(Q.Subject,Q.Evidence)) SelectedPerson = Q.Subject;
    Feedback = Result.Feedback;
    NewRecords += Result.NewRecords;
    Present(Result);
    Changed();
}

void AOfficeController::Present(const FShiftResult& Result)
{
    using EHook = EPresentationHook;
    const auto& S = Session->Read();
    bool bAdvanced = false;
    for (const auto& Fact : Result.Facts)
    {
        switch (Fact.Type)
        {
        case EShiftFact::ActionCommitted: Director->Enqueue(EHook::ActionCommitted, Fact.Id); break;
        case EShiftFact::ClueReceived: Director->Enqueue(EHook::ClueReceived, Fact.Id); break;
        case EShiftFact::DeliveryArrived: Director->Enqueue(EHook::DeliveryArrived, Fact.Id); break;
        case EShiftFact::EventTriggered:
            Director->Enqueue(EHook::EventTriggered, Fact.Id);
            if (S.ActiveEvent == Fact.Id) Director->Enqueue(EHook::BeforeOptions, Fact.Id);
            break;
        case EShiftFact::HourAdvanced:
            bAdvanced = true;
            Director->Enqueue(EHook::HourAdvanced,FName(*FString::Printf(TEXT("%02d"),Fact.Hour)));
            break;
        case EShiftFact::ClueMatched: Director->Enqueue(EHook::ClueMatched, Fact.Id); break;
        case EShiftFact::PowerLost: Director->Enqueue(EHook::PowerLost, Fact.Id); break;
        case EShiftFact::PowerRestored: Director->Enqueue(EHook::PowerRestored, Fact.Id); break;
        case EShiftFact::ChoiceFailed: Director->Enqueue(EHook::ChoiceFailed, Fact.Id); break;
        case EShiftFact::ShiftEnded: Director->Enqueue(EHook::ShiftEnded,Fact.Id); break;
        }
    }
    if (bAdvanced)
    {
        Screen = EventStation();
        if (!IsPresenting())
        {
            const auto* Mode = GetWorld()->GetAuthGameMode<AOfficeMode>();
            CameraView.OnClockChanged(*this,Mode ? Mode->HourCue.Get() : nullptr);
        }
    }
    if (S.bEnded) Screen = EStation::Summary;
}

void AOfficeController::Debug(FName Field, int32 Amount, FName Key)
{
#if !UE_BUILD_SHIPPING
    if (!CanInteract() || Screen != EStation::Debug) return;
    Session->DebugEdit(Field, Amount, Key);
    if (Field == "Event") Screen = EventStation();
    Changed();
#endif
}

void AOfficeController::RestartTest()
{
#if !UE_BUILD_SHIPPING
    FShiftResult Opening;
    if (CanInteract() && Session->Start(Session->Read().Memory, Session->Seed(),true,&Opening,{bFullDay})) Enter(&Opening);
#endif
}

const AOfficeFixture* AOfficeController::Trace() const
{
    FHitResult Hit;
    if (GetHitResultUnderCursor(ECC_Visibility,false,Hit))
    {
        return Cast<AOfficeFixture>(Hit.GetActor());
    }
    return nullptr;
}

bool AOfficeController::InputKey(const FInputKeyEventArgs& Args)
{
    if (Session && Args.Event == IE_Pressed)
    {
        const FKey K = Args.Key;
        if (IsPresenting())
        {
            if (K == EKeys::Escape || K == EKeys::SpaceBar) SkipPresentation();
            return true;
        }
        if (bInStudio)
        {
            if (K == EKeys::RightMouseButton || K == EKeys::Escape) Back();
            return true;
        }
        if (K == EKeys::RightMouseButton) { Back(); return true; }
        if (K == EKeys::Escape || K == EKeys::P)
        {
            if (bConfirm || Screen == EStation::Pause || Screen == EStation::Debug) Back();
            else OpenStation(EStation::Pause);
            return true;
        }
        if (K == EKeys::F1) { if (Screen == EStation::Debug) Back(); else OpenStation(EStation::Debug); return true; }
        if (Screen == EStation::Desk && K == EKeys::LeftMouseButton && !bConfirm)
        {
            if (const AOfficeFixture* Hit = Trace())
            {
                if (!Hit->TargetZone.IsNone()) FocusZone(Hit->TargetZone);
                else if (Hit->Station != EStation::Desk) OpenStation(Hit->Station);
            }
            return true;
        }
        const FKey Keys[] = {EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six,EKeys::Seven,EKeys::Eight};
        if (Screen != EStation::Pause && Screen != EStation::Debug)
            for (int32 I=0; I<int32(UE_ARRAY_COUNT(Keys)); ++I)
                if (K==Keys[I]) { OpenStation(I==7 ? EStation::Power : EStation(I+1)); return true; }
    }
    return Super::InputKey(Args);
}

void AOfficeController::PlayerTick(float Dt)
{
    Super::PlayerTick(Dt);
    if (!Session || IsPresenting()) return;
    if (bInStudio && QuizSecondsLeft() == 0) AnswerQuiz(INDEX_NONE);
    float TurnAxis = 0.f;
    const AOfficeFixture* Focus = nullptr;
    if (Screen == EStation::Desk)
    {
        const auto* Item = Trace();
        Hover = Item ? Item->Station : EStation::Desk;
        HoverZone = Item ? Item->TargetZone : NAME_None;
        CurrentMouseCursor = Hover == EStation::Desk && HoverZone.IsNone() ? EMouseCursor::Default : EMouseCursor::Hand;
        float X,Y;
        int32 W,H;
        GetViewportSize(W,H);
        if (GetMousePosition(X,Y) && W && H && X >= 0 && X < W && Y > .14f*H && Y < .80f*H && (X < .04f*W || X > .96f*W))
            TurnAxis = X < .5f*W ? -1.f : 1.f;
    }
    else if (Screen >= EStation::Clock && Screen <= EStation::Notebook)
    {
        for (AOfficeFixture* Item : Props) if (IsValid(Item) && Item->Station == Screen)
        {
            Focus = Item;
            break;
        }
    }
    CameraView.Update(*this,Dt,Screen == EStation::Desk,TurnAxis,Focus);
}
