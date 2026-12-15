#include "Controller/OfficeController.h"
#include "View/OfficeView.h"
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
    Session->Configure(Mode->Settings);
    for (TActorIterator<AOfficeFixture> It(GetWorld()); It; ++It) Props.Add(*It);
    CameraView.Begin(*this,Mode->CameraStyle);
    SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
    if (Mode->InterfaceClass)
    {
        Interface = CreateWidget<UUserWidget>(this, Mode->InterfaceClass);
        if (Interface) Interface->AddToViewport();
    }
    Changed();
}

void AOfficeController::Changed()
{
    if (Session)
        for (AOfficeFixture* Prop : Props) if (IsValid(Prop)) Prop->Display(Session->Read());
    OnDisplay.Broadcast();
}

void AOfficeController::Enter()
{
    bStarted = true;
    NewRecords = 0;
    bConfirm = false;
    const auto& S = Session->Read();
    SelectedPerson = S.People.IsEmpty() ? NAME_None : S.People[0];
    Screen = S.bEnded ? EStation::Summary : S.ActiveEvent.IsNone() ? EStation::Desk : EStation::Printer;
    Feedback = S.bBagOpen ? TEXT("本班次已恢复，查看笔记确认待办。") : TEXT("先点击补给架，拆开密封纸袋。");
    Changed();
}

void AOfficeController::BeginShift(EShiftMemory Memory)
{
    if (Screen != EStation::Home) return;
    if (Session->Settings() && Session->Start(Memory,Session->Settings()->Seed)) Enter();
    else Changed();
}

void AOfficeController::ContinueShift()
{
    if (Screen != EStation::Home) return;
    if (Session->Resume()) Enter();
    else Changed();
}

void AOfficeController::ReturnHome()
{
    if (const auto* Mode = GetWorld()->GetAuthGameMode<AOfficeMode>()) Session->Configure(Mode->Settings);
    bStarted = bConfirm = false;
    Screen = EStation::Home;
    Changed();
}

void AOfficeController::OpenStation(EStation NewScreen)
{
    if (!bStarted || bConfirm || Session->Read().bEnded || NewScreen == EStation::Home || NewScreen == EStation::Summary) return;
#if UE_BUILD_SHIPPING
    if (NewScreen == EStation::Debug) return;
#endif
    if (NewScreen == EStation::Pause || NewScreen == EStation::Debug)
    {
        if (Screen != EStation::Pause && Screen != EStation::Debug) Previous = Screen;
    }
    Screen = NewScreen;
    if (Screen == EStation::Notebook) NewRecords = 0;
    if (Screen != EStation::Desk) { Hover = EStation::Desk; CurrentMouseCursor = EMouseCursor::Default; }
    OnDisplay.Broadcast();
}

void AOfficeController::Back()
{
    if (bConfirm) { bConfirm = false; OnDisplay.Broadcast(); return; }
    if (Screen == EStation::Summary) { ReturnHome(); return; }
    if (Screen == EStation::Home) return;
    OpenStation((Screen == EStation::Pause || Screen == EStation::Debug) ? Previous : EStation::Desk);
}

void AOfficeController::SelectPerson(FName Person)
{
    if (!Session->Read().People.Contains(Person)) return;
    SelectedPerson = Person;
    OnDisplay.Broadcast();
}

void AOfficeController::Submit(FDeskRequest Request)
{
    if (bConfirm || !bStarted) return;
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
    if (!bConfirm) return;
    bConfirm = false;
    Commit(Pending);
}

void AOfficeController::Commit(FDeskRequest Q)
{
    const int32 Before = Session->Read().Hour;
    const int32 PriorCount = Session->Read().Journal.Num();
    if (!Session->Execute(Q)) { Feedback = TEXT("状态已改变，请重新选择。"); Changed(); return; }
    const auto& S = Session->Read();
    const int32 Added = S.Journal.Num() - PriorCount;
    Feedback = Added > 0 ? S.Journal[0] : TEXT("白板关系已更新。");
    NewRecords += Added;
    if (S.Hour != Before)
    {
        CameraView.OnClockChanged(*this);
        Screen = S.ActiveEvent.IsNone() ? EStation::Desk : EStation::Printer;
    }
    if (S.bEnded) Screen = EStation::Summary;
    Changed();
}

void AOfficeController::Debug(FName Field, int32 Amount, FName Key)
{
#if !UE_BUILD_SHIPPING
    if (Screen != EStation::Debug) return;
    Session->DebugEdit(Field, Amount, Key);
    if (Field == "Event") Screen = EStation::Printer;
    Changed();
#endif
}

void AOfficeController::RestartTest()
{
#if !UE_BUILD_SHIPPING
    if (Session->Start(Session->Read().Memory, Session->Seed(),true)) Enter();
#endif
}

EStation AOfficeController::Trace() const
{
    FHitResult Hit;
    if (GetHitResultUnderCursor(ECC_Visibility,false,Hit))
    {
        if (const auto* Item = Cast<AOfficeFixture>(Hit.GetActor())) return Item->Station;
    }
    return EStation::Desk;
}

bool AOfficeController::InputKey(const FInputKeyEventArgs& Args)
{
    if (Session && Args.Event == IE_Pressed)
    {
        const FKey K = Args.Key;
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
            const EStation Hit = Trace();
            if (Hit != EStation::Desk) OpenStation(Hit);
            return true;
        }
        const FKey Keys[] = {EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six,EKeys::Seven};
        if (Screen != EStation::Pause && Screen != EStation::Debug)
            for (int32 I=0; I<7; ++I) if (K==Keys[I]) { OpenStation(EStation(I+1)); return true; }
    }
    return Super::InputKey(Args);
}

void AOfficeController::PlayerTick(float Dt)
{
    Super::PlayerTick(Dt);
    if (!Session) return;
    float TurnAxis = 0.f;
    const AOfficeFixture* Focus = nullptr;
    if (Screen == EStation::Desk)
    {
        const auto NewHover = Trace();
        if (Hover != NewHover)
        {
            Hover = NewHover;
            CurrentMouseCursor = Hover == EStation::Desk ? EMouseCursor::Default : EMouseCursor::Hand;
        }
        float X,Y;
        int32 W,H;
        GetViewportSize(W,H);
        if (GetMousePosition(X,Y) && W && H && Y > .14f*H && Y < .80f*H && (X < .04f*W || X > .96f*W))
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
