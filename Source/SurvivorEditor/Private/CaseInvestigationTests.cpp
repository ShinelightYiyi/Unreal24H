#include "AuthoringDraft.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Model/ShiftModel.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAuthoringCaseInvestigationTest, "Survivor.Authoring.CaseInvestigation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAuthoringCaseInvestigationTest::RunTest(const FString&)
{
    auto* Source = LoadObject<UShiftSettings>(nullptr, TEXT("/Game/Survivor/Data/DA_GameSettings.DA_GameSettings"));
    FAuthoringDraft Draft;
    FString Error;
    if (!TestTrue(TEXT("Load a detached case"), Draft.Load(Source, Error)) ||
        !TestNotNull(TEXT("Printer event"), Source->Event("EVT_PRINT_03")) ||
        !TestNotNull(TEXT("Take paper option"), Source->Choice("TakeSheet")) ||
        !TestNotNull(TEXT("Original paper"), Source->Clue("Third")) ||
        !TestNotNull(TEXT("Bag evidence"), Source->Clue("Ticket")) ||
        !TestNotNull(TEXT("First suspect"), Source->Person("Elena")) ||
        !TestNotNull(TEXT("Second suspect"), Source->Person("Aaron"))) return false;

    const FName Margin("CaseTestMargin");
    const FName OriginalGrant = Source->Choice("TakeSheet")->GrantClue;
    const int32 OriginalHour = Source->Event("EVT_PRINT_03")->Hour;
    const bool bOriginalTarget = Source->Person("Elena")->bTarget;
    if (!TestNull(TEXT("New ID available"), Source->Clue(Margin))) return false;
    Draft.Edit([&](UShiftSettings& D)
    {
        FCaseClueRow Paper = *D.Clue("Third");
        Paper.Label = TEXT("纸边压痕");
        Paper.SourceId = D.Clue("Ticket")->SourceId;
        Paper.bCanPin = true;
        Paper.MatchPersonIds = { "Elena" };
        Paper.Supports.Reset();
        D.Clues->AddRow(Margin, Paper);
        D.Characters->FindRow<FPersonRow>("Elena", TEXT("Case"))->bTarget = true;
        D.Options->FindRow<FDeskChoiceRow>("TakeSheet", TEXT("Case"))->GrantClue = Margin;
        // Resolve the new branch and the 01:00 Gate brief before the first possible blackout.
        D.Events->FindRow<FDeskEventRow>("EVT_PRINT_03", TEXT("Case"))->Hour = 0;
        D.Initial.Sanity = 60;
        D.Initial.Trust = 29;
        D.LowTrust = 30;
        D.MatchSanity = 15;
    });

    auto Exercise = [&](bool bCorroborated, bool bCorrect)
    {
        if (!TestTrue(TEXT("Case passes runtime validation"), Draft.Validate().IsEmpty())) return false;
        FShiftModel Model;
        Model.Data = Draft.Get();
        const auto& S = Model.View();
        auto Request = [&](FName Action, FName Subject = NAME_None, FName Evidence = NAME_None)
        {
            return FDeskRequest{ Action, Subject, Evidence, S.Revision, S.RunId };
        };
        auto Do = [&](FName Action, FName Subject = NAME_None, FName Evidence = NAME_None)
        {
            const auto Result = Model.Execute(Request(Action, Subject, Evidence));
            return TestTrue(FString::Printf(TEXT("%s %s %s  %s"), *Action.ToString(), *Subject.ToString(),
                *Evidence.ToString(), *Result.Reason), Result.bAccepted);
        };
        if (!TestTrue(TEXT("Re-timed printer is active on arrival"), Model.Start(EShiftMemory::Worker, 240011).bAccepted &&
            S.ActiveEvent == "EVT_PRINT_03") || !Do("OpenBag") || !Do("TakeSheet", "TakeSheet")) return false;
        TestTrue(TEXT("Choice delivers the replacement clue alongside the regular brief"), S.Hour == 1 &&
            S.Evidence.Contains(Margin) && S.Evidence.Contains("Gate") && !S.Evidence.Contains("Third"));

        const int32 Before = S.Vitals.Sanity;
        if (!Do("Pin", "Aaron", Margin)) return false;
        TestTrue(TEXT("Wrong person neither pins nor earns sanity"), S.Pins.IsEmpty() && S.Vitals.Sanity == Before);
        if (!Do("Pin", "Elena", Margin)) return false;
        TestTrue(TEXT("First match restores 15 even for an alibi"), S.Pinned("Elena", Margin) && S.Vitals.Sanity == Before + 15);
        if (!Do("Pin", "Elena", Margin)) return false;
        TestFalse(TEXT("Unpin removes the link"), S.Pinned("Elena", Margin));
        if (!Do("Pin", "Elena", Margin)) return false;
        TestTrue(TEXT("Re-pin never pays twice"), S.Pinned("Elena", Margin) && S.Vitals.Sanity == Before + 15);

        if (!Do("Pin", "Elena", "Ticket")) return false;
        TestTrue(TEXT("Two papers from one source do not meet low-trust reporting requirements"),
            S.Pins.Num() == 2 && !Model.Preview(Request("Report", "Elena")).Allowed());
        if (!Do("Pin", "Elena", "Ticket") || !Do("Pin", "Elena", "Gate")) return false;
        TestTrue(TEXT("Independent second source permits a report regardless of corroboration"),
            S.Pins.Num() == 2 && Model.Preview(Request("Report", "Elena")).Allowed());

        const FName Reward = Model.Data->RewardItem;
        const int32 Stock = S.Stock.FindRef(Reward);
        if (!Do("Test", "Elena") || !Do("Report", "Elena")) return false;
        const TCHAR* Assessment = bCorroborated ? TEXT("两份材料支持指控") : TEXT("材料无法同时印证此人");
        TestTrue(TEXT("Hypothesis uses supporting sources only"), S.Journal.ContainsByPredicate(
            [Assessment](const FString& Entry) { return Entry.Contains(Assessment); }));
        TestTrue(TEXT("Report follows the configured identity"), S.Reports.Contains("Elena") &&
            S.Reports.FindRef("Elena") == bCorrect);
        TestEqual(TEXT("Delivery does not credit inventory"), S.Stock.FindRef(Reward), Stock);
        TestEqual(TEXT("Only correct reports dispatch a parcel"), S.DoorStock.FindRef(Reward), bCorrect ? 1 : 0);
        if (bCorrect && !Do("Collect")) return false;
        TestEqual(TEXT("Door pickup credits exactly one reward"), S.Stock.FindRef(Reward), Stock + (bCorrect ? 1 : 0));
        TestFalse(TEXT("No duplicate or undeserved pickup"), Model.Preview(Request("Collect")).Allowed());
        return true;
    };

    if (!Exercise(false, true)) return false;
    Draft.Edit([&](UShiftSettings& D)
    {
        D.Clues->FindRow<FCaseClueRow>(Margin, TEXT("Case"))->Supports.Add("Elena");
    });
    if (!Exercise(true, true)) return false;
    Draft.Edit([](UShiftSettings& D)
    {
        D.Characters->FindRow<FPersonRow>("Elena", TEXT("Case"))->bTarget = false;
        D.Characters->FindRow<FPersonRow>("Aaron", TEXT("Case"))->bTarget = true;
    });
    if (!Exercise(true, false)) return false;
    TestTrue(TEXT("Original assets untouched"), !Source->Clue(Margin) && Source->Event("EVT_PRINT_03")->Hour == OriginalHour &&
        Source->Choice("TakeSheet")->GrantClue == OriginalGrant && Source->Person("Elena")->bTarget == bOriginalTarget);
    return true;
}
#endif
