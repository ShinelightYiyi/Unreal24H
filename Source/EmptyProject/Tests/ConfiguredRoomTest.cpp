#include "Tests/OfficePlayHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "View/RoomProfile.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FConfiguredRoomTest,"Survivor.Room.Configured",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FConfiguredRoomTest::RunTest(const FString&)
{
    using Station = EDeskStation;
    if (!FParse::Param(FCommandLine::Get(),TEXT("game")) || !FParse::Param(FCommandLine::Get(),TEXT("OfficeClicks")))
    {
        AddError(TEXT("Use an isolated -game -OfficeClicks room process"));
        return false;
    }
    for (const auto& Context : GEngine->GetWorldContexts())
    {
        UWorld* World = Context.World();
        if (Context.WorldType!=EWorldType::Game || !World) continue;
        if (World->GetMapName().EndsWith(TEXT("L_OfficePrototype"))) return true;
        auto* P = Cast<AOfficeController>(World->GetFirstPlayerController());
        if (!TestTrue(TEXT("Fresh configured room"), P && P->IsRoom() && P->RoomProfile &&
            P->Session && P->Session->Settings() && !P->Session->HasRun() && P->Screen==Station::Home)) return false;
        auto* Base = P->RoomProfile.Get();
        if (!TestTrue(TEXT("Map uses valid configuration"),Base->Check(*P->Session->Settings()).IsEmpty())) return false;
        const auto* DeskView=Base->FindView("Desk");
        const auto* DoorView=Base->FindView("Door");
        if (!TestTrue(TEXT("Desk and door are the only destinations"),Base->Transitions.Num()==2 &&
            DeskView && DoorView && DeskView->ReturnView=="Door" && DoorView->ReturnView=="Desk")) return false;
        for (const auto& View : Base->Transitions)
            TestTrue(TEXT("Default turn is visible for 0.45 seconds with no fade or pause"),
                FMath::IsNearlyEqual(View.BlendSeconds,.45f) && View.FadeSeconds==0 &&
                View.FadeOpacity==0 && View.HoldSeconds==0);
        TestEqual(TEXT("Ten physical interactions"),Base->Hotspots.Num(),10);
        for (const auto& H : Base->Hotspots)
        {
            const bool bDoor=H.Station==Station::Door || H.Station==Station::Power;
            TestTrue(H.ActorId.ToString()+TEXT(" opens a panel in the current view"),H.bEnabled &&
                H.TargetZone.IsNone() && H.FromZone==(bDoor ? "Door" : "Desk") && H.Station!=Station::Desk);
        }
        const auto* Supplies=Base->FindPanel(Station::Supplies);
        const auto* Rest=Base->FindPanel(Station::Rest);
        TestTrue(TEXT("Eating and resting have separate desk controls"),Supplies && Rest &&
            Supplies->Actions.Num()==1 && Rest->Actions.Num()==1 && Rest->Actions[0]=="Rest" &&
            P->Session->Settings()->Action(Supplies->Actions[0])->Verb==EDeskVerb::UseItem);
        auto* Draft = DuplicateObject<URoomProfile>(Base,GetTransientPackage());
        for (auto& H : Draft->Hotspots)
        {
            if (H.Station==Station::Door)
            {
                H.Station=Station::Clock;
                H.InputKey="MiddleMouseButton";
                H.Prompt=TEXT("检查临时挂钟");
            }
            else if (H.Station==Station::Clock) H.Station=Station::Door;
        }
        for (auto& Panel : Draft->Panels)
        {
            if (Panel.Shortcut==8) Panel.Shortcut=0;
            if (Panel.Station==Station::Clock) Panel.Shortcut=8;
        }
        Draft->EventStations.Add("EVT_PRINT_03",Station::Clock);
        for (auto& View : Draft->Transitions)
        {
            if (View.CameraId=="Desk")
            {
                View.Arrow.Side=ERoomArrowSide::Right;
                View.Arrow.CenterY=65;
                View.Arrow.EdgeInset=9;
                View.Arrow.HitWidth=8;
                View.Arrow.HitHeight=20;
            }
            if (View.CameraId!="Door") continue;
            View.BlendSeconds=.72f;
            View.FadeSeconds=.1f;
            View.FadeOpacity=.65f;
            View.HoldSeconds=.06f;
            View.Curve.X1=.15f;
            View.Curve.Y1=.55f;
            View.Curve.X2=.65f;
            View.Curve.Y2=.92f;
            View.FieldOfView=71.f;
        }
        TestTrue(TEXT("A valid draft may reassign panels between views"),Draft->Check(*P->Session->Settings()).IsEmpty());
        ACameraActor* Door = nullptr;
        int32 NumViews=0;
        for (TActorIterator<ACameraActor> It(World); It; ++It)
        {
            if (It->ActorHasTag("OfficeZone.Door")) Door = *It;
            if (It->ActorHasTag("OfficeSeat") || It->Tags.ContainsByPredicate([](FName Tag)
                {return Tag.ToString().StartsWith(TEXT("OfficeZone."));})) ++NumViews;
        }
        if (!TestTrue(TEXT("The map only contains two tagged gameplay cameras"),Door && NumViews==2)) return false;
        const float OriginalFOV=Door->GetCameraComponent()->FieldOfView;
        if (!P->Session->Start(EShiftMemory::Worker,47,true)) return false;
        P->RoomProfile=Draft;
        P->ApplyBindings();
        P->CameraView.ConfigureRoom(*P,Draft);
        P->Enter();
        const auto* Desk=Cast<ACameraActor>(P->GetViewTarget());
        if (!TestTrue(TEXT("A fresh run starts directly at the desk"),P->ActiveZone=="Desk" && Desk &&
            Desk->ActorHasTag("OfficeSeat") && !P->Turning())) return false;
        P->Session->DebugEdit("Event",0,"EVT_PRINT_03");
        TestTrue(TEXT("Pending event routed by draft"),P->EventStation()==Station::Clock);
        P->OpenStation(P->EventStation());
        P->Back();
        TestTrue(TEXT("New hotspot location, FOV and input lock"),P->ActiveZone=="Door" && P->Screen==Station::Clock &&
            P->Turning() && FMath::IsNearlyEqual(P->CameraView.TravelDuration(),.78f,.0001f) &&
            FMath::IsNearlyEqual(Door->GetCameraComponent()->FieldOfView,71.f));

        const auto Owner=TWeakObjectPtr<AOfficeController>(P);
        const double Deadline=FPlatformTime::Seconds()+8.;
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FFunctionLatentCommand>(
            [this,Owner,Desk,Door,Base,OriginalFOV,Deadline,Stage=0,bSampled=false]() mutable
        {
            auto* Controller=Owner.Get();
            if (!Controller) { AddError(TEXT("Lost room world")); return true; }
            if (FPlatformTime::Seconds()>=Deadline) AddError(TEXT("Room transition did not finish"));
            else if (Controller->Turning() || Controller->IsPresenting())
            {
                // Stage 3 clicks the relocated right arrow. Check the actual game camera between the two poses.
                if (Stage==3 && !bSampled && Controller->Turning())
                {
                    const auto& Target=*Controller->RoomProfile->FindView("Door");
                    const float Time=(Controller->CameraView.TravelDuration()-Controller->TurnRemaining)/Target.BlendSeconds;
                    if (Time>=.4f && Time<.75f)
                    {
                        bSampled=true;
                        const auto* Camera=Cast<ACameraActor>(Controller->GetViewTarget());
                        const float Progress=Target.Curve.Evaluate(Time);
                        const float FOV=FMath::Lerp(Desk->GetCameraComponent()->FieldOfView,Target.FieldOfView,Progress);
                        const double StartYaw=Desk->GetActorRotation().Yaw;
                        const double ExpectedYaw=StartYaw+180.*Progress;
                        UE_LOG(LogTemp,Display,TEXT("ROOM_TURN custom right t=%.3f progress=%.3f yaw=%.1f fov=%.1f"),
                            Time,Progress,Camera ? Camera->GetActorRotation().Yaw : 0.,
                            Camera ? Camera->GetCameraComponent()->FieldOfView : 0.f);
                        TestTrue(TEXT("Custom easing drives the rightward yaw and FOV during the turn"),
                            Camera && Camera!=Desk && Camera!=Door && Progress>Time+.08f &&
                            FMath::Abs(FRotator::NormalizeAxis(Camera->GetActorRotation().Yaw-ExpectedYaw))<.2 &&
                            FMath::IsNearlyEqual(Camera->GetCameraComponent()->FieldOfView,FOV,.1f));
                        if (Camera)
                        {
                            const auto& SourcePost=Desk->GetCameraComponent()->PostProcessSettings;
                            const auto& MovingPost=Camera->GetCameraComponent()->PostProcessSettings;
                            TestTrue(TEXT("Fast turns suppress default blur and respect authored camera overrides"),
                                MovingPost.bOverride_MotionBlurAmount &&
                                MovingPost.MotionBlurAmount==(SourcePost.bOverride_MotionBlurAmount ? SourcePost.MotionBlurAmount : 0.f));
                        }
                    }
                }
                return false;
            }
            else if (Stage++==0)
            {
                TestTrue(TEXT("Blend finished on the rebound station"),Controller->GetViewTarget()==Door);
                Controller->Back();
                FVector2D Point;
                if (TestTrue(TEXT("New hotspot is clickable"),OfficePlay::FindStationClick(Controller,Station::Clock,Point)))
                {
                    TestTrue(TEXT("Left click ignored"),OfficePlay::Click(Controller,Point) && Controller->Screen==Station::Desk);
                    FInputKeyEventArgs Mouse;
                    Mouse.Key=EKeys::MiddleMouseButton;
                    Mouse.Event=IE_Pressed;
                    Controller->InputKey(Mouse);
                    Controller->Session->DebugEdit("Water",-1);
                    Mouse.Event=IE_Released;
                    Controller->InputKey(Mouse);
                    TestTrue(TEXT("Outdated press cancelled"),Controller->Screen==Station::Desk);
                    Mouse.Event=IE_Pressed;
                    Controller->InputKey(Mouse);
                    Mouse.Event=IE_Released;
                    Controller->InputKey(Mouse);
                    TestTrue(TEXT("Middle click opens rebound event"),Controller->Screen==Station::Clock);
                    Controller->Back();
                }
                for (auto& H : Controller->RoomProfile->Hotspots)
                    if (H.Station==Station::Clock) H.bEnabled=false;
                Controller->Changed();
                TestFalse(TEXT("Disabling removes the collision target"),OfficePlay::FindStationClick(Controller,Station::Clock,Point));
                Controller->OpenStation(Station::Clock);
                TestTrue(TEXT("Disabled target cannot be reached by link"),Controller->Screen==Station::Desk);
                for (auto& H : Controller->RoomProfile->Hotspots)
                    if (H.Station==Station::Clock) H.bEnabled=true;
                Controller->Changed();
                TestTrue(TEXT("Enabling restores collision"),OfficePlay::FindStationClick(Controller,Station::Clock,Point));
                Controller->Back();
                return false;
            }
            else if (Stage==2)
            {
                TestTrue(TEXT("Back returns directly from door to desk"),Controller->ActiveZone=="Desk" &&
                    Controller->GetViewTarget() && Controller->GetViewTarget()->ActorHasTag("OfficeSeat"));
                return false; // Let Slate paint the new view and rebuild its hit-test grid.
            }
            else if (Stage==3)
            {
                TestFalse(TEXT("A retargeted desk arrow leaves no stale left hotspot"),
                    OfficePlay::HoverTurnArrow(Controller,{.0425,.48}));
                TestTrue(TEXT("The draft controls the right edge and vertical offset"),
                    OfficePlay::HoverTurnArrow(Controller,{.87,.65}) &&
                    !OfficePlay::HoverTurnArrow(Controller,{.87,.48}));
                TestTrue(TEXT("The full custom click area works with a pending choice"),
                    OfficePlay::Click(Controller,{.90,.73}) && Controller->ActiveZone=="Door" &&
                    Controller->Screen==Station::Desk && Controller->Turning());
                Controller->TurnRoom(-1);
                TestTrue(TEXT("A second turn cannot interrupt a transition"),Controller->ActiveZone=="Door" &&
                    OfficePlay::VisibleTurnArrows(Controller->Interface.Get())==0);
                return false;
            }
            else if (Stage==4)
            {
                TestTrue(TEXT("Observed the custom curve before arrival"),bSampled);
                TestTrue(TEXT("The pending choice survives a turn"),Controller->Session->Read().ActiveEvent=="EVT_PRINT_03" &&
                    Controller->GetViewTarget()==Door);
                Controller->Back();
                return false;
            }
            else if (Stage==5)
            {
                // Both non-rotating modes must still work after the smooth camera has been used.
                for (auto& Target : Controller->RoomProfile->Transitions)
                    Target.BlendSeconds=Target.HoldSeconds=0;
                FInputKeyEventArgs Key;
                Key.Key=EKeys::Eight;
                Key.Event=IE_Pressed;
                Controller->InputKey(Key);
                TestTrue(TEXT("Remapped number opens event"),Controller->ActiveZone=="Door" && Controller->Screen==Station::Clock);
                TestTrue(TEXT("Fade-only transition uses the final pose immediately and waits for the fade"),
                    Controller->GetViewTarget()==Door && Controller->Turning() &&
                    FMath::IsNearlyEqual(Controller->CameraView.TravelDuration(),.1f));
                return false;
            }
            else if (Stage==6)
            {
                Controller->Back(); // Close the clock.
                Controller->Back(); // Hard cut to the desk.
                TestTrue(TEXT("Zero-duration cut restores input without creating a wait"),
                    Controller->GetViewTarget()==Desk && Controller->IsRoomTurnVisible());
            }
            const auto& State=Controller->Session->Read();
            TestTrue(TEXT("No time spent or pending choice resolved"),State.Hour==0 && State.CommitNo==0 &&
                State.ActiveEvent=="EVT_PRINT_03" && Controller->Session->IsSandbox());
            Controller->RoomProfile=Base;
            Controller->ApplyBindings();
            Controller->CameraView.ConfigureRoom(*Controller,Base);
            Door->GetCameraComponent()->SetFieldOfView(OriginalFOV);
            Controller->ResetCamera();
            Controller->ReturnHome();
            TestTrue(TEXT("Clean state for walkthrough"),!Controller->Session->HasRun() && Controller->Screen==Station::Home);
            return true;
        }));
        return true;
    }
    AddError(TEXT("No room game world"));
    return false;
}
#endif
