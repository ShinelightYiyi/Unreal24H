#include "Tests/OfficePlayHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "View/OfficeView.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "Sound/SoundBase.h"

namespace OfficePlay
{
class FRoomWalk final : public IAutomationLatentCommand
{
public:
    FRoomWalk(FAutomationTestBase& InTest, AOfficeController* PC, UUserWidget* InView)
        : Test(InTest), Owner(PC), View(InView) {}

    virtual bool Update() override
    {
        // Inspect every frame during a turn, even while the walkthrough waits between clicks.
        auto* P = Owner.Get();
        if (TrackedHour!=INDEX_NONE)
        {
            if (!ObserveHour(P)) return true;
            if (TrackedHour!=INDEX_NONE) return false;
        }
        if (TurnSign)
        {
            if (!ObserveTurn(P)) return true;
            if (TurnSign) return false;
        }
        if (FPlatformTime::Seconds() < Next) return false;
        Next = FPlatformTime::Seconds() + .65;
        if (!P || !P->Session || (Step && !P->Session->IsSandbox()) || !View.IsValid() || !View->GetCachedWidget())
        {
            Test.AddError(TEXT("Lost isolated room session"));
            return true;
        }
        using K = EDeskStation;
        const auto& S = P->Session->Read();
        auto Arrows = [&]{ return VisibleTurnArrows(View.Get()); };
        auto Labels = [&]{ return FViewLabels(View->GetCachedWidget().ToSharedRef()); };
        auto CheckReminder = [&](const FString& Station, const FString& Title)
        {
            const auto Room=Labels();
            Test.TestTrue(Station+TEXT(" event appears as a static reminder"),Room.All.Contains(Station) &&
                Room.All.Contains(Title) && !Room.Buttons.Contains(Title) && !Room.Buttons.Contains(TEXT("处理待办")));
        };
        const FVector2D DeskArrow(.0425,.48);
        // Match the label before the changing clock, inventory count or voltage suffix.
        auto Tap = [&](const FString& Caption)
        {
            auto Point=LabelCenter(P,View->GetCachedWidget().ToSharedRef(),Caption,true);
            return Test.TestTrue(TEXT("Click visible control: ")+Caption,Point.IsSet() && Click(P,Point.GetValue()));
        };
        auto RightClick = [&]()
        {
            FInputKeyEventArgs Mouse;
            Mouse.Key=EKeys::RightMouseButton;
            Mouse.Event=IE_Pressed;
            P->InputKey(Mouse);
            Mouse.Event=IE_Released;
            P->InputKey(Mouse);
        };
        auto Hit = [&](K Panel, bool bExpectShot=false)
        {
            const FString Name = StaticEnum<K>()->GetNameStringByValue(int64(Panel));
            FVector2D Point;
            const int32 Before = S.Revision;
            auto* Camera=P->GetViewTarget();
            if (!Test.TestTrue(Name + TEXT(" has a visible hit target"), FindStationClick(P,Panel,Point))) return false;
            UE_LOG(LogTemp,Display,TEXT("ROOM_HIT %s -> %s (%.3f, %.3f)"), *P->ActiveZone.ToString(), *Name, Point.X, Point.Y);
            if (!Test.TestTrue(Name + TEXT(" opens without a gameplay commit"),
                Click(P,Point) && P->Screen == Panel && S.Revision == Before)) return false;
            return bExpectShot
                ? Test.TestTrue(Name + TEXT(" starts an inspection shot"),P->IsPresenting() && P->GetViewTarget()!=Camera)
                : Test.TestTrue(Name + TEXT(" opens in place"),P->GetViewTarget()==Camera);
        };
        auto Submit = [&](FName Action, FName Subject = NAME_None, FName Evidence = NAME_None)
        {
            const auto Before = S.CommitNo;
            const int32 Hour = S.Hour;
            P->Submit(P->Session->MakeRequest(Action,Subject,Evidence));
            if (P->bConfirm) P->Confirm();
            Test.TestEqual(Action.ToString() + TEXT(" commits once"), S.CommitNo, Before+1);
            Test.TestEqual(Action.ToString() + TEXT(" shows time only for an advance"),P->IsHourTransitionActive(),S.Hour!=Hour);
        };
        auto Turn = [&](FName Destination, double Y)
        {
            const int32 Revision = S.Revision;
            const FVector2D Point(Destination=="Door" ? DeskArrow.X : 1.-DeskArrow.X,Y);
            if (!Test.TestTrue(TEXT("Exactly one edge arrow, no footer turn button"),Arrows()==1 &&
                !FindCaseText(View->GetCachedWidget().ToSharedRef(),TEXT("转向门口")) &&
                !FindCaseText(View->GetCachedWidget().ToSharedRef(),TEXT("返回主桌面")))) return false;
            if (!WatchTurn(P,Destination=="Door" ? -1 : 1)) return false;
            if (!Test.TestTrue(TEXT("Click the current edge arrow"),P->ActiveZone!=Destination && Click(P,Point))) return false;
            bool bOk=Test.TestEqual(TEXT("Arrow switches the view"),P->ActiveZone,Destination);
            bOk &= Test.TestTrue(TEXT("Turn keeps the room open"),P->Screen==K::Desk);
            bOk &= Test.TestEqual(TEXT("Turn does not change gameplay"),S.Revision,Revision);
            bOk &= Test.TestEqual(TEXT("Hide arrow during travel"),Arrows(),0);
            return bOk;
        };
        switch (Step++)
        {
        case 0:
            P->BeginShift(EShiftMemory::None);
            Test.TestTrue(TEXT("No room arrow in the studio"), P->bInStudio && !P->Session->HasRun() && Arrows()==0);
            P->AnswerQuiz(INDEX_NONE);
            P->OpenStation(K::Pause);
            Test.TestTrue(TEXT("No room arrow while paused"), P->Screen==K::Pause && Arrows()==0);
            P->Back();
            break;
        case 1:
            Test.TestTrue(TEXT("Start at the main desk"),P->ActiveZone=="Desk" && S.Hour==0 && S.CommitNo==0 &&
                P->GetViewTarget() && P->GetViewTarget()->ActorHasTag("OfficeSeat"));
            for (const K Panel:{K::Board,K::Supplies,K::Terminal})
            {
                P->OpenStation(Panel);
                Test.TestTrue(TEXT("No door shortcut before opening the bag"),P->Screen==Panel &&
                    !Labels().Buttons.Contains(TEXT("门口")));
                P->Back();
            }
            Shot(TEXT("RoomDesk.png")); break;
        case 2:
            if (ArrowProbe++==0)
            {
                Test.TestTrue(TEXT("Desk has no right-hand shortcut"),Click(P,{.9575,.48}) &&
                    P->ActiveZone=="Desk" && P->Screen==K::Desk);
                Test.TestTrue(TEXT("Hover reaches the left arrow"),HoverTurnArrow(P,DeskArrow));
                --Step;
                break;
            }
            if (ArrowProbe==2)
            {
                Test.TestTrue(TEXT("Dwelling on a turn arrow is inert"), P->ActiveZone=="Desk" &&
                    S.Hour==0 && S.CommitNo==0 && Arrows()==1);
                Shot(TEXT("RoomArrowHover.png"));
                --Step;
                break;
            }
            Test.TestTrue(TEXT("Releasing outside cancels the turn"),Click(P,DeskArrow,FVector2D(.15,.48)) &&
                P->ActiveZone=="Desk" && P->Screen==K::Desk && S.CommitNo==0);
            Test.TestTrue(TEXT("Pointer can re-enter the arrow after cancelling"),HoverTurnArrow(P,DeskArrow));
            // Exercise the tall click area above and below the much smaller visible icon.
            if (!Turn("Door",.36)) return true;
            break;
        case 3:
            Test.TestTrue(TEXT("Facing the door"),P->GetViewTarget() && P->GetViewTarget()->ActorHasTag("OfficeZone.Door"));
            Shot(TEXT("RoomDoor.png")); break;
        case 4: if (!Hit(K::Door)) return true; break;
        case 5:
            Test.TestEqual(TEXT("No arrow over the door panel"),Arrows(),0);
            Shot(TEXT("RoomDoorPanel.png")); break;
        case 6:
            Test.TestTrue(TEXT("unseal via door panel"), Tap(TEXT("拆开密封纸袋")) && S.CommitNo == 1);
            Test.TestTrue(TEXT("Unsealing the bag keeps the door panel without a board shortcut"),
                P->Screen==K::Door && !Labels().Buttons.Contains(TEXT("线索板")));
            RightClick();
            Test.TestTrue(TEXT("one back closes panel at door"), P->ActiveZone=="Door" && P->Screen==K::Desk &&
                S.bBagOpen && S.Evidence.Contains(Lead) && S.Hour==0);
            break;
        case 7: if (!Turn("Desk",.60)) return true; break;
        case 8:
            RightClick();
            Test.TestTrue(TEXT("Right click stays on the main desk"),P->ActiveZone=="Desk" && S.Hour==0 && S.CommitNo==1);
            Shot(TEXT("RoomDeskStocked.png")); break;
        case 9: if (!Hit(K::Notebook)) return true; P->Back(); break;
        case 10:
        {
            if (!Hit(K::Printer)) return true;
            const auto Printer=Labels();
            Test.TestTrue(TEXT("Idle printer offers no cross-panel controls"),
                !Printer.Buttons.Contains(TEXT("线索板")) && !Printer.Buttons.Contains(TEXT("笔记本")));
            P->Back();
            break;
        }
        case 11:
            if (!Hit(K::Terminal)) return true;
            Person=P->SelectedPerson;
            Spy=PlantSpy(*P->Session);
            if (!Test.TestTrue(TEXT("Initial person and generated target"),!Spy.IsNone() && !Person.IsNone())) return true;
            Submit("Verify",Person);
            P->Back();
            break;
        case 12:
            if (!Hit(K::Board)) return true;
            Test.TestTrue(TEXT("Trace must be authenticated before matching"),P->UnverifiedLeads().Contains(Lead) &&
                !P->Session->PreviewAction(P->Session->MakeRequest("Pin",Person,Lead)).Allowed());
            P->Back();
            break;
        case 13: if (!Hit(K::Clock)) return true; break;
        case 14:
            if (!Test.TestTrue(TEXT("Clock preview does not advance time"),Tap(TEXT("等待下一整点")) &&
                P->bConfirm && P->Pending.Action=="Wait" && S.Hour==0)) return true;
            break;
        case 15:
            Test.TestEqual(TEXT("No arrow during confirmation"),Arrows(),0);
            if (!Tap(TEXT("确认执行"))) return true;
            Test.TestTrue(TEXT("Clock confirmation starts the hour transition"),P->IsHourTransitionActive());
            break;
        case 16:
        {
            Test.TestTrue(TEXT("new fault has a grace hour"), S.Hour==1 && S.Power.bWarning && !S.Power.bBlackout);
            Submit("Pin",Person,FName(*(Person.ToString()+TEXT(".Verify"))));
            Submit("Verify",NAME_None,Lead);
            if (!Hit(K::Clock)) return true;
            const auto Clock=Labels();
            Test.TestTrue(TEXT("Clock has no notebook or voltage adjustment shortcut"),
                !Clock.Buttons.Contains(TEXT("笔记本")) && !Clock.Buttons.Contains(TEXT("调压")) &&
                !Clock.Buttons.Contains(TEXT("配电箱")));
            Submit("Wait");
            break;
        }
        case 17:
        {
            Test.TestTrue(TEXT("blackout at desk"), S.Hour==2 && S.Power.bBlackout && P->ActiveZone=="Desk");
            P->OpenStation(K::Terminal);
            const auto Offline=Labels();
            Test.TestTrue(TEXT("Offline terminal stays offline without power or board shortcuts"),
                P->Screen==K::Terminal && Offline.All.Contains(TEXT("终端离线")) &&
                !Offline.Buttons.Contains(TEXT("配电箱")) && !Offline.Buttons.Contains(TEXT("线索板")));
            P->Back();
            P->OpenStation(K::Board);
            Test.TestTrue(TEXT("No power shortcut on the board in darkness"),
                P->Screen==K::Board && !Labels().Buttons.Contains(TEXT("配电箱")));
            P->Back();
            Shot(TEXT("RoomDeskBlackout.png")); break;
        }
        case 18: if (!Turn("Door",DeskArrow.Y)) return true; break;
        case 19: Shot(TEXT("RoomDoorBlackout.png")); break;
        case 20: if (!Hit(K::Power)) return true; break;
        case 21:
        {
            const auto Power=Labels();
            Test.TestTrue(TEXT("Power controls do not link to other objects"),!Power.Buttons.Contains(TEXT("门口")) &&
                !Power.Buttons.Contains(TEXT("终端")) && !Power.Buttons.Contains(TEXT("线索板")));
            Shot(TEXT("RoomPowerDark.png")); break;
        }
        case 22:
        {
            const auto& Rules = P->Session->Settings()->Power;
            if (!Test.TestTrue(TEXT("three legible gauges"), S.Power.Volts.Num()==3 && !S.Power.bDistorted)) return true;
            const int32 Line=S.Power.Volts.IndexOfByPredicate([&](int32 V)
                {return FMath::Abs(V-Rules.NominalVolts)>Rules.StepVolts;});
            if (Line!=INDEX_NONE)
            {
                if (!Test.TestTrue(TEXT("Click the out-of-range circuit"),Tap(FString::Printf(TEXT("L%d    "),Line+1)) &&
                    P->SelectedLine==Line && P->ActiveZone=="Door")) return true;
                break;
            }
            if (!Test.TestTrue(TEXT("Close restored panel in place"), !S.Power.bBlackout && !S.Power.bWarning &&
                S.Hour==2 && Tap(TEXT("关闭仪表")) && P->ActiveZone=="Door" && P->Screen==K::Desk)) return true;
            Step=24;
            break;
        }
        case 23:
        {
            const int32 I=P->SelectedLine;
            const int32 Nominal=P->Session->Settings()->Power.NominalVolts;
            const int32 Before=S.Power.Volts[I]-Nominal;
            if (!Test.TestTrue(TEXT("Adjusting voltage moves one step closer without spending an hour"),
                Tap(Before<0 ? TEXT("升压") : TEXT("降压")) && S.Hour==2 && P->ActiveZone=="Door" &&
                FMath::Abs(S.Power.Volts[I]-Nominal)<FMath::Abs(Before))) return true;
            Step=22;
            break;
        }
        case 24: Shot(TEXT("RoomPower.png")); break;
        case 25:
            if (!WatchTurn(P,1)) return true;
            RightClick();
            Test.TestTrue(TEXT("Right click at the door returns straight to the desk"),P->ActiveZone=="Desk" && S.Hour==2);
            break;
        case 26:
            if (!Hit(K::Board)) return true;
            Submit("Pin",Spy,Lead);
            Test.TestTrue(TEXT("Use the checked incident as evidence"),S.Pinned(Spy,Lead));
            P->Back();
            break;
        case 27: if (!Hit(K::Supplies)) return true; break;
        case 28: Shot(TEXT("RoomSupplies.png")); break;
        case 29:
        {
            const auto Before = S.Vitals.Water;
            const int32 Count=S.Stock.FindRef("Bottle");
            Test.TestTrue(TEXT("Drink at desk without advancing"),Tap(TEXT("瓶装水")) && P->ActiveZone=="Desk" &&
                S.Hour==2 && S.Vitals.Water>Before && S.Stock.FindRef("Bottle")==Count-1);
            P->Back();
            break;
        }
        case 30: if (!Hit(K::Rest)) return true; break;
        case 31:
        {
            const auto Rest=Labels();
            Test.TestTrue(TEXT("Rest offers no supplies or board shortcuts"),!Rest.Buttons.Contains(TEXT("物资")) &&
                !Rest.Buttons.Contains(TEXT("线索板")) && !Rest.Buttons.Contains(TEXT("配电箱")));
            Shot(TEXT("RoomRest.png")); break;
        }
        case 32: case 34:
            if (!Test.TestTrue(TEXT("Desk rest requires confirmation without advancing"),
                Tap(TEXT("休息一小时")) && P->bConfirm && P->Pending.Action=="Rest" && S.Hour==2)) return true;
            break;
        case 33:
            RightClick();
            Test.TestTrue(TEXT("Cancel keeps the rest panel on the desk"),!P->bConfirm && P->Screen==K::Rest &&
                P->ActiveZone=="Desk" && S.Hour==2);
            break;
        case 35:
            if (!Tap(TEXT("确认执行"))) return true;
            Test.TestTrue(TEXT("Rest confirmation starts the hour transition"),P->IsHourTransitionActive());
            break;
        case 36:
            Test.TestTrue(TEXT("Rest advances one hour with printer pending at desk"),S.Hour==3 &&
                S.ActiveEvent=="EVT_PRINT_03" && P->Screen==K::Desk && P->ActiveZone=="Desk" && Arrows()==1);
            CheckReminder(TEXT("打印机"),TEXT("卡纸警报"));
            Shot(TEXT("RoomPending.png")); break;
        case 37:
            if (!Hit(K::Printer,true)) return true;
            Test.TestTrue(TEXT("Click the printer to handle its event without leaving the desk"),
                P->ActiveZone=="Desk" && S.ActiveEvent=="EVT_PRINT_03" && S.Hour==3);
            Next+=.35;
            break;
        case 38:
        {
            Test.TestTrue(TEXT("Inspection returns to the desk before resolving the event"),!P->IsPresenting() &&
                P->GetViewTarget() && P->GetViewTarget()->ActorHasTag("OfficeSeat") &&
                P->Screen==K::Printer && S.ActiveEvent=="EVT_PRINT_03" && S.Hour==3);
            const auto Event=Labels();
            Test.TestTrue(TEXT("Event choices stay on the printer"),Event.All.Contains(TEXT("卡纸警报")) &&
                !Event.Buttons.Contains(TEXT("整理线索")) && !Event.Buttons.Contains(TEXT("处理待办")));
            Shot(TEXT("RoomEvent.png")); break;
        }
        case 39: Submit("CallDuty","CallDuty"); break;
        case 40:
            Test.TestTrue(TEXT("Printer disclosed an early lead"), S.Hour==4 && S.ActiveEvent.IsNone() &&
                S.Evidence.Contains(FCaseFiles::LeadId("Plant",5)));
            if (!Hit(K::Supplies)) return true;
            break;
        case 41:
        {
            const auto Before=S.Vitals.Satiety;
            const int32 Count=S.Stock.FindRef("Bread");
            Test.TestTrue(TEXT("Eat at desk without advancing"),Tap(TEXT("黑麦面包")) && P->ActiveZone=="Desk" &&
                S.Hour==4 && S.Vitals.Satiety>Before && S.Stock.FindRef("Bread")==Count-1);
            RightClick();
            break;
        }
        case 42:
            if (!Hit(K::Phone)) return true;
            Submit("Report",Spy);
            break;
        case 43:
            Test.TestTrue(TEXT("physical delivery at door"), S.Hour==5 && S.CorrectReports()==1 && !S.DoorStock.IsEmpty());
            if (!Hit(K::Supplies)) return true;
            Test.TestFalse(TEXT("A delivery adds no door shortcut to supplies"),Labels().Buttons.Contains(TEXT("门口")));
            P->Back();
            break;
        case 44: if (!Turn("Door",DeskArrow.Y)) return true; break;
        case 45: if (!Hit(K::Door)) return true; break;
        case 46: Shot(TEXT("RoomDelivery.png")); break;
        case 47:
        {
            const FName Reward = P->Session->Settings()->RewardItem;
            const int32 Count = S.Stock.FindRef(Reward);
            if (!Tap(TEXT("领取门口配给"))) return true;
            const int32 Commit = S.CommitNo;
            P->Submit(P->Session->MakeRequest("Collect",NAME_None,NAME_None));
            Test.TestTrue(TEXT("single pickup"), S.Hour==5 && S.DoorStock.IsEmpty() && S.CommitNo==Commit &&
                S.Stock.FindRef(Reward)==Count+1);
            break;
        }
        case 48:
            RightClick();
            Test.TestTrue(TEXT("Closing deliveries stays at the door"),P->ActiveZone=="Door" && P->Screen==K::Desk);
            break;
        case 49: if (!Turn("Desk",DeskArrow.Y)) return true; break;
        case 50:
            if (!Hit(K::Clock)) return true;
            Test.TestTrue(TEXT("Return to the clock on the desk without advancing"),P->ActiveZone=="Desk" && S.Hour==5);
            Submit("Wait"); break;
        case 51:
            Test.TestTrue(TEXT("completed room shift"), S.bEnded && !S.bDead && S.Hour==6 && P->Screen==K::Summary);
            P->ReturnHome();
            P->ChooseDuration(true);
            P->BeginShift(EShiftMemory::Worker);
            P->AnswerQuiz(INDEX_NONE);
            Test.TestTrue(TEXT("isolated full-day seed preview"),S.bFullDay && S.Hour==0 && P->Session->Seed()==240011);
            break;
        case 52: Submit("OpenBag"); break;
        case 53: case 54: case 55: Submit("Wait"); break;
        case 56: Submit("Leave","Leave"); break;
        case 57: case 58: case 59: Submit("Wait"); break;
        case 60:
            if (!Test.TestTrue(TEXT("Seeded door encounter does not leave the desk at six"),
                S.Hour==6 && S.ActiveEvent=="CatDoor" && P->EventStation()==K::Door &&
                P->ActiveZone=="Desk" && P->Screen==K::Desk)) return true;
            CheckReminder(TEXT("门口"),TEXT("门口的猫"));
            if (!Turn("Door",DeskArrow.Y)) return true;
            break;
        case 61: if (!Hit(K::Door)) return true; break;
        case 62:
            Test.TestTrue(TEXT("Cat event opens only at the door"),P->ActiveZone=="Door" && P->Screen==K::Door &&
                S.Hour==6 && S.ActiveEvent=="CatDoor" && Labels().All.Contains(TEXT("门口的猫")));
            Shot(TEXT("RoomCat.png"));
            break;
        case 63:
            Submit("CatWelcome","CatWelcome");
            Test.TestTrue(TEXT("Reply is immediate and resolves only this event"),S.Hour==6 && S.ActiveEvent.IsNone());
            P->Back();
            break;
        case 64: if (!Turn("Desk",DeskArrow.Y)) return true; break;
        case 65: if (!Hit(K::Board)) return true; break;
        case 66:
        case 67:
        {
            if (!Test.TestTrue(TEXT("Visible desk board with two live cases"),P->ActiveZone=="Desk" &&
                P->Screen==K::Board && S.CaseScenes.Contains("Station") && S.CaseScenes.Contains("Plant"))) return true;
            const auto Root=View->GetCachedWidget().ToSharedRef();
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
        if (P->IsHourTransitionActive())
        {
            TrackedHour=S.Hour;
            TrackedCommit=S.CommitNo;
            bSawBlank=bSawTime=bHeardEvent=false;
            const auto& Clock=P->GetHourTransition();
            Test.TestTrue(TEXT("The hour starts without time or sound"),Clock.Hour==TrackedHour &&
                Clock.TimeOpacity()==0.f && !Clock.bSoundTriggered);
            if (S.Hour==1)
                Test.TestTrue(TEXT("A broadcast counts even without pending choices"),S.ActiveEvent.IsNone() && Clock.bHasEvent);
            if (!S.ActiveEvent.IsNone()) Test.TestTrue(TEXT("A new choice has an event cue"),Clock.bHasEvent);
            if (S.bEnded) Test.TestFalse(TEXT("A shift ending without a new event is silent"),Clock.bHasEvent);

            const auto Screen=P->Screen;
            P->Confirm();
            P->Submit(P->Session->MakeRequest("Wait",NAME_None,NAME_None));
            P->OpenStation(K::Pause);
            P->TurnRoom(-1);
            Test.TestTrue(TEXT("Confirmation, repeat actions and navigation stay locked behind the clock"),
                !P->bConfirm && P->Screen==Screen && !P->IsRoomTurnVisible() && S.CommitNo==TrackedCommit);
        }
        return false;
    }
private:
    bool ObserveHour(AOfficeController* P)
    {
        if (!Test.TestTrue(TEXT("Hour transition has a bounded duration"),P && P->Session &&
            View.IsValid() && View->GetCachedWidget() && FPlatformTime::Seconds()<Next+15.)) return false;
        const auto& S=P->Session->Read();
        if (!Test.TestTrue(TEXT("Showing time does not commit twice"),S.Hour==TrackedHour && S.CommitNo==TrackedCommit)) return false;
        if (!P->IsHourTransitionActive())
        {
            TrackedHour=INDEX_NONE;
            return Test.TestTrue(TEXT("The time and event cue finished before input resumed"),
                bSawTime && bHeardEvent==bExpectSound);
        }
        const auto& Clock=P->GetHourTransition();
        const bool bBlack=Clock.BlackOpacity()>=.999f;
        if (bBlack && Clock.TimeOpacity()==0.f) bSawBlank=true;
        if (Clock.bSoundTriggered && !bHeardEvent)
        {
            if (!Test.TestTrue(TEXT("Only a new event sounds, after the hour is legible on black"),
                bSawTime && Clock.bHasEvent && bBlack)) return false;
            bHeardEvent=true;
        }
        if (!bSawTime && bBlack && Clock.TimeOpacity()>=.999f)
        {
            const FString Title=FString::Printf(TEXT("%02d:00"),TrackedHour);
            if (!Test.TestTrue(TEXT("Full black precedes the new hour in the live HUD"),bSawBlank &&
                FindCaseText(View->GetCachedWidget().ToSharedRef(),Title).IsValid() && VisibleTurnArrows(View.Get())==0)) return false;
            bSawTime=true;
            bExpectSound=Clock.bHasEvent;
            if (!S.bFullDay && TrackedHour==2) Shot(TEXT("RoomHour.png"));
            if (!S.bFullDay && TrackedHour==3) Shot(TEXT("RoomHourEvent.png"));
        }
        return true;
    }

    bool WatchTurn(AOfficeController* P,int32 Sign)
    {
        if (!Test.TestNotNull(TEXT("Start turning from a camera"),P->GetViewTarget())) return false;
        TurnSign=Sign;
        LastYaw=P->GetViewTarget()->GetActorRotation().Yaw;
        TurnDegrees=0;
        return true;
    }

    bool ObserveTurn(AOfficeController* P)
    {
        const auto* Camera=P ? P->GetViewTarget() : nullptr;
        if (!Test.TestNotNull(TEXT("A camera is active throughout the turn"),Camera)) return false;
        // Accumulate wrapped deltas so both -180 and +180 are valid endpoint representations.
        const double Yaw=Camera->GetActorRotation().Yaw;
        const double Delta=TurnSign*FRotator::NormalizeAxis(Yaw-LastYaw);
        LastYaw=Yaw;
        if (!Test.TestTrue(TEXT("Turn follows the arrow without reversing"),Delta>=-.01 && Delta<90.)) return false;
        const double Previous=TurnDegrees;
        TurnDegrees+=Delta;
        if (Previous<70 && TurnDegrees>=70)
        {
            UE_LOG(LogTemp,Display,TEXT("ROOM_TURN %s -> %s mid yaw=%.1f"),TurnSign<0 ? TEXT("left") : TEXT("right"),
                *P->ActiveZone.ToString(),Yaw);
            if (Step==3) Shot(TEXT("RoomTurnMid.png"));
            P->OpenStation(EDeskStation::Pause);
            if (!Test.TestTrue(TEXT("Pause cannot open mid-turn"),P->Screen==EDeskStation::Desk)) return false;
            P->Back();
            if (!Test.TestTrue(TEXT("Back and arrow inputs stay locked mid-turn"),
                P->Screen==EDeskStation::Desk && !P->IsRoomTurnVisible() &&
                P->ActiveZone==(TurnSign<0 ? "Door" : "Desk") && VisibleTurnArrows(View.Get())==0)) return false;
        }
        if (P->IsRoomTurnVisible())
        {
            const FName Destination=TurnSign<0 ? TEXT("OfficeZone.Door") : TEXT("OfficeSeat");
            TurnSign=0;
            return Test.TestTrue(TEXT("Input returns on the intended fixed camera after a half turn"),
                Camera->ActorHasTag(Destination) && FMath::IsNearlyEqual(TurnDegrees,180.,.1));
        }
        return Test.TestTrue(TEXT("Default turn cannot leave input locked"),FPlatformTime::Seconds()<Next+1.);
    }

    FAutomationTestBase& Test;
    const FName Lead=FCaseFiles::LeadId("Plant",0);
    FName Person,Spy;
    TWeakObjectPtr<AOfficeController> Owner;
    TWeakObjectPtr<UUserWidget> View;
    int32 Step = 0;
    int32 ArrowProbe = 0;
    int32 TurnSign = 0;
    int32 TrackedHour = INDEX_NONE;
    int32 TrackedCommit = 0;
    bool bSawBlank = false;
    bool bSawTime = false;
    bool bExpectSound = false;
    bool bHeardEvent = false;
    double LastYaw = 0;
    double TurnDegrees = 0;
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
        const auto* Mode = World->GetAuthGameMode<AOfficeMode>();
        TestTrue(TEXT("The sample room has a non-looping event sound"),
            Mode && Mode->HourCue && !Mode->HourCue->IsLooping());
        TArray<UUserWidget*> Views;
        UWidgetBlueprintLibrary::GetAllWidgetsOfClass(P,Views,UOfficeView::StaticClass());
        if (!TestTrue(TEXT("One active room interface"),Views.Num()==1)) return false;
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<OfficePlay::FRoomWalk>(*this,P,Views[0]));
        return true;
    }
    AddError(TEXT("No room game world"));
    return false;
}
#endif
