#include "Controller/OfficeController.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "UnrealClient.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SWindow.h"
#include "Widgets/SViewport.h"

namespace OfficePlay
{
// The desk camera can pan before the test runs. Click the actual visible prop.
bool FindStationClick(AOfficeController* P, EDeskStation Station, FVector2D& Fraction)
{
    int32 W = 0, H = 0;
    P->GetViewportSize(W,H);
    if (W <= 0 || H <= 0) return false;
    for (TActorIterator<AOfficeFixture> It(P->GetWorld()); It; ++It)
    {
        if (It->Station != Station) continue;
        FVector Center, Extent;
        It->GetActorBounds(true,Center,Extent);
        FVector2D Pixel;
        if (!P->ProjectWorldLocationToScreen(Center,Pixel) ||
            Pixel.X < 0 || Pixel.X >= W || Pixel.Y < 0 || Pixel.Y >= H) continue;
        FHitResult Hit;
        if (!P->GetHitResultAtScreenPosition(Pixel,ECC_Visibility,false,Hit) || Hit.GetActor() != *It) continue;
        Fraction = FVector2D(Pixel.X / W,Pixel.Y / H);
        return true;
    }
    return false;
}

// Inject into this offscreen Slate window only. No OS cursor movement or global key injection.
bool Click(AOfficeController* P, FVector2D Fraction)
{
    auto* G = P->GetWorld()->GetGameViewport();
    auto Window = G->GetWindow();
    auto Viewport = G->GetGameViewportWidget();
    if (!Window || !Viewport) return false;
    auto& SlateApp = FSlateApplication::Get();
    const auto& Geometry = Viewport->GetCachedGeometry();
    FVector2D Point = Geometry.LocalToAbsolute(Fraction * FVector2D(Geometry.GetLocalSize()));
    TArray<TSharedRef<SWindow>> Windows { Window.ToSharedRef() };
    auto Path = SlateApp.LocateWindowUnderMouse(Point, Windows, false);
    if (!Path.IsValid()) return false;
    UE_LOG(LogTemp, Display, TEXT("OFFICE_HIT %s"), *Path.GetLastWidget()->GetTypeAsString());
    TSet<FKey> Buttons;
    auto Mouse = [&](FKey Key){return FPointerEvent(0,Point,Point,Buttons,Key,0,FModifierKeysState());};
    SlateApp.RoutePointerMoveEvent(Path, Mouse(EKeys::Invalid), false);
    Buttons.Add(EKeys::LeftMouseButton);
    SlateApp.RoutePointerDownEvent(Path,Mouse(EKeys::LeftMouseButton));
    Buttons.Reset();
    SlateApp.RoutePointerUpEvent(Path,Mouse(EKeys::LeftMouseButton));
    return true;
}

class FWalk final : public IAutomationLatentCommand
{
public:
    explicit FWalk(FAutomationTestBase* InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        if (FPlatformTime::Seconds() < Next) return false;
        Next = FPlatformTime::Seconds() + 1.15;
        AOfficeController* P = nullptr;
        for (auto& Context : GEngine->GetWorldContexts())
            if (Context.World() && Context.World()->IsGameWorld())
                P = Cast<AOfficeController>(Context.World()->GetFirstPlayerController());
        if (!P || !P->Session || !P->Session->Settings()) { Test->AddError(TEXT("Launch L_OfficePrototype with -game")); return true; }
        const auto& S = P->Session->Read();
        auto Shot = [](const TCHAR* Label)
        {
            if (FParse::Param(FCommandLine::Get(),TEXT("OfficeShots")))
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Screenshots")/Label, true, false);
        };
        auto Submit = [this,P,&S](FName A,FName Id=NAME_None,FName C=NAME_None)
        {
            const auto Before = S.CommitNo;
            P->Submit(FDeskRequest{A,Id,C,S.Revision,S.RunId});
            if (P->bConfirm) P->Confirm();
            Test->TestEqual(A.ToString() + TEXT(" commits exactly once"),S.CommitNo,Before + 1);
        };
        using K=EDeskStation;
        switch (Step++)
        {
        case 0: Shot(TEXT("Start.png")); break;
        case 1: P->RestartTest(); break;
        case 2:
            Shot(TEXT("Desk.png"));
            break;
        case 3:
        {
            if (!P->Session->IsSandbox()) { Test->AddError(TEXT("No test isolation")); return true; }
            const auto Before = S.CommitNo;
            const int32 Revision = S.Revision;
            if (FParse::Param(FCommandLine::Get(),TEXT("OfficeClicks")))
            {
                FVector2D ClockPoint;
                if (Test->TestTrue(TEXT("projected ray hits clock"), FindStationClick(P,K::Clock,ClockPoint)))
                    Test->TestTrue(TEXT("route clock click through Slate"),Click(P,ClockPoint));
                Test->TestTrue(TEXT("click on clock"),P->Screen==K::Clock);
            }
            else P->OpenStation(K::Clock);
            P->OnDisplay.Broadcast();
            Test->TestEqual(TEXT("refresh and navigation do not commit"),S.CommitNo,Before);
            Test->TestEqual(TEXT("refresh and navigation preserve gameplay revision"),S.Revision,Revision);
            Test->TestEqual(TEXT("clock inspection is free"),S.Hour,0);
            break;
        }
        case 4:
            if (FParse::Param(FCommandLine::Get(),TEXT("OfficeClicks")))
            {
                Click(P,{.77,.93});
                Test->TestTrue(TEXT("click supplies in footer"),P->Screen==K::Supplies);
            }
            P->OpenStation(K::Supplies); Submit("OpenBag"); P->OpenStation(K::Terminal); break;
        case 5: Shot(TEXT("Terminal.png")); Submit("Verify","Elena"); Submit("Wait"); break;
        case 6: Test->TestTrue(TEXT("roster"), S.bRosterOpen); P->OpenStation(K::Board); break;
        case 7: Shot(TEXT("Board.png")); break;
        case 8: Submit("Pin","Elena","Gate"); Submit("Wait"); Submit("Wait"); break;
        case 9:
            Test->TestTrue(TEXT("sample event is at the configured printer"), S.Hour == 3 &&
                S.ActiveEvent == "EVT_PRINT_03" && P->Screen == K::Printer);
            Shot(TEXT("Printer.png"));
            break;
        case 10: Submit("CallDuty","CallDuty"); break;
        case 11: Test->TestTrue(TEXT("callback"),S.Evidence.Contains("Roster")); P->OpenStation(K::Phone); Submit("Report","Elena"); break;
        case 12: Test->TestEqual(TEXT("receipt"),S.CorrectReports(),1); Submit("Wait"); break;
        case 13: Test->TestTrue(TEXT("end"),S.bEnded); Shot(TEXT("Summary.png")); break;
        default: P->ReturnHome(); return true;
        }
        return false;
    }
private:
    FAutomationTestBase* Test;
    int32 Step=0;
    double Next=0;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOfficePlayTest,"Survivor.Play.Walkthrough",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FOfficePlayTest::RunTest(const FString& Parameters)
{
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<OfficePlay::FWalk>(this));
    return true;
}
#endif
