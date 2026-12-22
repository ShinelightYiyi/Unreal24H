#include "Model/ShiftSession.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShiftCommitContract, "Survivor.Model.CommitContract",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FShiftCommitContract::RunTest(const FString&)
{
    auto* Settings = LoadObject<UShiftSettings>(nullptr,TEXT("/Game/Survivor/Data/DA_GameSettings.DA_GameSettings"));
    if (!TestNotNull(TEXT("settings"), Settings)) return false;
    FShiftModel M;
    M.Data = Settings;
    M.Start(EShiftMemory::Worker,240011);
    const auto& S = M.View();
    auto Request = [&](FName Action, FName Subject = NAME_None, FName Evidence = NAME_None)
    {
        return FDeskRequest{Action,Subject,Evidence,S.Revision,S.RunId};
    };

    auto Bag = Request("OpenBag");
    TestTrue(TEXT("preview is repeatable"), M.Preview(Bag).Allowed() && M.Preview(Bag).Allowed() && S.CommitNo == 0 && !S.bBagOpen);
    M.Start(EShiftMemory::Worker,240011);
    Bag.Revision = S.Revision;
    TestFalse(TEXT("matching revision cannot cross run boundaries"), M.Execute(Bag).bAccepted);
    Bag = Request("OpenBag");
    const auto Opened = M.Execute(Bag);
    TestTrue(TEXT("instant command emits ordered facts"),
        Opened.bAccepted && Opened.CommitNo == 1 && Opened.RunId == S.RunId && S.Hour == 0 &&
        Opened.Facts.Num() >= 2 && Opened.Facts[0].Type == EShiftFact::ActionCommitted &&
        Opened.Facts[1].Type == EShiftFact::ClueReceived && Opened.Facts[1].Id == "Case.Plant.Trace.1");
    const auto Duplicate = M.Execute(Bag);
    TestTrue(TEXT("reject without new facts, effects or revision"),
        !Duplicate.bAccepted && Duplicate.Facts.IsEmpty() && !Duplicate.Reason.IsEmpty() &&
        S.CommitNo == 1 && S.Revision == Bag.Revision + 1);

    M.Execute(Request("Verify","Case.Plant.1"));
    if (!TestEqual(TEXT("one pending consultation"),M.Run.Queue.Num(),1)) return false;
    const int32 Id = M.Run.Queue[0].DeliveryId;
    auto Bad = M.Run;
    Bad.Queue[0].Due = 0;
    TestFalse(TEXT("reject expired pending delivery"), M.Compatible(Bad));
    Bad = M.Run;
    Bad.Queue[0].OriginId = "Missing";
    TestFalse(TEXT("reject missing origin"), M.Compatible(Bad));
    Bad = M.Run;
    Bad.Queue.Add(M.Run.Queue[0]);
    TestFalse(TEXT("reject duplicate delivery ID"), M.Compatible(Bad));
    const auto Received = M.Execute(Request("Rest"));
    TestTrue(TEXT("advance once, then settle earlier promises"),
        Received.bAccepted && S.Hour == 1 && S.CommitNo == 3 && Received.Facts.Num() >= 4 &&
        Received.Facts[1].Type == EShiftFact::HourAdvanced && Received.Facts[1].Hour == 1 &&
        Received.Facts[2].Type == EShiftFact::DeliveryArrived && Received.Facts[2].Id == "Verify" &&
        Received.Facts[2].DeliveryId == Id && Received.Facts[2].Subject == "Case.Plant.1" &&
        Received.Facts[3].Type == EShiftFact::ClueReceived && S.PendingConsult.IsEmpty());
    TestTrue(TEXT("Match verified personal record before the blackout"),
        M.Execute(Request("Pin","Case.Plant.1","Case.Plant.1.Verify")).bAccepted && S.Pins.Num()==1);
    // Keep the receipt-order test above the risk threshold even after one hour in darkness.
    M.Execute(Request("Rest"));
    M.Execute(Request("Rest"));
    TestTrue(TEXT("test the guaranteed success path"), S.Vitals.Sanity >= Settings->LowSanity);
    const auto Sheet = M.Execute(Request("TakeSheet","TakeSheet"));
    TArray<int32> Arrivals;
    for (const auto& Fact : Sheet.Facts)
        if (Fact.Type == EShiftFact::DeliveryArrived) Arrivals.Add(Fact.DeliveryId);
    TestTrue(TEXT("action advances one unreleased record without duplicate deliveries"), S.Hour == 4 &&
        Arrivals.Num() == 1 && Arrivals[0] > Id && S.Evidence.Contains("Case.Plant.Trace.6") && M.Compatible(M.Run));
    M.Execute(Request("Wait"));
    const auto Closing = M.Execute(Request("Wait"));
    TestTrue(TEXT("callback at closing, then final fact"), Closing.bAccepted && S.bEnded &&
        Closing.Facts.ContainsByPredicate([](const FShiftFact& F)
        {
            return F.Type == EShiftFact::DeliveryArrived && F.Id == "Union" && F.DeliveryKind == EDeliveryKind::FollowUp;
        }) && Closing.Facts.Last().Type == EShiftFact::ShiftEnded && M.Compatible(M.Run));
    auto* Initial = DuplicateObject<UShiftSettings>(Settings,GetTransientPackage());
    Initial->Events = DuplicateObject<UDataTable>(Settings->Events.Get(),Initial);
    auto* Event = Initial->Events->FindRow<FDeskEventRow>("EVT_PRINT_03",TEXT("opening"));
    if (!TestNotNull(TEXT("opening test row"), Event)) return false;
    Event->Hour = 0;
    Event->RequireClue = NAME_None;
    Event->Chance = 100;
    M.Data = Initial;
    const auto Opening = M.Start(EShiftMemory::Worker,240011);
    TestTrue(TEXT("opening facts without an action"), S.CommitNo == 0 && S.Hour == 0 &&
        S.ActiveEvent == "EVT_PRINT_03" && Opening.Facts.ContainsByPredicate([](const FShiftFact& F)
        { return F.Type == EShiftFact::EventTriggered && F.Id == "EVT_PRINT_03"; }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSessionLifecycle, "Survivor.Model.SessionLifecycle",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSessionLifecycle::RunTest(const FString&)
{
    auto* Settings = LoadObject<UShiftSettings>(nullptr,TEXT("/Game/Survivor/Data/DA_GameSettings.DA_GameSettings"));
    if (!TestNotNull(TEXT("settings"),Settings)) return false;
    const FString Slot = TEXT("OfficeLifecycle_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    if (!TestFalse(TEXT("isolated slot"),UGameplayStatics::DoesSaveGameExist(Slot,0))) return false;
    auto* Session = NewObject<UShiftSession>(NewObject<UGameInstance>());
    Session->OfficeSaveSlot = Slot;
    Session->BindScene(Settings);
    TestFalse(TEXT("reject enum sentinel"),Session->Start(EShiftMemory(3),2411));
    if (!TestTrue(TEXT("new run"),Session->Start(EShiftMemory::None,2411))) return false;
    auto Ask = [&](FName Action){ return Session->MakeRequest(Action, NAME_None, NAME_None); };
    const FGuid RunId = Session->Read().RunId;
    const auto Stale = Ask("OpenBag");
    Session->BindScene(nullptr);
    TestTrue(TEXT("rebind preserves model and invalidates old inputs"), Session->Read().RunId == RunId &&
        !Session->Execute(Stale).bAccepted && Session->Read().CommitNo == 0 && Session->Settings() != nullptr);
    const auto Open = Session->Execute(Ask("OpenBag"));
    TestTrue(TEXT("instant changes saved"), Open.bAccepted && Open.SaveStatus == EShiftSaveStatus::Saved);
    Session->ConsumeCue("FirstDoor");
    Session->ConsumeCue("FirstDoor");
    TestTrue(TEXT("consumption is presentation-only"), Session->Read().CommitNo == 1 && Session->Read().Hour == 0);

    Session->bFailSaveForTest = true;
    const auto Wait = Ask("Wait");
    const auto Result = Session->Execute(Wait);
    TestTrue(TEXT("failed persistence is distinct from rejected command"), Result.bAccepted &&
        Result.SaveStatus == EShiftSaveStatus::Failed && Session->HasUnsavedChanges() && !Session->Issue().IsEmpty());
    TestFalse(TEXT("cannot drop unsaved state"), Session->LeaveToMenu(Settings));
    TestTrue(TEXT("still in memory"), Session->Read().Hour == 1 && Session->Read().CommitNo == 2);
    Session->bFailSaveForTest = false;
    TestTrue(TEXT("retry writes state without executing the command"), Session->RetrySave() && !Session->HasUnsavedChanges() &&
        !Session->Execute(Wait).bAccepted && Session->Read().CommitNo == 2 && Session->Read().Hour == 1);
    TestTrue(TEXT("explicit menu exit"), Session->LeaveToMenu(Settings) && !Session->HasRun() && Session->CanResume());
    TestTrue(TEXT("resume restores complete commit and cue ledger"), Session->Resume() &&
        Session->Read().RunId == RunId && Session->Read().Hour == 1 && Session->Read().CommitNo == 2 &&
        Session->HasConsumedCue("FirstDoor") && Session->Read().bBagOpen);
    const auto PreMenu = Ask("Wait");
    TestTrue(TEXT("repeated resume invalidates stale requests"), Session->LeaveToMenu(Settings) &&
        Session->Resume() && !Session->Execute(PreMenu).bAccepted && Session->Read().Hour == 1);
    Session->Start(EShiftMemory::Worker,240011,true);
    Session->BindScene(Settings);
    TestTrue(TEXT("new sandbox does not inherit cues, rebind retains isolation"),
        !Session->HasConsumedCue("FirstDoor") && Session->Read().RunId != RunId &&
        Session->Execute(Ask("OpenBag")).SaveStatus == EShiftSaveStatus::Sandbox);
    Session->LeaveToMenu(Settings);
    TestTrue(TEXT("sandbox leaves slot untouched"), Session->Resume() && Session->Read().RunId == RunId &&
        Session->HasConsumedCue("FirstDoor") && Session->Read().Hour == 1);
    const FString Latest = Session->SlotFor(Session->SaveSerial);
    TestTrue(TEXT("simulate loss of newest slot"),UGameplayStatics::DeleteGameInSlot(Latest,0));
    TestTrue(TEXT("older complete save remains loadable"),Session->LeaveToMenu(Settings) &&
        Session->Resume() && Session->Read().Hour == 0 && Session->HasConsumedCue("FirstDoor"));
    Session->Model.Archive.Completed = 3;
    Session->ConsumeCue("Replacement");
    auto* Different = DuplicateObject<UShiftSettings>(Settings,GetTransientPackage());
    ++Different->RulesVersion;
    TestTrue(TEXT("rule mismatch preserves compatible history only"),Session->LeaveToMenu(Different) &&
        !Session->CanResume() && Session->History().Completed == 3 && !Session->HasRun());
    TestTrue(TEXT("remove isolated slot"),UGameplayStatics::DeleteGameInSlot(Slot,0));
    TestTrue(TEXT("remove isolated backup"),UGameplayStatics::DeleteGameInSlot(Slot + TEXT("_B"),0));
    return true;
}
#endif
