#include "Controller/OfficeController.h"
#include "View/OfficeView.h"
#include "View/RoomProfile.h"
#include "Controller/PresentationDirector.h"
#include "EngineUtils.h"
#include "InputKeyEventArgs.h"
#include "Misc/PackageName.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

using EStation = EDeskStation;

AOfficeMode::AOfficeMode()
{
    PlayerControllerClass = AOfficeController::StaticClass();
    DefaultPawnClass = nullptr;
    HUDClass = ARoomHUD::StaticClass();
    InterfaceClass = UOfficeView::StaticClass();
    EventStations.Add("EVT_PRINT_03", EStation::Printer);
    if (FPackageName::DoesPackageExist(TEXT("/Game/Survivor/Data/DA_RoomProfile")))
    {
        static ConstructorHelpers::FObjectFinderOptional<URoomProfile> Profile(URoomProfile::Path());
        RoomProfile = Profile.Get();
    }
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
    Director->WasConsumed.BindUObject(Session.Get(), &UShiftSession::HasConsumedCue);
    Director->MarkConsumed.BindUObject(Session.Get(), &UShiftSession::ConsumeCue);
    Director->OnIdle.BindUObject(this, &AOfficeController::OnPresentationIdle);
    for (TActorIterator<AOfficeFixture> It(GetWorld()); It; ++It) Props.Add(*It);
    CameraView.Begin(*this,Mode->CameraStyle);
    if (IsRoom())
    {
        RoomProfile = URoomProfile::ForWorld(GetWorld(),Mode->RoomProfile);
        ApplyBindings();
        CameraView.ConfigureRoom(*this,RoomProfile);
        Room.Bind(*GetWorld(),RoomProfile);
    }
    Director->Initialize(this,Mode->PresentationCues,RoomProfile ? &RoomProfile->Cues : nullptr);
    SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
    if (Mode->InterfaceClass)
    {
        Interface = CreateWidget<UUserWidget>(this, Mode->InterfaceClass);
        if (Interface) Interface->AddToViewport();
    }
    if (RoomProfile && RoomProfile->bPreview && Session->Settings() &&
        Session->Start(EShiftMemory::Worker,Session->Settings()->EventRules.FixedSeed,true))
    {
        Enter();
        const FName View = RoomProfile->PreviewCamera;
        const FName Cue = RoomProfile->PreviewCue;
        // Rehearse the selected incoming transition, including the default desk. A cue starts on its own view.
        if (const auto* PreviewTransition = RoomProfile->FindView(View); PreviewTransition && Cue.IsNone() && View==ActiveZone)
            CameraView.FocusZone(*this,PreviewTransition->ReturnView);
        if (!View.IsNone() && CameraView.FocusZone(*this,View,Cue.IsNone()))
        {
            ActiveZone = View;
            TurnRemaining = CameraView.TravelDuration();
        }
        if (!Cue.IsNone())
        {
            Feedback = TEXT("排练  /  R 重播当前演绎，空格跳过");
            Director->Preview(Cue);
        }
        Changed();
        UE_LOG(LogTemp,Display,TEXT("ROOM_REHEARSAL_READY View=%s Cue=%s"),*View.ToString(),*Cue.ToString());
    }
    else if (Session->HasRun()) Enter();
    else Changed();
}

void AOfficeController::ApplyBindings()
{
    if (!RoomProfile) return;
    for (AOfficeFixture* Prop : Props)
    {
        auto* Hotspot = Cast<ARoomHotspot>(Prop);
        if (!IsValid(Hotspot)) continue;
        if (const auto* Binding = RoomProfile->FindHotspot(Hotspot->GetFName()))
        {
            Hotspot->FromZone = Binding->FromZone;
            Hotspot->TargetZone = Binding->TargetZone;
            Hotspot->Station = Binding->Station;
            Hotspot->Prompt = Binding->Prompt;
        }
    }
}

