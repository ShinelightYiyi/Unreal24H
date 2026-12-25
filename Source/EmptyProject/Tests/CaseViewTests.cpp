#include "Tests/OfficePlayHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "View/OfficeView.h"
#include "Widgets/SWidget.h"

namespace OfficePlay
{
class FCaseViewWalk final : public IAutomationLatentCommand
{
public:
    FCaseViewWalk(FAutomationTestBase& InTest, AOfficeController* PC, UUserWidget* InView)
        : Test(InTest),Owner(PC),View(InView) {}

    virtual bool Update() override
    {
        if (FPlatformTime::Seconds()<Next) return false;
        auto* P=Owner.Get();
        if (P && P->IsHourTransitionActive())
            return !Test.TestTrue(TEXT("Hour transition releases case input"),FPlatformTime::Seconds()<Next+15.);
        Next=FPlatformTime::Seconds()+.7;
        if (!P || !P->Session || (Step && !P->Session->IsSandbox()) || !View.IsValid() || !View->GetCachedWidget())
        {
            Test.AddError(TEXT("Lost isolated room UI"));
            return true;
        }
        auto Find=[&](const FString& Value){return FindCaseText(View->GetCachedWidget().ToSharedRef(),Value);};
        auto Labels=[&]{return FViewLabels(View->GetCachedWidget().ToSharedRef());};
        auto ClickLabel=[&](const FString& Value)
        {
            const auto Point=LabelCenter(P,View->GetCachedWidget().ToSharedRef(),Value);
            return Point.IsSet() && Click(P,Point.GetValue());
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
        {
            P->SelectCase("Station");
            P->SelectCase(NAME_None);
            if (!Test.TestTrue(TEXT("No fallback to a fixed case"),P->SelectedCase=="Plant" && !S.CaseLabels.Contains("Station") &&
                !Find(TEXT("西门记录")) && S.CaseById.FindRef(P->SelectedPerson)=="Plant")) break;
            Test.TestTrue(TEXT("Visible brief for the selected scene"),!S.CaseBriefs.FindRef("Plant").IsEmpty() &&
                Find(S.CaseBriefs.FindRef("Plant")).IsValid());
            for (FName Id:S.People)
            {
                const bool bPlant=S.CaseById.FindRef(Id)=="Plant";
                const auto* Person=P->Session->Person(Id);
                Test.TestTrue(TEXT("Roster filtered to scene"),Person && Find(Person->Label).IsValid()==bPlant);
            }
            const auto* Card=P->Session->Clue(Lead);
            if (!Test.TestTrue(TEXT("Only the unverified account is shown"),Card && Card->bNeedsVerification && !Card->bCanPin &&
                Card->Supports.IsEmpty() && Card->MatchPersonIds.IsEmpty() && Find(Card->Body).IsValid() &&
                Card->Body.Contains(TEXT("疑似")) && !S.CaseBriefs.FindRef("Plant").Contains(TEXT("已证实特征")))) break;
            BeforeCheck=Card->Body;
            const auto Board=Labels();
            Test.TestTrue(TEXT("Pending clue has a static status and no outbound controls"),
                Find(TEXT("待核验")).IsValid() && !Board.Buttons.Contains(TEXT("核验")) &&
                !Board.Buttons.Contains(TEXT("终端")) && !Board.Buttons.Contains(TEXT("电话")) &&
                !Board.Buttons.Contains(TEXT("举报")) && !Board.Buttons.Contains(TEXT("处理待办")));
            Shot(TEXT("RoomPendingLead.png"));
            return false;
        }
        case 2:
            P->SelectLead(Lead);
            if (!Test.TestTrue(TEXT("Selecting the pending clue leaves the board open"),
                P->Screen==K::Board && P->SelectedLead==Lead && S.Hour==0 && S.CommitNo==1)) break;
            P->Back();
            if (!Test.TestTrue(TEXT("Close board to the room"),P->Screen==K::Desk && P->ActiveZone=="Desk")) break;
            return false;
        case 3:
        {
            FVector2D Point;
            if (!Test.TestTrue(TEXT("Click the terminal prop to verify the selected clue"),
                FindStationClick(P,K::Terminal,Point) && Click(P,Point) &&
                P->Screen==K::Terminal && P->SelectedLead==Lead && S.Hour==0 && S.CommitNo==1)) break;
            return false;
        }
        case 4:
        {
            const auto Terminal=Labels();
            Test.TestTrue(TEXT("Terminal has no search request or board shortcut"),
                !Terminal.All.Contains(TEXT("申请搜查")) && !Terminal.Buttons.Contains(TEXT("线索板")) &&
                !Terminal.Buttons.Contains(TEXT("整理证据")));
            if (!Test.TestTrue(TEXT("Terminal sends a lead, not a person"),ClickLabel(TEXT("核验此条情报    ·    即时")) &&
                P->bConfirm && P->Pending.Subject.IsNone() && P->Pending.Evidence==Lead &&
                Find(BeforeCheck).IsValid() && Find(TEXT("核验疑似情报")).IsValid())) break;
            P->Confirm();
            Test.TestTrue(TEXT("Queued without advancing the hour or revealing the result"),S.Hour==0 &&
                !S.PendingConsult.IsEmpty() && P->Session->Clue(Lead) && P->Session->Clue(Lead)->Body==BeforeCheck);
            const auto Sent=Labels();
            Test.TestTrue(TEXT("Pending reply does not open or link to the clock"),P->Screen==K::Terminal &&
                !Sent.Buttons.Contains(TEXT("等待回信")) && !Sent.Buttons.Contains(TEXT("翻页钟")));
            P->Back();
            P->OpenStation(K::Clock);
            if (!Test.TestTrue(TEXT("Only opening the clock prepares the wait"),P->Screen==K::Clock && S.Hour==0)) break;
            P->Submit(P->Session->MakeRequest("Wait",NAME_None,NAME_None));
            if (P->bConfirm) P->Confirm();
            return false;
        }
        case 5:
            P->OpenStation(K::Board);
            return false;
        case 6:
        {
            const auto* Card=P->Session->Clue(Lead);
            Test.TestTrue(TEXT("Received a corrected or authenticated record with no hidden ownership"),S.Hour==1 && Card &&
                Card->bCanPin && !Card->bNeedsVerification && !P->UnverifiedLeads().Contains(Lead) && Card->Body!=BeforeCheck &&
                Card->Supports.IsEmpty() && Card->MatchPersonIds.IsEmpty() && Find(Card->Body).IsValid() &&
                Card->Body.Contains(TEXT("确定间谍")) && S.CaseBriefs.FindRef("Plant").Contains(TEXT("已证实特征")));
            for (const auto& Pair:S.CaseEvidence)
                Test.TestTrue(TEXT("Public material returned to the board"),Find(Pair.Value.Label).IsValid());
            Shot(TEXT("RoomCases.png"));
            return false;
        }
        case 7:
        {
            const auto* Person=P->Session->Person(Other);
            if (!Test.TestTrue(TEXT("Click newly public card"),Person && P->SelectedPerson!=Other && ClickLabel(Person->Label) &&
                P->SelectedPerson==Other)) break;
            P->Back();
            P->OpenStation(K::Phone);
            Test.TestTrue(TEXT("Phone follows selection"),Find(TEXT("指控材料    /    ")+Person->Label).IsValid());
            Test.TestFalse(TEXT("Phone has no board shortcut"),Labels().Buttons.Contains(TEXT("线索板")));
            P->Back();
            P->OpenStation(K::Terminal);
            Test.TestTrue(TEXT("Terminal follows selection"),Find(Person->Label).IsValid() && P->SelectedPerson==Other);
            P->Submit(P->Session->MakeRequest("Verify",Other,NAME_None));
            P->SelectPerson(FCasePlan::PersonId("Plant",1));
            if (!Test.TestTrue(TEXT("Confirmation keeps its case and person"),P->bConfirm && P->SelectedCase=="Plant" &&
                P->Pending.Subject==Other && P->SelectedPerson==Other && Find(Person->Label).IsValid() && Find(S.CaseLabels.FindRef("Plant")).IsValid())) break;
            P->Confirm();
            P->Back();
            P->OpenStation(K::Clock);
            P->Submit(P->Session->MakeRequest("Wait",NAME_None,NAME_None));
            if (P->bConfirm) P->Confirm();
            return false;
        }
        default:
        {
            Test.TestTrue(TEXT("Personal verification still works"),S.CaseEvidence.Contains(FName(*(Other.ToString()+TEXT(".Verify")))));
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
    const FName Lead=FCaseFiles::LeadId("Plant",0);
    FString BeforeCheck;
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
