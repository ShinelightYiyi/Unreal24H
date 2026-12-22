#include "AuthoringSimulation.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAuthoringCasePlaybackTest, "Survivor.Authoring.CasePlayback",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAuthoringCasePlaybackTest::RunTest(const FString&)
{
    auto* Source = LoadObject<UShiftSettings>(nullptr, TEXT("/Game/Survivor/Data/DA_GameSettings.DA_GameSettings"));
    if (!TestNotNull(TEXT("Demo settings"), Source) ||
        !TestTrue(TEXT("Valid demo"), Source->CheckRules().IsEmpty())) return false;
    auto* Draft = DuplicateObject<UShiftSettings>(Source, GetTransientPackage());
    Draft->Options = DuplicateObject<UDataTable>(Source->Options, Draft);
    Draft->Events = DuplicateObject<UDataTable>(Source->Events, Draft);
    Draft->Actions = DuplicateObject<UDataTable>(Source->Actions, Draft);
    auto* Paper = Draft->Options->FindRow<FDeskChoiceRow>("TakeSheet", TEXT("Playback"));
    auto* Print = Draft->Events->FindRow<FDeskEventRow>("EVT_PRINT_03", TEXT("Playback"));
    if (!TestNotNull(TEXT("Take paper"), Paper) || !TestNotNull(TEXT("Print event"), Print)) return false;
    auto* Action = Draft->Actions->FindRow<FDeskActionRow>(Paper->Action, TEXT("Playback"));
    if (!TestNotNull(TEXT("Paper action"), Action)) return false;
    Paper->FollowHour = 6;

    using M = EShiftMemory;
    AuthoringSimulation::FPlayback Playback;
    const auto& Frames = Playback.Frames;
    auto Run = [&](M Memory, FName Choice, bool bFullDay = false)
    {
        return AuthoringSimulation::Run(Draft, "EVT_PRINT_03", Choice, Memory, 240011, 80, false, bFullDay, &Playback);
    };
    const auto Log = Run(M::Worker, "TakeSheet");
    TestEqual(TEXT("Playback does not change the simulation"), Log,
        AuthoringSimulation::Run(Draft, "EVT_PRINT_03", "TakeSheet", M::Worker, 240011, 80, false, false));
    if (!TestEqual(TEXT("Opening through closing"), Frames.Num(), 7)) return false;
    for (int32 Hour = 0; Hour <= 6; ++Hour)
    {
        const auto& Frame = Frames[Hour];
        TestEqual(TEXT("One frame per hour"), Frame.Hour, Hour);
        TestEqual(TEXT("Only the last frame closes"), Frame.bEnded, Hour == 6);
        TestTrue(TEXT("Opening bag and initial cards"), Frame.People.Contains("Elena") &&
            Frame.People.Contains("Aaron") && Frame.Evidence.Contains("Ticket"));
        TestTrue(TEXT("Only disclosed plant slots; no station at short shift closing"),
            Frame.Cases.Num()==1 && Frame.CasePeople.Num()==(Hour<2?3:4) &&
            Frame.CasePeople.Contains(FCasePlan::PersonId("Plant",3)) && !Frame.CasePeople.Contains(FCasePlan::PersonId("Station",1)));
        for (const auto& Pair:Frame.CasePeople)
            TestTrue(TEXT("Replay omits truth and future originals"),!Pair.Value.bTarget && Pair.Value.VerifyClue.IsNone());
        for (const auto& Pair:Frame.CaseEvidence)
            TestTrue(TEXT("Opaque replay evidence"),Pair.Value.MatchPersonIds.IsEmpty() && Pair.Value.Supports.IsEmpty());
        TestEqual(TEXT("No hidden person before the roster"), Frame.People.Contains("Rosa"), Hour >= 4);
        TestEqual(TEXT("Printer only visible from arrival"), Frame.Events.Contains("EVT_PRINT_03"), Hour >= 3);
        TestEqual(TEXT("Jam visible when printer triggers"), Frame.Evidence.Contains("Jam"), Hour >= 3);
        TestEqual(TEXT("Delayed brief delivered on time"), Frame.Evidence.Contains("Boots"), Hour >= 4);
        TestEqual(TEXT("Paid branch material delivered on completion"), Frame.Evidence.Contains("Third"), Hour >= 4);
        TestEqual(TEXT("Player sees sanity only after receiving the gauge"), Frame.Sanity.IsSet(), Hour>=4);
        TestFalse(TEXT("Sanity gauge never discloses trust"), Frame.Trust.IsSet());
        TestEqual(TEXT("Scheduled callback hidden until delivered"), Frame.Events.Contains("Union"), Hour >= 6);
        TestFalse(TEXT("Other routes are hidden"), Frame.Events.Contains("Audit") ||
            Frame.Evidence.Contains("Index") || Frame.Evidence.Contains("Roster"));
    }

    Paper->FollowHour = 5;
    Run(M::Worker, "TakeSheet");
    TestTrue(TEXT("Rescheduled callback uses draft time"), Frames.Num() == 7 &&
        !Frames[4].Events.Contains("Union") && Frames[5].Events.Contains("Union"));
    Run(M::Operator, "ReadQueue", true);
    TestTrue(TEXT("Receiver reveals only trust on the other path"), Frames.IsValidIndex(4) &&
        !Frames[3].Trust.IsSet() && Frames[4].Trust.IsSet() && !Frames[4].Sanity.IsSet());
    TestTrue(TEXT("Different route replaces the previous one and reaches 24:00"), Frames.Num() == 25 &&
        Frames[4].Evidence.Contains("Index") && !Frames[5].Events.Contains("Audit") &&
        Frames[6].Events.Contains("Audit") && !Frames.Last().Events.Contains("Union") &&
        !Frames.Last().Evidence.Contains("Third") && Frames.Last().bEnded && Frames.Last().Hour == 24);

    Action->Hours = 0;
    Run(M::Worker, "TakeSheet");
    TestTrue(TEXT("Instant choice updates the current hour without duplicate frames"), Frames.Num() == 7 &&
        Frames[3].Evidence.Contains("Third") && !Frames[3].Evidence.Contains("Boots"));
    Print->Chance = 0;
    Run(M::Worker, "TakeSheet");
    TestTrue(TEXT("Missed event grants no event materials and does not hold the brief"), Frames.Num() == 7 &&
        Frames[3].Evidence.Contains("Boots") && !Frames.Last().Events.Contains("EVT_PRINT_03") &&
        !Frames.Last().Evidence.Contains("Jam") && !Frames.Last().Evidence.Contains("Third"));
    Draft->HourlyCost.Satiety = Draft->Initial.Satiety;
    Run(M::Worker, "TakeSheet");
    TestTrue(TEXT("Death stops before new arrivals"), Frames.Num() == 2 &&
        Frames.Last().bEnded && Frames.Last().Hour == 1 && !Frames.Last().Evidence.Contains("Gate"));
    Run(M::Worker, "MissingChoice");
    TestTrue(TEXT("Rejected requests clear stale frames"), Frames.IsEmpty());
    return true;
}
#endif