void AOfficeController::EndPlay(const EEndPlayReason::Type Reason)
{
    CameraView.EndTurn(*this);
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
    if (Interface) Interface->SetVisibility(IsPresenting() || Turning() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
    if (IsPresenting()) return;
    TGuardValue<bool> Guard(bDispatching,true);
    if (Session)
    {
        RefreshSelection();
        const auto Target = EventStation();
        for (AOfficeFixture* Prop : Props)
        {
            if (!IsValid(Prop)) continue;
            if (auto* Hotspot = Cast<ARoomHotspot>(Prop))
            {
                const auto* Binding = RoomProfile ? RoomProfile->FindHotspot(Hotspot->GetFName()) : nullptr;
                Hotspot->SetActorEnableCollision(Hotspot->FromZone == ActiveZone && (!Binding || Binding->bEnabled));
            }
            Prop->Display(Session->Read(), Target == Prop->Station);
        }
        if (IsRoom() && Session->Settings())
            Room.Display(Session->Read(), Session->Settings()->Power, Target == EStation::Printer);
    }
    OnDisplay.Broadcast();
}

EStation AOfficeController::EventStation() const
{
    if (!Session || Session->Read().ActiveEvent.IsNone()) return EStation::Desk;
    if (RoomProfile)
    {
        const EStation Destination = RoomProfile->EventStations.FindRef(Session->Read().ActiveEvent);
        if (Destination==EStation::Terminal && Session->Read().Power.bBlackout) return EStation::Notebook;
        return URoomProfile::CanReceiveEvent(Destination) ? Destination : EStation::Notebook;
    }
    if (const auto* Mode = GetWorld()->GetAuthGameMode<AOfficeMode>())
    {
        const auto Value = Mode->EventStations.FindRef(Session->Read().ActiveEvent);
        if ((Value >= EStation::Clock && Value <= EStation::Notebook && Value != EStation::Board) ||
            (IsRoom() && (Value == EStation::Door || Value == EStation::Rest))) return Value;
    }
    return EStation::Notebook;
}

void AOfficeController::Enter(const FShiftResult* Opening, bool bAnswered)
{
    Director->Reset();
    ResetCamera();
    bStarted = true;
    NewRecords = 0;
    bConfirm = false;
    const auto& S = Session->Read();
    bInStudio = false;
    bFullDay = S.bFullDay;
    SelectedLine = 0;
    SelectedCase = NAME_None;
    SelectedPerson = SelectedLead = NAME_None;
    Screen = S.bEnded ? EStation::Summary : IsRoom() ? EStation::Desk : EventStation();
    Feedback = S.bBagOpen ? TEXT("本班次已恢复，查看笔记确认待办。") :
        IsRoom() ? TEXT("去门口拆开密封纸袋。") : TEXT("点 6 补给架，拆开密封纸袋。");
    if (Opening)
    {
        // The opening story stays in the notebook. Only surface an actual quiz result.
        if (!Opening->Feedback.IsEmpty() && (bAnswered || !IsRoom()))
            Feedback = IsRoom() ? Opening->Feedback : Opening->Feedback + TEXT("  ") + Feedback;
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
    const auto* Settings=Session->Settings();
    const int32 Seed=Settings->EventRules.bRandomSeed && !bSandbox ?
        int32(FGuid::NewGuid().A & MAX_int32) : Settings->EventRules.FixedSeed;
    if (Session->Start(StartingMemory,Seed,bSandbox,&Opening,{bFullDay,Answer})) Enter(&Opening,Answer!=INDEX_NONE);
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
    ResetCamera();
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

void AOfficeController::ResetCamera()
{
    Pressed.Reset();
    bZoneCue = bStationCue = false;
    CameraView.HourTransition = {};
    DeferredFacts.Reset();
    ActiveZone = "Desk";
    CameraView.FocusZone(*this,ActiveZone);
    TurnRemaining = 0.f;
    HoverZone = NAME_None;
    Hovered.Reset();
    Hover = EStation::Desk;
}

FString AOfficeController::SceneHint() const
{
    if (const auto* Target = Cast<ARoomHotspot>(Hovered.Get()))
    {
        const auto* Binding = RoomProfile ? RoomProfile->FindHotspot(Target->GetFName()) : nullptr;
        return Binding && Binding->InputKey=="MiddleMouseButton" ? TEXT("中键  /  ") + Target->Prompt : Target->Prompt;
    }
    if (ActiveZone == "Door") return TEXT("点击房门检查门口，点击配电箱调节电压");
    return TEXT("点击物件调查、进食或休息");
}

bool AOfficeController::IsRoomTurnVisible() const
{
    return IsRoom() && bStarted && !bInStudio && Screen==EStation::Desk &&
        !bConfirm && !Turning() && !IsHourTransitionActive() && !IsPresenting();
}

void AOfficeController::TurnRoom(int32 Direction)
{
    // Existing Blueprint callers can turn either way. Both lead to the other fixed view.
    if (!IsRoomTurnVisible() || (Direction!=1 && Direction!=-1)) return;
    const auto* View = RoomProfile ? RoomProfile->FindView(ActiveZone) : nullptr;
    NavigateTo(View ? View->ReturnView : FName(ActiveZone=="Desk" ? TEXT("Door") : TEXT("Desk")),Direction);
}

bool AOfficeController::MoveTo(FName Zone,int32 Direction)
{
    if (!CameraView.FocusZone(*this,Zone,true,Direction)) return false;
    ActiveZone = Zone;
    Pressed.Reset();
    Hovered.Reset();
    HoverZone = NAME_None;
    Screen = Hover = EStation::Desk;
    CurrentMouseCursor = EMouseCursor::Default;
    TurnRemaining = CameraView.TravelDuration();
    bZoneCue = true;
    return true;
}

void AOfficeController::DispatchNavigation()
{
    if (Turning()) return;
    // The view has already restored the destination camera before any shot starts.
    TGuardValue<bool> Guard(bDispatching,true);
    const FName Event = Session->Read().ActiveEvent;
    if (bZoneCue) Director->Enqueue(EPresentationHook::ZoneEntered,ActiveZone,Event);
    if (bStationCue) Director->Enqueue(EPresentationHook::StationOpened,URoomProfile::StationName(Screen),Event);
    bZoneCue = bStationCue = false;
}

bool AOfficeController::FocusZone(FName Zone)
{
    return NavigateTo(Zone,0);
}

bool AOfficeController::NavigateTo(FName Zone,int32 Direction)
{
    if (!CanInteract() || !bStarted || bConfirm || Session->Read().bEnded || Zone == ActiveZone ||
        Screen == EStation::Pause || Screen == EStation::Debug || !MoveTo(Zone,Direction)) return false;
    DispatchNavigation();
    Changed();
    return true;
}

FName AOfficeController::StationZone(EStation Station) const
{
    if (RoomProfile)
    {
        FName First;
        for (AOfficeFixture* Item : Props)
        {
            const auto* Spot = Cast<ARoomHotspot>(Item);
            if (!IsValid(Spot) || !Spot->TargetZone.IsNone() || Spot->Station!=Station) continue;
            const auto* Binding = RoomProfile->FindHotspot(Spot->GetFName());
            if (Binding && !Binding->bEnabled) continue;
            if (Spot->FromZone==ActiveZone) return ActiveZone;
            if (First.IsNone()) First=Spot->FromZone;
        }
        return First;
    }
    switch (Station)
    {
        case EStation::Door:
        case EStation::Power: return "Door";
        case EStation::Supplies:
        case EStation::Rest:
        case EStation::Clock:
        case EStation::Terminal:
        case EStation::Board:
        case EStation::Notebook:
        case EStation::Phone:
        case EStation::Printer: return "Desk";
        default: return NAME_None;
    }
}

void AOfficeController::OpenStation(EStation NewScreen)
{
    if (!CanInteract() || !bStarted || bConfirm || Screen == NewScreen ||
        NewScreen > EStation::Rest || Session->Read().bEnded || NewScreen == EStation::Home || NewScreen == EStation::Summary) return;
#if UE_BUILD_SHIPPING
    if (NewScreen == EStation::Debug) return;
#endif
    if (NewScreen == EStation::Pause || NewScreen == EStation::Debug)
    {
        if (Screen != EStation::Pause && Screen != EStation::Debug) Previous = Screen;
    }
    const bool bRestoring = (Screen == EStation::Pause || Screen == EStation::Debug) && Previous == NewScreen;
    const FName Zone = StationZone(NewScreen);
    if (RoomProfile && Zone.IsNone() && RoomProfile->FindPanel(NewScreen)) return;
    if (IsRoom() && !Zone.IsNone() && Zone != ActiveZone && !MoveTo(Zone)) return;
    Pressed.Reset();
    Screen = NewScreen;
    if (!bRestoring && Screen == EStation::Board) Feedback.Reset();
    if (Screen == EStation::Notebook) NewRecords = 0;
    if (Screen != EStation::Desk) { Hovered.Reset(); HoverZone = NAME_None; Hover = EStation::Desk; CurrentMouseCursor = EMouseCursor::Default; }
    if (!bRestoring && Screen == EStation::Power)
        Feedback = TEXT("选择线路，升降电压，让三根指针回到绿区。");
    bStationCue = !bRestoring && !Zone.IsNone();
    DispatchNavigation();
    Changed();
}

void AOfficeController::Back()
{
    Pressed.Reset();
    if (!CanInteract()) return;
    if (Screen == EStation::Desk && !bConfirm)
    {
        if (ActiveZone != "Desk") FocusZone("Desk");
        return;
    }
    if (bConfirm) { bConfirm = false; OnDisplay.Broadcast(); return; }
    if (Screen == EStation::Summary) { ReturnHome(); return; }
    if (Screen == EStation::Home)
    {
        if (bInStudio) { bInStudio = false; Changed(); }
        return;
    }
    OpenStation((Screen == EStation::Pause || Screen == EStation::Debug) ? Previous : EStation::Desk);
}

TArray<FName> AOfficeController::CasePeople() const
{
    if (!Session || SelectedCase.IsNone()) return {};
    const auto& S = Session->Read();
    return S.People.FilterByPredicate([&](FName Id){ return S.CaseById.FindRef(Id)==SelectedCase; });
}

TArray<FName> AOfficeController::UnverifiedLeads() const
{
    if (!Session || SelectedCase.IsNone()) return {};
    const auto& S = Session->Read();
    return S.Evidence.FilterByPredicate([&](FName Id){
        const auto* Card=S.CaseEvidence.Find(Id);
        return Card && Card->bNeedsVerification && S.CaseById.FindRef(Id)==SelectedCase;
    });
}

void AOfficeController::RefreshSelection()
{
    const auto& S = Session->Read();
    if (!S.CaseScenes.Contains(SelectedCase)) SelectedCase = S.CaseScenes.IsEmpty() ? NAME_None : S.CaseScenes[0];
    const auto Leads=UnverifiedLeads();
    if (!Leads.Contains(SelectedLead)) SelectedLead = Leads.IsEmpty() ? NAME_None : Leads[0];
    if (S.People.Contains(SelectedPerson) && S.CaseById.FindRef(SelectedPerson)==SelectedCase) return;
    // Newly disclosed people can arrive while an empty case is selected.
    const auto People = CasePeople();
    SelectedPerson = People.IsEmpty() ? NAME_None : People[0];
}

void AOfficeController::SelectCase(FName SceneId)
{
    if (!CanInteract() || !bStarted || bConfirm || SelectedCase==SceneId ||
        !Session->Read().CaseScenes.Contains(SceneId)) return;
    SelectedCase = SceneId;
    if (Screen == EStation::Board) Feedback.Reset();
    RefreshSelection();
    OnDisplay.Broadcast();
}

void AOfficeController::SelectPerson(FName Person)
{
    if (!CanInteract() || !bStarted || bConfirm || !Session->Read().People.Contains(Person)) return;
    SelectedCase = Session->Read().CaseById.FindRef(Person);
    SelectedPerson = Person;
    RefreshSelection();
    OnDisplay.Broadcast();
}

void AOfficeController::SelectLead(FName Clue)
{
    if (!CanInteract() || !bStarted || bConfirm || Screen!=EStation::Terminal ||
        !UnverifiedLeads().Contains(Clue)) return;
    SelectedLead = Clue;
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
    if (Q.Action == "Pin" && Session->Read().Pinned(Q.Subject,Q.Evidence))
    {
        SelectedPerson = Q.Subject;
        SelectedCase = Session->Read().CaseById.FindRef(Q.Subject);
    }
    Feedback = Result.Feedback;
    NewRecords += Result.NewRecords;
    Present(Result);
    // Keep the previous scene and its UI intact until the curtain is fully opaque.
    if (!IsHourTransitionActive() || GetHourTransition().ReachedBlack()) Changed();
}

void AOfficeController::Present(const FShiftResult& Result)
{
    const auto& S = Session->Read();
    if (S.bEnded) Screen = EStation::Summary;
    const FShiftFact* Advance = Result.Facts.FindByPredicate([](const FShiftFact& Fact)
    {
        return Fact.Type == EShiftFact::HourAdvanced;
    });
    if (!Advance)
    {
        DispatchFacts(Result.Facts);
        return;
    }

    if (!S.bEnded) Screen = IsRoom() ? EStation::Desk : EventStation();
    // Announcements need no choice. Scheduled event callbacks arrive as deliveries.
    const bool bEvent = Result.Facts.ContainsByPredicate([Hour=Advance->Hour](const FShiftFact& Fact)
    {
        return Fact.Hour == Hour && (Fact.Type == EShiftFact::EventTriggered ||
            (Fact.Type == EShiftFact::DeliveryArrived && Fact.DeliveryKind == EDeliveryKind::FollowUp));
    });
    DeferredFacts = Result.Facts;
    Pressed.Reset();
    Hovered.Reset();
    Hover = EStation::Desk;
    HoverZone = NAME_None;
    bShowMouseCursor = false;
    CameraView.BeginHour(Advance->Hour,bEvent);
}

void AOfficeController::AdvanceHourTransition(float Dt)
{
    if (!IsHourTransitionActive()) return;
    const bool bWasBlack = GetHourTransition().ReachedBlack();
    const auto* Mode = GetWorld()->GetAuthGameMode<AOfficeMode>();
    CameraView.AdvanceHour(*this,Dt,Mode ? Mode->HourCue.Get() : nullptr);
    if (IsHourTransitionActive())
    {
        if (!bWasBlack && GetHourTransition().ReachedBlack()) Changed();
        return;
    }

    // Only dispatch the presentation hooks. The action has already settled and saved.
    TGuardValue<bool> Guard(bDispatching,true);
    bShowMouseCursor = true;
    DispatchFacts(DeferredFacts);
    DeferredFacts.Reset();
    Changed();
}

void AOfficeController::DispatchFacts(const TArray<FShiftFact>& Facts)
{
    using EHook = EPresentationHook;
    const auto& S = Session->Read();
    auto Queue = [&](EHook Hook, FName Id){ Director->Enqueue(Hook,Id,S.ActiveEvent); };
    for (const auto& Fact : Facts)
    {
        switch (Fact.Type)
        {
        case EShiftFact::ActionCommitted: Queue(EHook::ActionCommitted, Fact.Id); break;
        case EShiftFact::ClueReceived: Queue(EHook::ClueReceived, Fact.Id); break;
        case EShiftFact::DeliveryArrived: Queue(EHook::DeliveryArrived, Fact.Id); break;
        case EShiftFact::EventTriggered:
            Queue(EHook::EventTriggered, Fact.Id);
            if (S.ActiveEvent == Fact.Id) Queue(EHook::BeforeOptions, Fact.Id);
            break;
        case EShiftFact::HourAdvanced:
            Queue(EHook::HourAdvanced,FName(*FString::Printf(TEXT("%02d"),Fact.Hour)));
            break;
        case EShiftFact::ClueMatched: Queue(EHook::ClueMatched, Fact.Id); break;
        case EShiftFact::PowerLost: Queue(EHook::PowerLost, Fact.Id); break;
        case EShiftFact::PowerRestored: Queue(EHook::PowerRestored, Fact.Id); break;
        case EShiftFact::ChoiceFailed: Queue(EHook::ChoiceFailed, Fact.Id); break;
        case EShiftFact::SuppliesDelivered: Queue(EHook::SuppliesDelivered, Fact.Id); break;
        case EShiftFact::SuppliesCollected: Queue(EHook::SuppliesCollected, Fact.Id); break;
        case EShiftFact::ResourceBandEntered: Queue(EHook::ResourceBandEntered,Fact.Id); break;
        case EShiftFact::CaseRevealed: Queue(EHook::CaseRevealed,Fact.Id); break;
        case EShiftFact::PersonRevealed: Queue(EHook::PersonRevealed,Fact.Id); break;
        case EShiftFact::ShiftEnded: Queue(EHook::ShiftEnded,Fact.Id); break;
        }
    }
}

void AOfficeController::Debug(FName Field, int32 Amount, FName Key)
{
#if !UE_BUILD_SHIPPING
    if (!CanInteract() || Screen != EStation::Debug) return;
    Session->DebugEdit(Field, Amount, Key);
    if (Field == "Event") Screen = IsRoom() ? EStation::Desk : EventStation();
    Changed();
#endif
}

void AOfficeController::RestartTest()
{
#if !UE_BUILD_SHIPPING
    FShiftResult Opening;
    if (CanInteract() && Session->Start(Session->Read().Memory, Session->RestartSeed(),true,&Opening,{bFullDay})) Enter(&Opening);
#endif
}

AOfficeFixture* AOfficeController::Trace() const
{
    if (Turning()) return nullptr;
    FHitResult Hit;
    if (GetHitResultUnderCursor(ECC_Visibility,false,Hit))
    {
        return Cast<AOfficeFixture>(Hit.GetActor());
    }
    return nullptr;
}

bool AOfficeController::InputKey(const FInputKeyEventArgs& Args)
{
    if (Session && RoomProfile && (Args.Key==EKeys::LeftMouseButton || Args.Key==EKeys::MiddleMouseButton) &&
        (Args.Event==IE_Pressed || Args.Event==IE_Released))
    {
        // A release after a camera change, UI cancellation or model update is not a click.
        auto* Start = Pressed.Get();
        Pressed.Reset();
        if (bStarted && CanInteract() && Screen==EStation::Desk && !bConfirm)
        {
            auto* Hit = Cast<ARoomHotspot>(Trace());
            if (!Hit || Hit->FromZone!=ActiveZone) return true;
            const auto* Binding = RoomProfile->FindHotspot(Hit->GetFName());
            if (Binding ? (!Binding->bEnabled || Binding->InputKey!=Args.Key.GetFName()) : Args.Key!=EKeys::LeftMouseButton) return true;
            const auto& Snapshot = Session->Read();
            if (Args.Event==IE_Pressed)
            {
                Pressed = Hit;
                PressedKey = Args.Key.GetFName();
                PressedRevision = Snapshot.Revision;
                PressedRun = Snapshot.RunId;
            }
            else if (Hit==Start && PressedKey==Args.Key.GetFName() &&
                PressedRevision==Snapshot.Revision && PressedRun==Snapshot.RunId)
            {
                if (Hit->Station!=EStation::Desk) OpenStation(Hit->Station);
            }
            return true;
        }
    }
    if (Session && Args.Event == IE_Pressed)
    {
        const FKey K = Args.Key;
        if (IsPresenting())
        {
            if (K == EKeys::Escape || K == EKeys::SpaceBar) SkipPresentation();
            return true;
        }
        if (Turning() || IsHourTransitionActive()) return true;
#if WITH_EDITOR
        if (K==EKeys::R && RoomProfile && RoomProfile->bPreview && !RoomProfile->PreviewCue.IsNone() &&
            CanInteract() && bStarted && Screen==EStation::Desk && !bConfirm && !bInStudio)
        {
            Pressed.Reset();
            Director->Preview(RoomProfile->PreviewCue);
            Changed();
            return true;
        }
#endif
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
                if (K==Keys[I])
                {
                    if (RoomProfile)
                    {
                        for (const auto& Panel : RoomProfile->Panels)
                            if (Panel.Shortcut == I+1) { OpenStation(Panel.Station); break; }
                    }
                    else OpenStation(I==7 ? EStation::Power : EStation(I+1));
                    return true;
                }
    }
    return Super::InputKey(Args);
}

void AOfficeController::PlayerTick(float Dt)
{
    Super::PlayerTick(Dt);
    if (IsHourTransitionActive())
    {
        // A slow frame must not skip straight from the old screen to the sound.
        AdvanceHourTransition(FMath::Min(Dt,.05f));
        return;
    }
    if (IsRoom())
    {
        Room.Update(Dt);
        if (Turning())
        {
            TurnRemaining = FMath::Max(0.f,TurnRemaining-Dt);
            CameraView.AdvanceTurn(*this,TurnRemaining);
            if (!Turning())
            {
                DispatchNavigation();
                Changed();
            }
        }
    }
    if (!Session || IsPresenting()) return;
    if (bInStudio && QuizSecondsLeft() == 0) AnswerQuiz(INDEX_NONE);
    float TurnAxis = 0.f;
    const AOfficeFixture* Focus = nullptr;
    if (Screen == EStation::Desk)
    {
        auto* Item = Trace();
        Hovered = Item;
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
