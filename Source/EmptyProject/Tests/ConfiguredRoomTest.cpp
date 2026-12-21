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
            if (View.CameraId!="Door") continue;
            View.ReturnView="HallSofa";
            View.BlendSeconds=.22f;
            View.FadeSeconds=.1f;
            View.HoldSeconds=.06f;
            View.bSmooth=false;
            View.FieldOfView=71.f;
        }
        ACameraActor* Door = nullptr;
        for (TActorIterator<ACameraActor> It(World); It; ++It)
            if (It->ActorHasTag("OfficeZone.Door")) Door = *It;
        if (!TestNotNull(TEXT("Door camera"),Door)) return false;
        const float OriginalFOV=Door->GetCameraComponent()->FieldOfView;
        if (!P->Session->Start(EShiftMemory::Worker,47,true)) return false;
        P->RoomProfile=Draft;
        P->ApplyBindings();
        P->CameraView.ConfigureRoom(*P,Draft);
        P->Enter();
        P->Session->DebugEdit("Event",0,"EVT_PRINT_03");
        TestTrue(TEXT("Pending event routed by draft"),P->EventStation()==Station::Clock);
        P->OpenStation(P->EventStation());
        P->Back();
        TestTrue(TEXT("New hotspot location, FOV and input lock"),P->ActiveZone=="Door" && P->Screen==Station::Clock &&
            P->Turning() && FMath::IsNearlyEqual(P->CameraView.TravelDuration(),.28f) &&
            FMath::IsNearlyEqual(Door->GetCameraComponent()->FieldOfView,71.f));

        const auto Owner=TWeakObjectPtr<AOfficeController>(P);
        const double Deadline=FPlatformTime::Seconds()+8.;
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FFunctionLatentCommand>(
            [this,Owner,Door,Base,OriginalFOV,Deadline,Stage=0]() mutable
        {
            auto* Controller=Owner.Get();
            if (!Controller) { AddError(TEXT("Lost room world")); return true; }
            if (FPlatformTime::Seconds()>=Deadline) AddError(TEXT("Room transition did not finish"));
            else if (Controller->Turning() || Controller->IsPresenting()) return false;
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
                TestTrue(TEXT("Configured hall return"),Controller->ActiveZone=="Hall" && Controller->GetViewTarget() &&
                    Controller->GetViewTarget()->ActorHasTag("OfficeZone.HallSofa"));
                FInputKeyEventArgs Key;
                Key.Key=EKeys::Eight;
                Key.Event=IE_Pressed;
                Controller->InputKey(Key);
                TestTrue(TEXT("Remapped number opens event"),Controller->ActiveZone=="Door" && Controller->Screen==Station::Clock);
                return false;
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
