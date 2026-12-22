#include "Tests/OfficePlayHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "View/OfficeView.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

namespace OfficePlay
{
class FRoomWalk final : public IAutomationLatentCommand
{
public:
    FRoomWalk(FAutomationTestBase& InTest, AOfficeController* PC) : Test(InTest), Owner(PC) {}

    virtual bool Update() override
    {
        if (FPlatformTime::Seconds() < Next) return false;
        Next = FPlatformTime::Seconds() + .65;
        auto* P = Owner.Get();
        if (!P || !P->Session || (Step && !P->Session->IsSandbox()))
        {
            Test.AddError(TEXT("Lost isolated room session"));
            return true;
        }
        using K = EDeskStation;
        const auto& S = P->Session->Read();
        auto Hit = [&](K Panel, FName Zone = NAME_None)
        {
            const FString Name = Zone.IsNone() ? StaticEnum<K>()->GetNameStringByValue(int64(Panel)) : Zone.ToString();
            FVector2D Point;
            const int32 Before = S.Revision;
            if (!Test.TestTrue(Name + TEXT(" has a visible hit target"), FindStationClick(P,Panel,Point,Zone))) return false;
            UE_LOG(LogTemp,Display,TEXT("ROOM_HIT %s -> %s (%.3f, %.3f)"), *P->ActiveZone.ToString(), *Name, Point.X, Point.Y);
            return Test.TestTrue(Name + TEXT(" opens once without a gameplay commit"),
                Click(P,Point) && P->Screen == Panel && (Zone.IsNone() || P->ActiveZone == Zone) && S.Revision == Before);
        };
        auto Submit = [&](FName Action, FName Subject = NAME_None, FName Evidence = NAME_None)
        {
            const auto Before = S.CommitNo;
            const int32 Hour = S.Hour;
            P->Submit(P->Session->MakeRequest(Action,Subject,Evidence));
            if (P->bConfirm) P->Confirm();
            Test.TestEqual(Action.ToString() + TEXT(" commits once"), S.CommitNo, Before+1);
            if (S.Hour != Hour) Next += .35; // Let the hour fade end before clicking or taking a shot.
        };
        auto Turn = [&](int32 Direction)
        {
            auto* Before = P->GetViewTarget();
            const int32 Revision = S.Revision;
            Test.TestTrue(TEXT("turn button changes only the hall camera"),
                Click(P,{(Direction>0 ? 1533. : 67.)/1600.,.5}) && P->ActiveZone=="Hall" &&
                P->GetViewTarget()!=Before && S.Revision==Revision);
        };
        switch (Step++)
        {
        case 0:
            P->BeginShift(EShiftMemory::None);
            Test.TestTrue(TEXT("studio before entering the room"), P->bInStudio && !P->Session->HasRun());
            P->AnswerQuiz(INDEX_NONE);
            break;
        case 1:
            Test.TestTrue(TEXT("start at observation point"), P->ActiveZone=="Hall" && S.Hour==0 && S.CommitNo==0);
            Shot(TEXT("RoomHall.png")); break;
        case 2: if (!Hit(K::Desk,"Door")) return true; break;
        case 3: Shot(TEXT("RoomDoor.png")); break;
        case 4: if (!Hit(K::Door)) return true; break;
        case 5: Shot(TEXT("RoomDoorPanel.png")); break;
        case 6:
            Test.TestTrue(TEXT("unseal via door panel"), Click(P,{.79,324./810}) && S.CommitNo == 1);
            P->Back();
            Test.TestTrue(TEXT("one back closes panel at door"), P->ActiveZone=="Door" && P->Screen==K::Desk &&
                S.bBagOpen && S.Evidence.Contains(Lead) && S.Hour==0);
            break;
        case 7:
            Test.TestTrue(TEXT("return button restores hall"), Click(P,{1492./1600,843./900}) && P->ActiveZone=="Hall");
            break;
        case 8: Turn(1); break;
        case 9: Shot(TEXT("RoomHallDesk.png")); break;
        case 10: if (!Hit(K::Desk,"Desk")) return true; break;
        case 11: Shot(TEXT("RoomDesk.png")); break;
        case 12: if (!Hit(K::Notebook)) return true; P->Back(); break;
        case 13: if (!Hit(K::Printer)) return true; P->Back(); break;
        case 14:
            if (!Hit(K::Terminal)) return true;
            Person=P->SelectedPerson;
            Spy=PlantSpy(*P->Session);
            if (!Test.TestTrue(TEXT("Initial person and generated target"),!Spy.IsNone() && !Person.IsNone())) return true;
            Submit("Verify",Person);
            P->Back();
            break;
        case 15:
            if (!Hit(K::Board)) return true;
            Test.TestTrue(TEXT("Trace must be authenticated before matching"),P->UnverifiedLeads().Contains(Lead) &&
                !P->Session->PreviewAction(P->Session->MakeRequest("Pin",Person,Lead)).Allowed());
            P->Back();
            break;
        case 16: if (!Hit(K::Clock)) return true; Submit("Wait"); break;
        case 17:
            Test.TestTrue(TEXT("new fault has a grace hour"), S.Hour==1 && S.Power.bWarning && !S.Power.bBlackout);
            Submit("Pin",Person,FName(*(Person.ToString()+TEXT(".Verify"))));
            Submit("Verify",NAME_None,Lead);
            if (!Hit(K::Clock)) return true;
            Submit("Wait");
            break;
        case 18:
            Test.TestTrue(TEXT("blackout at desk"), S.Hour==2 && S.Power.bBlackout && P->ActiveZone=="Desk");
            Shot(TEXT("RoomDeskBlackout.png")); break;
        case 19: P->Back(); break;
        case 20: Turn(-1); break;
        case 21: Shot(TEXT("RoomHallBlackout.png")); break;
        case 22: if (!Hit(K::Desk,"Power")) return true; break;
        case 23: Shot(TEXT("RoomPowerDark.png")); break;
        case 24:
        {
            if (!Hit(K::Power)) return true;
            const auto& Rules = P->Session->Settings()->Power;
            if (!Test.TestTrue(TEXT("three legible gauges"), S.Power.Volts.Num()==3 && !S.Power.bDistorted)) return true;
            for (int32 I=0; I<3; ++I)
            {
                P->SelectLine(I);
                for (int32 N=0; N<3 && FMath::Abs(S.Power.Volts[I]-Rules.NominalVolts)>Rules.StepVolts; ++N)
                    P->AdjustVoltage(S.Power.Volts[I]<Rules.NominalVolts);
            }
            Test.TestTrue(TEXT("restore power immediately"), !S.Power.bBlackout && !S.Power.bWarning && S.Hour==2);
            Submit("Pin",Spy,Lead);
            Test.TestTrue(TEXT("Use the checked incident as evidence"),S.Pinned(Spy,Lead));
            P->Back();
            break;
        }
        case 25: Shot(TEXT("RoomPower.png")); break;
        case 26: P->Back(); break;
        case 27: Turn(-1); break;
        case 28: Shot(TEXT("RoomHallSofa.png")); break;
        case 29: if (!Hit(K::Desk,"Sofa")) return true; break;
        case 30: Shot(TEXT("RoomSofa.png")); break;
        case 31: if (!Hit(K::Supplies)) return true; break;
        // Slate needs a layout pass between opening the panel and clicking the drink.
        case 32:
        {
            const auto Before = S.Vitals.Water;
            Test.TestTrue(TEXT("drink via tea table panel"),Click(P,{.79,277./810}));
            Test.TestTrue(TEXT("drink at sofa"), S.Hour==2 && S.Vitals.Water>Before);
            P->Back();
            break;
        }
        case 33: if (!Hit(K::Rest)) return true; break;
        case 34: Shot(TEXT("RoomRest.png")); break;
        case 35:
            Test.TestTrue(TEXT("click rest requires confirmation without advancing"),
                Click(P,{.79,385./810}) && P->bConfirm && P->Pending.Action=="Rest" && S.Hour==2);
            P->Confirm();
            Next += .35;
            break;
        case 36:
            Test.TestTrue(TEXT("rest leaves printer pending at sofa"), S.Hour==3 && S.ActiveEvent=="EVT_PRINT_03" &&
                P->Screen==K::Desk && P->ActiveZone=="Sofa");
            Shot(TEXT("RoomPending.png")); break;
        case 37:
            Test.TestTrue(TEXT("follow event button to desk without losing it"), Click(P,{1333./1600,843./900}) &&
                P->ActiveZone=="Desk" && P->Screen==K::Printer && S.ActiveEvent=="EVT_PRINT_03" && S.Hour==3);
            break;
        case 38: Shot(TEXT("RoomEvent.png")); break;
        case 39: Submit("CallDuty","CallDuty"); break;
        case 40:
            Test.TestTrue(TEXT("Printer disclosed an early lead"), S.Hour==4 && S.ActiveEvent.IsNone() &&
                S.Evidence.Contains(FCaseFiles::LeadId("Plant",5)));
            if (!Hit(K::Phone)) return true;
            Submit("Report",Spy);
            break;
        case 41:
            Test.TestTrue(TEXT("physical delivery at door"), S.Hour==5 && S.CorrectReports()==1 && !S.DoorStock.IsEmpty());
            P->OpenStation(K::Door);
            Test.TestTrue(TEXT("door link routes to correct position"), P->ActiveZone=="Door" && P->Screen==K::Door);
            break;
        case 42: Shot(TEXT("RoomDelivery.png")); break;
        case 43:
        {
            const FName Reward = P->Session->Settings()->RewardItem;
            const int32 Count = S.Stock.FindRef(Reward);
            Test.TestTrue(TEXT("pickup via door panel"), Click(P,{.79,356./810}));
            const int32 Commit = S.CommitNo;
            P->Submit(P->Session->MakeRequest("Collect",NAME_None,NAME_None));
            Test.TestTrue(TEXT("single pickup"), S.Hour==5 && S.DoorStock.IsEmpty() && S.CommitNo==Commit &&
                S.Stock.FindRef(Reward)==Count+1);
            break;
        }
        case 44: P->OpenStation(K::Clock); break;
        case 45: Submit("Wait"); break;
        case 46:
            Test.TestTrue(TEXT("completed room shift"), S.bEnded && !S.bDead && S.Hour==6 && P->Screen==K::Summary);
            P->ReturnHome();
            P->ChooseDuration(true);
            P->BeginShift(EShiftMemory::Worker);
            P->AnswerQuiz(INDEX_NONE);
            Test.TestTrue(TEXT("isolated full-day seed preview"),S.bFullDay && S.Hour==0 && P->Session->Seed()==240011);
            break;
        case 47: Submit("OpenBag"); break;
        case 48: case 49: case 50: Submit("Wait"); break;
        case 51: Submit("Leave","Leave"); break;
        case 52: case 53: case 54: Submit("Wait"); break;
        case 55:
            if (!Test.TestTrue(TEXT("Seeded encounter routes to the door at six"),
                S.Hour==6 && S.ActiveEvent=="CatDoor" && P->EventStation()==K::Door)) return true;
            P->OpenStation(K::Door);
            break;
        case 56:
            Test.TestTrue(TEXT("Cat door camera and panel"),P->ActiveZone=="Door" && P->Screen==K::Door);
            Shot(TEXT("RoomCat.png"));
            break;
        case 57:
            Submit("CatWelcome","CatWelcome");
            Test.TestTrue(TEXT("Reply is immediate and resolves only this event"),S.Hour==6 && S.ActiveEvent.IsNone());
            P->OpenStation(K::Board);
            break;
        case 58:
        case 59:
        {
            TArray<UUserWidget*> Views;
            UWidgetBlueprintLibrary::GetAllWidgetsOfClass(P,Views,UOfficeView::StaticClass());
            if (!Test.TestTrue(TEXT("Visible board with two live cases"),Views.Num()==1 && Views[0]->GetCachedWidget().IsValid() &&
                P->Screen==K::Board && S.CaseScenes.Contains("Station") && S.CaseScenes.Contains("Plant"))) return true;
            const auto Root=Views[0]->GetCachedWidget().ToSharedRef();
            const FName Target=P->SelectedCase=="Plant" ? FName("Station") : FName("Plant");
            const auto Point=LabelCenter(P,Root,S.CaseLabels.FindRef(Target));
            const int32 Before=S.CommitNo;
            if (!Test.TestTrue(TEXT("Clicking a case switches its people and pending lead without consuming an action"),
                Point.IsSet() && Click(P,Point.GetValue()) && P->SelectedCase==Target &&
                S.CaseById.FindRef(P->SelectedPerson)==Target &&
                (P->SelectedLead.IsNone() || S.CaseById.FindRef(P->SelectedLead)==Target) &&
                S.Hour==6 && S.CommitNo==Before)) return true;
            for (const auto& Pair:S.CaseEvidence)
                Test.TestTrue(TEXT("Only this case's reports are drawn"),
                    FindCaseText(Root,Pair.Value.Label).IsValid()==(S.CaseById.FindRef(Pair.Key)==Target));
            break;
        }
        default:
            Test.TestTrue(TEXT("Returned to original pending lead"),P->SelectedCase=="Plant" && P->SelectedLead==Lead);
            P->ReturnHome();
            return true;
        }
        return false;
    }
private:
    FAutomationTestBase& Test;
    const FName Lead=FCaseFiles::LeadId("Plant",0);
    FName Person,Spy;
    TWeakObjectPtr<AOfficeController> Owner;
    int32 Step = 0;
    double Next = 0;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoomWalkTest,"Survivor.Room.Walkthrough",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FRoomWalkTest::RunTest(const FString&)
{
    if (!FParse::Param(FCommandLine::Get(),TEXT("game")) || !FParse::Param(FCommandLine::Get(),TEXT("OfficeClicks")))
    {
        AddError(TEXT("Use the isolated -game -OfficeClicks test process"));
        return false;
    }
    for (const auto& Context : GEngine->GetWorldContexts())
    {
        UWorld* World = Context.World();
        if (Context.WorldType != EWorldType::Game || !World) continue;
        if (World->GetMapName().EndsWith(TEXT("L_OfficePrototype")))
        {
            AddInfo(TEXT("Run the room walkthrough separately on L_RoomBlockout"));
            return true;
        }
        auto* P = Cast<AOfficeController>(World->GetFirstPlayerController());
        if (!TestTrue(TEXT("fresh room session"), P && P->IsRoom() && P->Session && P->Session->Settings() &&
            P->Screen==EDeskStation::Home && !P->Session->HasRun())) return false;
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<OfficePlay::FRoomWalk>(*this,P));
        return true;
    }
    AddError(TEXT("No room game world"));
    return false;
}
#endif
