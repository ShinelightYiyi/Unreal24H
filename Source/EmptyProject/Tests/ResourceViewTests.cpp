#include "View/OfficeView.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Controller/OfficeController.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
// Read the live player widgets instead of checking the author's simulation log.
struct FResourceLabels
{
    FString All;
    FString Buttons;

    void Collect(TSharedRef<SWidget> Widget, bool bButton=false)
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
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FResourceVisibilityTest, "Survivor.Play.ResourceVisibility",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FResourceVisibilityTest::RunTest(const FString&)
{
    if (!FParse::Param(FCommandLine::Get(),TEXT("game")) || !FParse::Param(FCommandLine::Get(),TEXT("OfficeClicks")))
    {
        AddError(TEXT("Launch the isolated -game -OfficeClicks client"));
        return false;
    }
    using Station=EDeskStation;
    AOfficeController* P=nullptr;
    for (const auto& Context : GEngine->GetWorldContexts())
    {
        if (Context.WorldType!=EWorldType::Game || !Context.World()) continue;
        P=Cast<AOfficeController>(Context.World()->GetFirstPlayerController());
        if (P) break;
    }
    if (!TestTrue(TEXT("Idle office"),P && P->Session && P->Screen==Station::Home && !P->Session->HasRun())) return false;
    TArray<UUserWidget*> Views;
    UWidgetBlueprintLibrary::GetAllWidgetsOfClass(P,Views,UOfficeView::StaticClass());
    if (!TestTrue(TEXT("Live office UI"),Views.Num()==1 && Views[0]->GetCachedWidget().IsValid())) return false;
    P->RestartTest();
    ON_SCOPE_EXIT { if (P->Session->IsSandbox()) P->ReturnHome(); };
    if (!TestTrue(TEXT("Sandbox run"),P->Session->IsSandbox() && P->Session->HasRun())) return false;
    const auto& S=P->Session->Read();
    const auto* Rules=P->Session->Settings();
    FName Mind,Trust;
    for (auto Id : Rules->Items->GetRowNames())
    {
        const auto* Item=Rules->Item(Id);
        if (Item->bRevealSanity && !Item->bRevealTrust) Mind=Id;
        if (Item->bRevealTrust && !Item->bRevealSanity) Trust=Id;
    }
    if (!TestTrue(TEXT("Independent portable devices"),!Mind.IsNone() && !Trust.IsNone())) return false;
    auto Read=[&]{
        P->OnDisplay.Broadcast();
        FResourceLabels Result;
        Result.Collect(Views[0]->GetCachedWidget().ToSharedRef());
        return Result;
    };
    auto Check=[&](const TCHAR* What,bool bMind,bool bTrust){
        auto Labels=Read();
        TestTrue(What,Labels.All.Contains(FString::Printf(TEXT("理智  %d"),S.Vitals.Sanity))==bMind &&
            Labels.All.Contains(FString::Printf(TEXT("政府信任  %d"),S.Vitals.Trust))==bTrust);
        return Labels;
    };
    const auto Start=Check(TEXT("No hidden meters by default"),false,false);
    TestTrue(TEXT("Full food and water"),Start.All.Contains(TEXT("饱食  5")) && Start.All.Contains(TEXT("水分  5")));
    P->Submit(P->Session->MakeRequest("Wait",NAME_None,NAME_None));
    auto Preview=Check(TEXT("Confirmation hides private vitals"),false,false);
    TestTrue(TEXT("Half units on confirmation"),P->bConfirm && Preview.All.Contains(TEXT("饱食  4.5")) &&
        Preview.All.Contains(TEXT("水分  4.5")) && !Preview.All.Contains(TEXT("理智")) && !Preview.All.Contains(TEXT("信任")));
    P->Back();
    P->Session->DebugEdit("Water",-1);
    TestTrue(TEXT("Half step on dashboard"),Read().All.Contains(TEXT("水分  4.5")));
    P->OpenStation(Station::Board);
    TestFalse(TEXT("Board hides sanity and match amount"),Read().All.Contains(TEXT("理智")));
    P->Back();
    P->Session->DebugEdit("Item",1,Mind);
    Check(TEXT("Sanity only"),true,false);
    P->OpenStation(Station::Supplies);
    const auto Bag=Check(TEXT("Visibility on supply panel"),true,false);
    TestTrue(TEXT("Passive device has no use button"),Bag.All.Contains(Rules->Item(Mind)->Label) &&
        !Bag.Buttons.Contains(Rules->Item(Mind)->Label));
    P->Back();
    P->Session->DebugEdit("Item",1,Trust);
    Check(TEXT("Both devices"),true,true);
    P->Session->DebugEdit("Item",-1,Mind);
    Check(TEXT("Trust only"),false,true);
    P->Session->DebugEdit("Item",-1,Trust);
    Check(TEXT("Removal hides both again"),false,false);
    P->Session->DebugEdit("Sanity",-100);
    P->Session->DebugEdit("Event",0,"EVT_PRINT_03");
    P->OpenStation(P->EventStation());
    const FString Risk=FString::Printf(TEXT("%d%%"),Rules->CriticalFailPercent);
    TestFalse(TEXT("Risk on the event buttons is private"),Read().All.Contains(Risk));
    P->Submit(P->Session->MakeRequest("CallDuty","CallDuty",NAME_None));
    TestTrue(TEXT("Risk on confirmation is private"),P->bConfirm && !Read().All.Contains(Risk));
    P->Back();
    P->Session->DebugEdit("Item",1,Mind);
    TestTrue(TEXT("A monitor reveals risk on the same event"),Read().All.Contains(Risk));
    P->Back();
    P->Session->DebugEdit("Event",0,"CatDoor");
    P->OpenStation(P->EventStation());
    const auto Cat=Read();
    TestTrue(TEXT("A safe story branch never suggests a failure risk"),Cat.All.Contains(TEXT("门口的猫")) &&
        !Cat.All.Contains(TEXT("失败率")) && !Cat.All.Contains(TEXT("去整理线索")));
    const int32 Seed=P->Session->Seed();
    P->Session->DebugEdit("Seed",1);
    TestTrue(TEXT("Seed editing only stages a restart"),P->Session->Seed()==Seed && P->Session->RestartSeed()==Seed+1);
    TestTrue(TEXT("No extra commits"),S.Hour==0 && S.CommitNo==0 && P->Session->IsSandbox());
    return true;
}
#endif
