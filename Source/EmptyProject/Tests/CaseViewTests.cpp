#include "Tests/OfficePlayHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "View/OfficeView.h"
#include "Widgets/SViewport.h"
#include "Widgets/Text/STextBlock.h"

namespace OfficePlay
{
// Locate actual labels in the offscreen player UI, independent of the generated names.
static TSharedPtr<SWidget> FindCaseText(TSharedRef<SWidget> Widget, const FString& Value)
{
    if (!Widget->GetVisibility().IsVisible()) return {};
    if (Widget->GetType()=="STextBlock" && StaticCastSharedRef<STextBlock>(Widget)->GetText().ToString()==Value)
        return Widget;
    auto* Children=Widget->GetChildren();
    for (int32 I=0; Children && I<Children->Num(); ++I)
        if (auto Found=FindCaseText(Children->GetChildAt(I),Value)) return Found;
    return {};
}

class FCaseViewWalk final : public IAutomationLatentCommand
{
public:
    FCaseViewWalk(FAutomationTestBase& InTest, AOfficeController* PC, UUserWidget* InView)
        : Test(InTest),Owner(PC),View(InView) {}

    virtual bool Update() override
    {
        if (FPlatformTime::Seconds()<Next) return false;
        Next=FPlatformTime::Seconds()+.7;
        auto* P=Owner.Get();
        if (!P || !P->Session || (Step && !P->Session->IsSandbox()) || !View.IsValid() || !View->GetCachedWidget())
        {
            Test.AddError(TEXT("Lost isolated room UI"));
            return true;
        }
        auto Find=[&](const FString& Value){return FindCaseText(View->GetCachedWidget().ToSharedRef(),Value);};
        auto ClickLabel=[&](const FString& Value)
        {
            const auto Widget=Find(Value);
            const auto Viewport=P->GetWorld()->GetGameViewport()->GetGameViewportWidget();
            if (!Widget || !Viewport) return false;
            const auto& Box=Widget->GetCachedGeometry();
            const auto& Screen=Viewport->GetCachedGeometry();
            const FVector2D Center=Box.LocalToAbsolute(FVector2D(Box.GetLocalSize())*.5);
            return Click(P,FVector2D(Screen.AbsoluteToLocal(Center))/FVector2D(Screen.GetLocalSize()));
        };
        using K=EDeskStation;
        const auto& S=P->Session->Read();
        switch (Step++)
        {
        case 0:
            P->ChooseDuration(false);
            P->BeginShift(EShiftMemory::None);
            P->AnswerQuiz(INDEX_NONE);
            if (!Test.TestTrue(TEXT("Isolated opening"),P->Session->IsSandbox() && S.CaseScenes.Contains("Plant"))) break;
            Other=FCasePlan::PersonId("Plant",3);
            P->SelectPerson(Other);
            Test.TestTrue(TEXT("Unrevealed person unavailable"),P->SelectedPerson!=Other && !P->Session->Person(Other));
            P->Submit(P->Session->MakeRequest("OpenBag",NAME_None,NAME_None));
            P->OpenStation(K::Board);
            return false;
        case 1:
            P->SelectCase("Station");
            Test.TestTrue(TEXT("Closed scene unavailable"),P->SelectedCase.IsNone() && !S.CaseLabels.Contains("Station"));
            if (!Test.TestTrue(TEXT("Choose plant from board"),ClickLabel(S.CaseLabels.FindRef("Plant")) &&
                P->SelectedCase=="Plant" && S.CaseById.FindRef(P->SelectedPerson)=="Plant")) break;
            return false;
        case 2:
            Test.TestTrue(TEXT("Visible brief for the selected scene"),!S.CaseBriefs.FindRef("Plant").IsEmpty() &&
                Find(S.CaseBriefs.FindRef("Plant")).IsValid());
            for (FName Id:S.People)
            {
                const bool bPlant=S.CaseById.FindRef(Id)=="Plant";
                const auto* Person=P->Session->Person(Id);
                Test.TestTrue(TEXT("Roster filtered to scene"),Person && Find(Person->Label).IsValid()==bPlant);
            }
            Test.TestTrue(TEXT("Plant material visible"),S.Evidence.ContainsByPredicate([&](FName Id){
                const auto* C=P->Session->Clue(Id);
                return C && S.CaseById.FindRef(Id)=="Plant" && Find(C->Label).IsValid();
            }));
            return false;
        case 3:
        {
            const auto* Person=P->Session->Person(Other);
            if (!Test.TestTrue(TEXT("Click newly public card"),Person && P->SelectedPerson!=Other && ClickLabel(Person->Label) &&
                P->SelectedPerson==Other)) break;
            P->OpenStation(K::Phone);
            Test.TestTrue(TEXT("Phone follows selection"),Find(TEXT("指控材料    /    ")+Person->Label).IsValid());
            P->OpenStation(K::Terminal);
            Test.TestTrue(TEXT("Terminal follows selection"),Find(Person->Label).IsValid() && P->SelectedPerson==Other);
            P->SelectCase(NAME_None);
            Test.TestTrue(TEXT("Back to west gate without consuming time or committing"),
                P->SelectedCase.IsNone() && !P->SelectedPerson.IsNone() && !Find(Person->Label) &&
                S.Hour==0 && S.CommitNo==1);
            P->SelectPerson(Other);
            P->Submit(P->Session->MakeRequest("Verify",Other,NAME_None));
            P->SelectCase(NAME_None);
            if (!Test.TestTrue(TEXT("Confirmation keeps its case and person"),P->bConfirm && P->SelectedCase=="Plant" &&
                P->Pending.Subject==Other && Find(Person->Label).IsValid() && Find(S.CaseLabels.FindRef("Plant")).IsValid())) break;
            P->Confirm();
            P->Submit(P->Session->MakeRequest("Wait",NAME_None,NAME_None));
            if (P->bConfirm) P->Confirm();
            Next+=.3;
            return false;
        }
        case 4:
            P->OpenStation(K::Board);
            return false;
        case 5:
            Test.TestTrue(TEXT("New evidence and selection survive the hour"),S.Hour==1 && P->SelectedPerson==Other &&
                S.CaseEvidence.Num()>=3 && P->Screen==K::Board);
            for (const auto& Pair:S.CaseEvidence)
                Test.TestTrue(TEXT("Public material returned to the board"),Find(Pair.Value.Label).IsValid());
            Shot(TEXT("RoomCases.png"));
            return false;
        case 6:
            P->Submit(P->Session->MakeRequest("Wait",NAME_None,NAME_None));
            if (P->bConfirm) P->Confirm();
            Next+=.3;
            return false;
        default:
        {
            const FName Fourth=FCasePlan::PersonId("Plant",4);
            P->OpenStation(K::Phone);
            P->SelectPerson(Fourth);
            const auto* Card=P->Session->Person(Fourth);
            Test.TestTrue(TEXT("Newly disclosed fourth card available by phone"),Card && S.Hour==2 &&
                P->SelectedPerson==Fourth && Find(TEXT("指控材料    /    ")+Card->Label).IsValid());
            break;
        }
        }
        if (P->Session->IsSandbox()) P->ReturnHome();
        return true;
    }
private:
    FAutomationTestBase& Test;
    TWeakObjectPtr<AOfficeController> Owner;
    TWeakObjectPtr<UUserWidget> View;
    FName Other;
    int32 Step=0;
    double Next=0;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoomCaseViewTest,"Survivor.Room.CaseView",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FRoomCaseViewTest::RunTest(const FString&)
{
    if (!TestTrue(TEXT("Isolated client only"),FParse::Param(FCommandLine::Get(),TEXT("game")) &&
        FParse::Param(FCommandLine::Get(),TEXT("OfficeClicks")))) return false;
    for (const auto& Context:GEngine->GetWorldContexts())
    {
        UWorld* World=Context.World();
        if (Context.WorldType!=EWorldType::Game || !World) continue;
        auto* P=Cast<AOfficeController>(World->GetFirstPlayerController());
        if (!P || !P->IsRoom()) continue;
        TArray<UUserWidget*> Views;
        UWidgetBlueprintLibrary::GetAllWidgetsOfClass(P,Views,UOfficeView::StaticClass());
        if (!TestTrue(TEXT("Start from the room menu"),Views.Num()==1 && P->Session &&
            P->Screen==EDeskStation::Home && !P->Session->HasRun())) return false;
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<OfficePlay::FCaseViewWalk>(*this,P,Views[0]));
        return true;
    }
    AddInfo(TEXT("Run this walkthrough separately on L_RoomBlockout"));
    return true;
}
#endif
