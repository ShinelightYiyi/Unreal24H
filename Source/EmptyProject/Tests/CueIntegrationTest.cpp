#include "Controller/OfficeController.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Controller/PresentationDirector.h"
#include "Camera/CameraActor.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOfficeCueIntegration, "Survivor.Play.CueIntegration",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FOfficeCueIntegration::RunTest(const FString&)
{
    if (!FParse::Param(FCommandLine::Get(), TEXT("game")) ||
        !FParse::Param(FCommandLine::Get(), TEXT("OfficeClicks")))
    {
        AddError(TEXT("Use the isolated -game -OfficeClicks test process"));
        return false;
    }
    AOfficeController* P = nullptr;
    for (const auto& Context : GEngine->GetWorldContexts())
    {
        if (Context.WorldType != EWorldType::Game || !Context.World()) continue;
        P = Cast<AOfficeController>(Context.World()->GetFirstPlayerController());
        if (P) break;
    }
    if (!TestTrue(TEXT("idle prototype menu"), P && P->Session && P->Director &&
        P->Screen == EDeskStation::Home && !P->Session->HasRun())) return false;
    UWorld* World = P->GetWorld();
    auto* Mode = World->GetAuthGameMode<AOfficeMode>();
    if (!TestNotNull(TEXT("office game mode"), Mode)) return false;
    const auto OriginalStations = Mode->EventStations;

    FActorSpawnParameters Spawn;
    Spawn.ObjectFlags |= RF_Transient;
    auto* Door = World->SpawnActor<ACameraActor>(Spawn);
    if (!TestNotNull(TEXT("temporary door camera"), Door)) return false;
    Door->Tags.Add("OfficeZone.Door");
    ON_SCOPE_EXIT
    {
        P->Director->Initialize(P,Mode->PresentationCues);
        Mode->EventStations = OriginalStations;
        if (P->Session->IsSandbox()) P->ReturnHome();
        Door->Destroy();
    };

    auto* Table = NewObject<UDataTable>();
    Table->RowStruct = FPresentationCueRow::StaticStruct();
    auto AddCue = [Table](FName Id, EPresentationHook Hook, FName Match)
    {
        FPresentationCueRow Row;
        Row.Hook = Hook;
        Row.MatchId = Match;
        Row.Clip = UPresentationClip::StaticClass();
        Row.bOncePerRun = true;
        Row.bSkippable = true;
        Row.DelaySeconds = 60.f; // Keep the input gate observable without waiting for a frame.
        Table->AddRow(Id,Row);
    };
    AddCue("FirstDoor", EPresentationHook::ZoneEntered, "Door");
    const auto Lead=FCaseFiles::LeadId("Plant",0);
    AddCue("BagLead", EPresentationHook::ClueReceived, Lead);
    AddCue("PrinterStop", EPresentationHook::BeforeOptions, "EVT_PRINT_03");
    P->Director->Initialize(P,Table);
    P->RestartTest();
    if (!TestTrue(TEXT("isolated sandbox"), P->Session->IsSandbox() && P->Session->HasRun())) return false;
    const auto& S = P->Session->Read();
    auto* Desk = P->GetViewTarget();
    const auto Bag = P->Session->MakeRequest("OpenBag",NAME_None,NAME_None);
    TestTrue(TEXT("entering door starts its cue"), P->FocusZone("Door") && P->GetViewTarget() == Door &&
        P->IsPresenting() && P->Session->HasConsumedCue("FirstDoor"));
    P->OpenStation(EDeskStation::Terminal);
    P->Submit(Bag);
    P->Back();
    TestTrue(TEXT("cue blocks navigation and gameplay"), !P->FocusZone("Desk") && P->ActiveZone == "Door" &&
        P->Screen == EDeskStation::Desk && !P->bConfirm && !S.bBagOpen && S.CommitNo == 0);
    P->SkipPresentation();
    TestTrue(TEXT("skip stays at door"), !P->IsPresenting() && P->GetViewTarget() == Door);
    P->Back();
    TestTrue(TEXT("back restores desk camera"), P->ActiveZone == "Desk" && P->GetViewTarget() == Desk);
    TestTrue(TEXT("returning to door does not replay"), P->FocusZone("Door") && !P->IsPresenting());
    P->Back();
    TestTrue(TEXT("zone changes preserve original request"), S.Hour == 0 && S.CommitNo == 0 && S.Revision == Bag.Revision);

    P->Submit(Bag);
    TestTrue(TEXT("instant receipt starts its own cue after commit"), P->IsPresenting() &&
        P->Session->HasConsumedCue("BagLead") && S.Hour == 0 && S.CommitNo == 1 && S.Evidence.Contains(Lead));
    P->SkipPresentation();
    P->Submit(Bag);
    TestTrue(TEXT("duplicate bag cannot replay or repay"), !P->IsPresenting() && S.CommitNo == 1 && S.Hour == 0);

    Mode->EventStations.Add("EVT_PRINT_03",EDeskStation::Phone);
    for (int32 Hour = 1; Hour <= 3; ++Hour)
    {
        P->Submit(P->Session->MakeRequest("Wait",NAME_None,NAME_None));
        P->Confirm();
        TestEqual(TEXT("one hour per wait"), S.Hour, Hour);
        TestTrue(TEXT("The clock precedes any event clip"),
            P->IsHourTransitionActive() && !P->IsPresenting() && !P->Session->HasConsumedCue("PrinterStop"));
        P->AdvanceHourTransition(2.f);
        TestFalse(TEXT("Finishing the clock releases its input gate"),P->IsHourTransitionActive());
    }
    TestTrue(TEXT("cue precedes choices after the third commit of time"),
        P->IsPresenting() && P->Session->HasConsumedCue("PrinterStop") && S.ActiveEvent == "EVT_PRINT_03");
    const auto Leave = P->Session->MakeRequest("Leave","Leave",NAME_None);
    P->Submit(Leave);
    P->SkipPresentation();
    TestTrue(TEXT("skip restores the same actionable event without another commit"),
        !P->IsPresenting() && S.Hour == 3 && S.CommitNo == 4 && S.ActiveEvent == "EVT_PRINT_03" &&
        P->Session->PreviewAction(Leave).Allowed() && P->Screen == EDeskStation::Phone);
    Mode->EventStations.Reset();
    TestTrue(TEXT("unmapped events have a safe fallback"),P->EventStation() == EDeskStation::Notebook);

    // Replay just the presentation facts, leaving the same unresolved event on the model.
    FShiftResult Delivery;
    Delivery.Add(EShiftFact::HourAdvanced,S.Hour);
    Delivery.Add(EShiftFact::DeliveryArrived,S.Hour).DeliveryKind = EDeliveryKind::Consultation;
    P->Present(Delivery);
    P->AdvanceHourTransition(2.f);
    TestFalse(TEXT("An ordinary reply and an old pending choice stay silent"),P->GetHourTransition().bSoundTriggered);
    Delivery.Facts.Last().DeliveryKind = EDeliveryKind::FollowUp;
    P->Present(Delivery);
    P->AdvanceHourTransition(2.f);
    TestTrue(TEXT("An event callback is audible without a new choice"),P->GetHourTransition().bSoundTriggered);
    TestTrue(TEXT("Presentation facts do not change time or resolve a choice"),
        S.Hour==3 && S.CommitNo==4 && S.ActiveEvent=="EVT_PRINT_03");
    return true;
}
#endif
