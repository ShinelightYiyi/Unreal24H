#include "Tests/OfficePlayHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "View/RoomProfile.h"

namespace
{
AOfficeController* IsolatedRoomPlayer()
{
    if (!FParse::Param(FCommandLine::Get(),TEXT("game")) || !FParse::Param(FCommandLine::Get(),TEXT("OfficeClicks")))
        return nullptr;
    for (const auto& Context : GEngine->GetWorldContexts())
    {
        if (Context.WorldType!=EWorldType::Game || !Context.World()) continue;
        auto* P=Cast<AOfficeController>(Context.World()->GetFirstPlayerController());
        if (P && P->IsRoom() && P->Session && P->RoomProfile) return P;
    }
    return nullptr;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoomPrinterInspectionTest,"Survivor.Room.PrinterInspection",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FRoomPrinterInspectionTest::RunTest(const FString&)
{
    using Station=EDeskStation;
    auto* P=IsolatedRoomPlayer();
    if (!TestTrue(TEXT("Use -game -OfficeClicks on the default room"),P && !P->RoomProfile->bPreview &&
        P->Screen==Station::Home && !P->Session->HasRun())) return false;
    const FName CueId="PrinterInspection";
    const auto* Rule=P->RoomProfile->Cues.Find(CueId);
    if (!TestTrue(TEXT("Default printer shot"),Rule && Rule->bEnabled && Rule->bBuiltIn &&
        Rule->bOncePerRun && Rule->MatchId=="Printer" && Rule->RequiredEvent=="EVT_PRINT_03")) return false;
    if (!TestTrue(TEXT("Start sandbox"),P->Session->Start(EShiftMemory::Worker,47,true))) return false;
    P->Enter();
    auto* Desk=P->GetViewTarget();
    TestTrue(TEXT("The opening view is the desk, ready for the printer shot"),
        P->ActiveZone=="Desk" && Desk && Desk->ActorHasTag("OfficeSeat") && !P->Turning());
    P->OpenStation(Station::Printer);
    TestTrue(TEXT("Opening an idle printer does not consume the shot"),
        !P->IsPresenting() && !P->Session->HasConsumedCue(CueId));
    P->Back();
    P->Submit(P->Session->MakeRequest("OpenBag",NAME_None,NAME_None));
    for (int32 I=0; I<3; ++I)
    {
        P->Submit(P->Session->MakeRequest("Wait",NAME_None,NAME_None));
        P->Confirm();
        P->AdvanceHourTransition(2.f);
    }
    const auto& S=P->Session->Read();
    const auto Leave=P->Session->MakeRequest("Leave","Leave",NAME_None);
    TestTrue(TEXT("Third hour has an actionable printer choice before the shot"),S.ActiveEvent=="EVT_PRINT_03" &&
        S.Hour==3 && S.CommitNo==4 && P->EventStation()==Station::Printer && !P->IsPresenting() &&
        !P->Session->HasConsumedCue(CueId) && P->Session->PreviewAction(Leave).Allowed());
    P->OpenStation(P->EventStation());
    auto* Shot=Cast<ACameraActor>(P->GetViewTarget());
    TestTrue(TEXT("Default printer inspection plays in the real room"),P->IsPresenting() &&
        P->Session->HasConsumedCue(CueId) && Shot && Shot!=Desk &&
        FMath::IsNearlyEqual(Shot->GetCameraComponent()->FieldOfView,Rule->FieldOfView));
    TestEqual(TEXT("No navigation arrow during a shot"),OfficePlay::VisibleTurnArrows(P->Interface.Get()),0);
    if (Shot && Rule->bAimAtStation)
    {
        bool bCentered=false;
        for(TActorIterator<ARoomHotspot> It(P->GetWorld()); It; ++It)
            if (It->Station==Station::Printer && It->FromZone=="Desk")
                bCentered |= FVector::DotProduct(Shot->GetActorForwardVector(),
                    (It->GetActorLocation()-Shot->GetActorLocation()).GetSafeNormal())>.999;
        TestTrue(TEXT("The printer hotspot is in the center of the shot"),bCentered);
    }
    P->Submit(Leave);
    P->Back();
    FInputKeyEventArgs Skip;
    Skip.Key=EKeys::SpaceBar;
    Skip.Event=IE_Pressed;
    P->InputKey(Skip);
    TestTrue(TEXT("Skip restores the camera and unmodified pending choice"),!P->IsPresenting() &&
        P->GetViewTarget()==Desk && P->Screen==Station::Printer && !P->bConfirm &&
        S.Hour==3 && S.CommitNo==4 && S.ActiveEvent=="EVT_PRINT_03" && P->Session->PreviewAction(Leave).Allowed());
    P->Back();
    P->OpenStation(Station::Printer);
    TestFalse(TEXT("No replay for the same run"),P->IsPresenting());
    P->Back();

    // Fresh IDs make these checks independent of the once-per-run mark above.
    TMap<FName,FPresentationCueRow> Variants;
    Variants.Add("Unarmed",*Rule).bEnabled=false;
    P->Director->Initialize(P,nullptr,&Variants);
    P->OpenStation(Station::Printer);
    TestTrue(TEXT("Disabled shot neither plays nor consumes"),!P->IsPresenting() &&
        !P->Session->HasConsumedCue("Unarmed") && S.Hour==3 && S.CommitNo==4 && P->Session->PreviewAction(Leave).Allowed());
    P->Back();
    auto& Timed=Variants.Add("Timeout",*Rule);
    Timed.bSkippable=false;
    Timed.HoldSeconds=30.f;
    Timed.TimeoutSeconds=.18f;
    P->Director->Initialize(P,nullptr,&Variants);
    P->OpenStation(Station::Printer);
    P->SkipPresentation();
    TestTrue(TEXT("Timeout test actually locks the pending choice"),P->IsPresenting() && P->Session->HasConsumedCue("Timeout"));
    const TWeakObjectPtr<AOfficeController> Owner=P;
    const TWeakObjectPtr<AActor> Original=Desk;
    const double Deadline=FPlatformTime::Seconds()+5.;
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this,Owner,Original,Leave,Deadline]{
        auto* Player=Owner.Get();
        if (!Player) { AddError(TEXT("Lost room controller")); return true; }
        if (Player->IsPresenting() && FPlatformTime::Seconds()<Deadline) return false;
        const auto& After=Player->Session->Read();
        TestTrue(TEXT("Timeout releases the same actionable choice without advancing time"),
            !Player->IsPresenting() && Player->GetViewTarget()==Original.Get() && Player->Screen==Station::Printer &&
            After.ActiveEvent=="EVT_PRINT_03" && After.Hour==3 && After.CommitNo==4 &&
            Player->Session->PreviewAction(Leave).Allowed());
        const auto* Mode=Player->GetWorld()->GetAuthGameMode<AOfficeMode>();
        Player->Director->Initialize(Player,Mode ? Mode->PresentationCues.Get() : nullptr,&Player->RoomProfile->Cues);
        Player->ReturnHome();
        return true;
    }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoomRehearsalProfileTest,"Survivor.Rehearsal.Profile",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FRoomRehearsalProfileTest::RunTest(const FString&)
{
    auto* P=IsolatedRoomPlayer();
    if (!TestTrue(TEXT("Use an isolated room preview with -RoomCamera=Desk -RoomCue=PrinterInspection"),
        P && P->RoomProfile->bPreview && P->RoomProfile->PreviewCamera=="Desk" &&
        P->RoomProfile->PreviewCue=="PrinterInspection" && P->Session->IsSandbox() && P->Session->HasRun())) return false;
    const auto* Mode=P->GetWorld()->GetAuthGameMode<AOfficeMode>();
    const auto* Saved=Mode && Mode->RoomProfile ? Mode->RoomProfile->FindView("Desk") : nullptr;
    const auto* Draft=P->RoomProfile->FindView("Desk");
    TestTrue(TEXT("Preview FOV override is on a transient copy only"),Saved && Draft && Draft!=Saved &&
        P->RoomProfile->HasAnyFlags(RF_Transient) && Draft->FieldOfView==68.f);
    if (P->IsPresenting()) P->SkipPresentation();
    const auto* Camera=Cast<ACameraActor>(P->GetViewTarget());
    TestTrue(TEXT("The shot restores the draft desk camera"),!P->IsPresenting() && P->ActiveZone=="Desk" &&
        Camera && Camera->ActorHasTag("OfficeSeat") && Camera->GetCameraComponent()->FieldOfView==68.f);
    FInputKeyEventArgs Key;
    Key.Key=EKeys::R;
    Key.Event=IE_Pressed;
    P->InputKey(Key);
    TestTrue(TEXT("Replay without relaunching"),P->IsPresenting());
    P->SkipPresentation();
    TestTrue(TEXT("Replayed clip releases the camera"),!P->IsPresenting() && P->GetViewTarget()==Camera);
    const auto& S=P->Session->Read();
    TestTrue(TEXT("Rehearsal starts without the quiz, player save or consumed marker"),P->Screen==EDeskStation::Desk &&
        !P->bInStudio && S.Hour==0 && S.CommitNo==0 && S.Memory==EShiftMemory::Worker && S.ActiveEvent.IsNone() &&
        !P->Session->HasConsumedCue("PrinterInspection") && !P->Session->CanResume() && !P->Session->HasUnsavedChanges());
    P->Submit(P->Session->MakeRequest("OpenBag",NAME_None,NAME_None));
    TestTrue(TEXT("The preview remains playable and isolated"),P->Session->IsSandbox() && S.bBagOpen && S.Hour==0 &&
        S.CaseEvidence.Contains(FCaseFiles::LeadId("Plant",0)) &&
        S.CommitNo==1 && !P->Session->HasUnsavedChanges() && !P->Session->HasConsumedCue("PrinterInspection"));
    P->ReturnHome();
    TestTrue(TEXT("The rehearsal menu offers no readback or resume"),P->Screen==EDeskStation::Home &&
        P->Session->IsSandbox() && !P->Session->HasRun() && !P->Session->CanResume() && !P->Session->Resume());
    return true;
}
#endif
