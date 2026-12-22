#include "AuthoringSimulation.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AuthoringCase.h"
#include "AuthoringDraft.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAuthoringCasePlaybackTest,"Survivor.Authoring.CasePlayback",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAuthoringCasePlaybackTest::RunTest(const FString&)
{
    auto* Source=LoadObject<UShiftSettings>(nullptr,TEXT("/Game/Survivor/Data/DA_GameSettings.DA_GameSettings"));
    FAuthoringDraft Detached;
    FString Error;
    if (!TestTrue(TEXT("Default draft"),Detached.Load(Source,Error) && Source->CaseRules.Scenes.Num()==2)) return false;
    auto* Draft=Detached.Get();
    auto* Paper=Draft->Options->FindRow<FDeskChoiceRow>("TakeSheet",TEXT("Playback"));
    auto* Print=Draft->Events->FindRow<FDeskEventRow>("EVT_PRINT_03",TEXT("Playback"));
    if (!TestNotNull(TEXT("Take paper"),Paper) || !TestNotNull(TEXT("Printer"),Print)) return false;
    auto* Action=Draft->Actions->FindRow<FDeskActionRow>(Paper->Action,TEXT("Playback"));
    if (!TestNotNull(TEXT("Paper action"),Action)) return false;
    // Test the selected branch in isolation. Natural deliveries remain hourly.
    for (FName Id:Draft->Events->GetRowNames())
        Draft->Events->FindRow<FDeskEventRow>(Id,TEXT("Playback"))->LeadScene=NAME_None;
    Paper->FollowHour=6;
    Paper->LeadScene="Plant";
    auto& Rule=Draft->CaseRules.Scenes[0];
    Rule.SuspectPercent=100;
    Rule.FalsePercent=100;
    Rule.LeadInterval=1;
    constexpr int32 Seed=240011;
    const auto Graph=AuthoringCase::Build(*Draft,Seed);
    if (!TestTrue(TEXT("Valid demo with verified and false leads"),Draft->CheckRules().IsEmpty() &&
        Graph.Errors.IsEmpty() && Rule.Id=="Plant" && Rule.LeadCount>=6)) return false;
    const auto& Ids=Graph.Files.Leads.FindChecked(Rule.Id);

    using M=EShiftMemory;
    AuthoringSimulation::FPlayback Playback;
    const auto& Frames=Playback.Frames;
    auto Run=[&](M Memory,FName Choice,bool bFullDay=false){
        return AuthoringSimulation::Run(Draft,"EVT_PRINT_03",Choice,Memory,Seed,80,false,bFullDay,&Playback);
    };
    const auto Log=Run(M::Worker,"TakeSheet");
    TestEqual(TEXT("Playback does not change the simulation"),Log,
        AuthoringSimulation::Run(Draft,"EVT_PRINT_03","TakeSheet",M::Worker,Seed,80,false,false));
    if (!TestEqual(TEXT("Opening through closing"),Frames.Num(),7)) return false;
    for (int32 Hour=0;Hour<=6;++Hour)
    {
        const auto& Frame=Frames[Hour];
        TestEqual(TEXT("One frame per hour"),Frame.Hour,Hour);
        TestEqual(TEXT("Only the last frame closes"),Frame.bEnded,Hour==6);
        TestTrue(TEXT("Only disclosed plant slots, no station at short shift closing"),
            Frame.Cases.Num()==1 && Frame.CasePeople.Num()==FMath::Min(4,Hour+2) &&
            !Frame.CasePeople.Contains(FCasePlan::PersonId("Station",1)));
        for (const auto& Pair:Frame.CasePeople)
            TestTrue(TEXT("Replay omits truth and future originals"),!Pair.Value.bTarget && Pair.Value.VerifyClue.IsNone());
        for (const auto& Pair:Frame.CaseEvidence)
            TestTrue(TEXT("No matching answers in playback"),Pair.Value.MatchPersonIds.IsEmpty() && Pair.Value.Supports.IsEmpty());
        TestEqual(TEXT("No duplicate early delivery at normal due time"),Frame.Evidence.Num(),Frame.CaseEvidence.Num());
        TestEqual(TEXT("Printer visible on arrival"),Frame.Events.Contains("EVT_PRINT_03"),Hour>=3);
        TestEqual(TEXT("Only paid choice accelerates sixth record"),Frame.Evidence.Contains(Ids[5]),Hour>=4);
        TestEqual(TEXT("Gauge only after branch succeeds"),Frame.Sanity.IsSet(),Hour>=4);
        TestFalse(TEXT("Gauge never discloses trust"),Frame.Trust.IsSet());
        TestEqual(TEXT("Callback hidden until delivered"),Frame.Events.Contains("Union"),Hour>=6);
        TestFalse(TEXT("Other route hidden"),Frame.Events.Contains("Audit"));
    }
    auto VerifyAt=[&](int32 Lead,int32 Due){
        const auto* Before=Frames[Due-1].CaseEvidence.Find(Ids[Lead]);
        const auto* After=Frames[Due].CaseEvidence.Find(Ids[Lead]);
        return Before && After && Before->bNeedsVerification && !Before->bCanPin &&
            Before->Body==Graph.Files.Clues.FindChecked(Ids[Lead]).Body &&
            !After->bNeedsVerification && After->bCanPin && After->Body==Graph.Files.Corrections.FindRef(Ids[Lead]);
    };
    TestTrue(TEXT("First suspicion remains unverified until reply"),VerifyAt(0,1));
    TestTrue(TEXT("Paid branch leaves fourth report pending for another hour"),VerifyAt(3,5));
    Paper->FollowHour=5;
    Run(M::Worker,"TakeSheet");
    TestTrue(TEXT("Rescheduled callback uses draft time"),Frames.Num()==7 &&
        !Frames[4].Events.Contains("Union") && Frames[5].Events.Contains("Union"));
    Run(M::Operator,"ReadQueue",true);
    TestTrue(TEXT("Receiver reveals only trust on the other path"),Frames.IsValidIndex(4) &&
        !Frames[3].Trust.IsSet() && Frames[4].Trust.IsSet() && !Frames[4].Sanity.IsSet());
    TestTrue(TEXT("Full route discloses second location and replaces old frames"),Frames.Num()==25 &&
        Frames[6].Cases.Num()==2 && !Frames[5].Events.Contains("Audit") && Frames[6].Events.Contains("Audit") &&
        !Frames.Last().Events.Contains("Union") && Frames.Last().bEnded && Frames.Last().Hour==24);

    Action->Hours=0;
    Run(M::Worker,"TakeSheet");
    TestTrue(TEXT("Instant branch delivers the next slot in the same frame"),Frames.Num()==7 &&
        Frames[3].Evidence.Contains(Ids[4]) && !Frames[3].Evidence.Contains(Ids[5]) && VerifyAt(3,4));
    Print->Chance=0;
    Run(M::Worker,"TakeSheet");
    TestTrue(TEXT("Missed event allows only natural releases"),Frames.Num()==7 &&
        !Frames[3].Evidence.Contains(Ids[4]) && Frames[4].Evidence.Contains(Ids[4]) &&
        !Frames.Last().Events.Contains("EVT_PRINT_03") && !Frames.Last().Events.Contains("Union"));
    Draft->HourlyCost.Satiety=Draft->Initial.Satiety;
    Run(M::Worker,"TakeSheet");
    TestTrue(TEXT("Death stops before new arrivals"),Frames.Num()==2 && Frames.Last().bEnded &&
        Frames.Last().Hour==1 && !Frames.Last().Evidence.Contains(Ids[1]));
    Run(M::Worker,"MissingChoice");
    TestTrue(TEXT("Rejected request clears stale frames"),Frames.IsEmpty());
    return true;
}
#endif
