#include "Tests/OfficePlayHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "View/OfficeView.h"
#include "Widgets/Text/STextBlock.h"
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
void FViewLabels::Collect(TSharedRef<SWidget> Widget, bool bButton)
{
    if (!Widget->GetVisibility().IsVisible()) return;
    if (Widget->GetType()=="STextBlock")
    {
        const FString Value=StaticCastSharedRef<STextBlock>(Widget)->GetText().ToString()+TEXT("\n");
        All+=Value;
        if (bButton) Buttons+=Value;
        return;
    }
    auto* Children=Widget->GetChildren();
    for (int32 I=0; Children && I<Children->Num(); ++I)
        Collect(Children->GetChildAt(I),bButton || Widget->GetType()=="SButton");
}

// The desk camera can pan before the test runs. Click the actual visible prop.
bool FindStationClick(AOfficeController* P, EDeskStation Station, FVector2D& Fraction)
{
    int32 W = 0, H = 0;
    P->GetViewportSize(W,H);
    if (W <= 0 || H <= 0) return false;
    for (TActorIterator<AOfficeFixture> It(P->GetWorld()); It; ++It)
    {
        if (!It->GetActorEnableCollision() || It->Station != Station) continue;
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
static bool RoutePointer(AOfficeController* P, FVector2D Fraction, TOptional<FVector2D> DragTo, bool bHoverOnly)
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
    if (bHoverOnly)
    {
        for (int32 I=0; I<Path.Widgets.Num(); ++I)
        {
            const auto& Item=Path.Widgets[I].Widget;
            if (Item->GetTag()=="RoomTurnArrow") return Item->IsHovered();
        }
        return false;
    }
    Buttons.Add(EKeys::LeftMouseButton);
    SlateApp.RoutePointerDownEvent(Path,Mouse(EKeys::LeftMouseButton));
    if (DragTo.IsSet())
    {
        const FVector2D Start = Point;
        const FVector2D Target = Geometry.LocalToAbsolute(DragTo.GetValue() * FVector2D(Geometry.GetLocalSize()));
        for (int32 I = 1; I <= 10; ++I)
        {
            const FVector2D Previous = Point;
            Point = FMath::Lerp(Start,Target,I / 10.0);
            Path = SlateApp.LocateWindowUnderMouse(Point,Windows,false);
            SlateApp.RoutePointerMoveEvent(Path,FPointerEvent(0,Point,Previous,Buttons,EKeys::Invalid,0,FModifierKeysState()),false);
        }
    }
    Buttons.Reset();
    SlateApp.RoutePointerUpEvent(Path,Mouse(EKeys::LeftMouseButton));
    return true;
}

bool Click(AOfficeController* P, FVector2D Fraction, TOptional<FVector2D> DragTo)
{
    return RoutePointer(P,Fraction,DragTo,false);
}

bool HoverTurnArrow(AOfficeController* P, FVector2D Fraction)
{
    return RoutePointer(P,Fraction,{},true);
}

static int32 CountTurnArrows(TSharedRef<SWidget> Widget)
{
    if (!Widget->GetVisibility().IsVisible()) return 0;
    if (Widget->GetTag()=="RoomTurnArrow") return 1;
    int32 Count=0;
    auto* Children=Widget->GetChildren();
    for (int32 I=0; Children && I<Children->Num(); ++I) Count+=CountTurnArrows(Children->GetChildAt(I));
    return Count;
}

int32 VisibleTurnArrows(UUserWidget* View)
{
    return View && View->IsVisible() && View->GetCachedWidget()
        ? CountTurnArrows(View->GetCachedWidget().ToSharedRef()) : 0;
}

void Shot(const TCHAR* Label)
{
    if (FParse::Param(FCommandLine::Get(),TEXT("OfficeShots")))
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Screenshots")/Label, true, false);
}

// Rebuild the hidden truth for test assertions only. Player snapshots never expose identities.
FName PlantSpy(const UShiftSession& Session)
{
    FCasePlan Plan;
    TArray<FString> Errors;
    if (FCasePlan::Build(Session.Settings()->CaseRules,Session.Seed(),Plan,Errors))
        for (const auto& Scene:Plan.Scenes)
            if (Scene.Id=="Plant")
                for (const auto& Person:Scene.People) if (Person.bSpy) return Person.Id;
    return NAME_None;
}

TSharedPtr<SWidget> FindCaseText(TSharedRef<SWidget> Widget, const FString& Value, bool bPrefix)
{
    if (!Widget->GetVisibility().IsVisible()) return {};
    if (Widget->GetType()=="STextBlock")
    {
        const FString Label=StaticCastSharedRef<STextBlock>(Widget)->GetText().ToString();
        if (bPrefix ? Label.StartsWith(Value) : Label==Value) return Widget;
    }
    auto* Children=Widget->GetChildren();
    for (int32 I=0; Children && I<Children->Num(); ++I)
        if (auto Found=FindCaseText(Children->GetChildAt(I),Value,bPrefix)) return Found;
    return {};
}

TOptional<FVector2D> LabelCenter(AOfficeController* P, TSharedRef<SWidget> Root, const FString& Value, bool bPrefix)
{
    const auto Label=FindCaseText(Root,Value,bPrefix);
    const auto Viewport=P->GetWorld()->GetGameViewport()->GetGameViewportWidget();
    if (!Label || !Viewport) return {};
    const auto& Box=Label->GetCachedGeometry();
    const auto& Screen=Viewport->GetCachedGeometry();
    const FVector2D Center=Box.LocalToAbsolute(FVector2D(Box.GetLocalSize())*.5);
    return FVector2D(Screen.AbsoluteToLocal(Center))/FVector2D(Screen.GetLocalSize());
}

class FWalk final : public IAutomationLatentCommand
{
public:
    explicit FWalk(FAutomationTestBase* InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        if (FPlatformTime::Seconds() < Next) return false;
        AOfficeController* P = nullptr;
        for (auto& Context : GEngine->GetWorldContexts())
            if (Context.World() && Context.World()->IsGameWorld())
                P = Cast<AOfficeController>(Context.World()->GetFirstPlayerController());
        if (!P || !P->Session || !P->Session->Settings()) { Test->AddError(TEXT("Launch L_OfficePrototype with -game")); return true; }
        if (P->IsHourTransitionActive())
            return !Test->TestTrue(TEXT("Hour transition releases office input"),FPlatformTime::Seconds()<Next+15.);
        Next = FPlatformTime::Seconds() + 1.15;
        const auto& S = P->Session->Read();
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
        case 1:
            if (FParse::Param(FCommandLine::Get(),TEXT("OfficeClicks")))
            {
                P->ChooseDuration(true);
                Test->TestTrue(TEXT("select survival"),P->bFullDay);
                P->ChooseDuration(false);
                P->BeginShift(EShiftMemory::None);
                Test->TestTrue(TEXT("independent opening clock"),P->bInStudio && P->QuizSecondsLeft()>0 && !P->Session->HasRun());
            }
            else P->RestartTest();
            break;
        case 2:
            if (P->bInStudio) Shot(TEXT("Studio.png"));
            break;
        case 3:
            if (P->bInStudio)
            {
                const auto& Quiz = P->Session->Settings()->Quiz;
                Click(P,{.19,.53});
                Test->TestFalse(TEXT("answer by clicking second option"),P->bInStudio);
                P->AnswerQuiz(Quiz.CorrectIndex);
                Test->TestTrue(TEXT("prize exactly once before hour zero"), S.Hour == 0 && !P->bInStudio &&
                    S.Stock.FindRef(Quiz.Prize)==P->Session->Settings()->Item(Quiz.Prize)->Initial+1);
            }
            break;
        case 4:
            Shot(TEXT("Desk.png"));
            break;
        case 5:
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
        case 6:
            if (FParse::Param(FCommandLine::Get(),TEXT("OfficeClicks")))
            {
                Click(P,{.68,.93});
                Test->TestTrue(TEXT("click supplies in footer"),P->Screen==K::Supplies);
            }
            P->OpenStation(K::Supplies); Submit("OpenBag"); P->OpenStation(K::Board); break;
        case 7:
        {
            Spy=PlantSpy(*P->Session);
            Person=P->SelectedPerson;
            Reply=FName(*(Person.ToString()+TEXT(".Verify")));
            if (!Test->TestTrue(TEXT("Public generated case and pending lead"),!Spy.IsNone() && !Person.IsNone() &&
                P->SelectedCase=="Plant" && P->UnverifiedLeads().Contains(Lead))) return true;
            const auto Before=S.CommitNo;
            P->Submit(P->Session->MakeRequest("Pin",Person,Lead));
            Test->TestTrue(TEXT("Unverified lead cannot be attached"),S.CommitNo==Before && S.Pins.IsEmpty());
            P->OpenStation(K::Terminal);
            break;
        }
        case 8: Shot(TEXT("Terminal.png")); Submit("Verify",Person); Submit("Wait"); break;
        case 9:
            Test->TestTrue(TEXT("Personal reply at one"),S.Hour==1 && S.CaseEvidence.Contains(Reply));
            P->OpenStation(K::Board);
            break;
        case 10: Shot(TEXT("Board.png")); break;
        case 11:
        {
            const int32 Before = S.Vitals.Sanity;
            if (FParse::Param(FCommandLine::Get(),TEXT("OfficeClicks")))
            {
                TArray<UUserWidget*> Views;
                UWidgetBlueprintLibrary::GetAllWidgetsOfClass(P,Views,UOfficeView::StaticClass());
                if (!Test->TestTrue(TEXT("Rendered case board"),Views.Num()==1 && Views[0]->GetCachedWidget().IsValid())) return true;
                const auto Root=Views[0]->GetCachedWidget().ToSharedRef();
                const auto From=LabelCenter(P,Root,S.CaseEvidence.FindRef(Reply).Label);
                const auto To=LabelCenter(P,Root,S.CasePeople.FindRef(Person).Label);
                Test->TestTrue(TEXT("Drag generated reply onto matching person"),
                    From.IsSet() && To.IsSet() && Click(P,From.GetValue(),To));
            }
            else Submit("Pin",Person,Reply);
            Test->TestTrue(TEXT("Drag restores sanity once"), S.Pinned(Person,Reply) &&
                S.Vitals.Sanity == Before + P->Session->Settings()->MatchSanity && S.Hour == 1);
            Submit("Verify",NAME_None,Lead);
            Shot(TEXT("Matched.png"));
            break;
        }
        case 12:
            Test->TestTrue(TEXT("first fluctuation gives one hour of warning"),S.Power.bWarning && !S.Power.bBlackout);
            P->OpenStation(K::Power);
            break;
        case 13: Shot(TEXT("Power.png")); break;
        case 14:
            if (FParse::Param(FCommandLine::Get(),TEXT("OfficeClicks")))
            {
                Click(P,{360./1600,475./900});
                Test->TestEqual(TEXT("select line 2"),P->SelectedLine,1);
            }
            else P->SelectLine(1);
            break;
        case 15:
        {
            const int32 Old = S.Power.Volts[1];
            if (FParse::Param(FCommandLine::Get(),TEXT("OfficeClicks"))) Click(P,{624./1600,383./900});
            else P->AdjustVoltage(true);
            Test->TestTrue(TEXT("button adjusts one line immediately"),S.Hour == 1 &&
                S.Power.Volts[1] == Old + P->Session->Settings()->Power.StepVolts);
            P->AdjustVoltage(false);
            Submit("Wait");
            break;
        }
        case 16:
            Test->TestTrue(TEXT("dark at 02:00"),S.Power.bBlackout && S.Hour == 2);
            Shot(TEXT("Blackout.png"));
            break;
        case 17: P->OpenStation(K::Terminal); break;
        case 18: Shot(TEXT("Offline.png")); break;
        case 19: Submit("Wait"); break;
        case 20:
            Test->TestTrue(TEXT("sample event is at the configured printer"), S.Hour == 3 &&
                S.ActiveEvent == "EVT_PRINT_03" && P->Screen == K::Printer);
            Shot(TEXT("Printer.png"));
            break;
        case 21:
        {
            P->OpenStation(K::Board);
            Submit("Pin",Spy,Lead);
            Test->TestTrue(TEXT("Verified report can pin while the event is pending"),S.Pinned(Spy,Lead));
            P->OpenStation(K::Power);
            const auto& Rules = P->Session->Settings()->Power;
            for (int32 I=0; I<3; ++I)
            {
                P->SelectLine(I);
                for (int32 N=0; N<3 && FMath::Abs(S.Power.Volts[I]-Rules.NominalVolts)>Rules.StepVolts; ++N)
                    P->AdjustVoltage(S.Power.Volts[I]<Rules.NominalVolts);
            }
            Test->TestTrue(TEXT("restore power while event pending"),!S.Power.bBlackout && S.Hour==3 && !S.ActiveEvent.IsNone());
            P->OpenStation(K::Printer);
            break;
        }
        case 22: Submit("CallDuty","CallDuty"); break;
        case 23:
            Test->TestTrue(TEXT("Event granted the next lead early"),S.Hour==4 && S.Evidence.Contains(FCaseFiles::LeadId("Plant",5)));
            P->OpenStation(K::Phone);
            Submit("Report",Spy);
            break;
        case 24: Test->TestEqual(TEXT("receipt"),S.CorrectReports(),1); Submit("Wait"); break;
        case 25: Test->TestTrue(TEXT("end"),S.bEnded); Shot(TEXT("Summary.png")); break;
        default: P->ReturnHome(); return true;
        }
        return false;
    }
private:
    FAutomationTestBase* Test;
    const FName Lead=FCaseFiles::LeadId("Plant",0);
    FName Person,Reply,Spy;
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
