#include "AuthoringController.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAuthoringCaseLinksTest,"Survivor.Authoring.CaseLinks",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAuthoringCaseLinksTest::RunTest(const FString&)
{
    using AuthoringCase::EKind;
    auto* Source=LoadObject<UShiftSettings>(nullptr,FAuthoringController::DefaultPath());
    FAuthoringController C;
    if (!TestTrue(TEXT("Open case"),C.Open(Source))) return false;
    C.FocusCase("Events","EVT_PRINT_03","TakeSheet");
    auto Slice=[&](){return C.CaseSlice(AuthoringCase::Build(*C.Data()));};
    const auto Print=Slice();
    if (!TestTrue(TEXT("Selected event port"),Print.Ports.IsValidIndex(Print.Selected))) return false;
    const auto Take=Print.Ports[Print.Selected];
    TestTrue(TEXT("Default slice includes held brief and event branches"),
        Print.Clues.Contains("Boots") && Print.Clues.Contains("Jam") && Take.Option=="TakeSheet" && Take.Clue=="Third");
    TestTrue(TEXT("Edit branch"),C.SetPort(Take,"Gate") && C.Data()->Choice("TakeSheet")->GrantClue=="Gate");
    TestFalse(TEXT("Stale port rejected"),C.SetPort(Take,"Roster"));
    C.History(false);
    TestTrue(TEXT("Unwire branch"),C.SetPort(Take,NAME_None) && C.Data()->Choice("TakeSheet")->GrantClue.IsNone());
    C.History(false);
    for (auto Port : Print.Ports)
    {
        if (Port.Kind==EKind::Require)
        {
            TestTrue(TEXT("Configure event prerequisite"),C.SetPort(Port,"Third") && !C.Problems().IsEmpty());
            C.History(false);
            TestTrue(TEXT("Earlier prerequisite accepted"),C.SetPort(Port,"Ticket") && C.Problems().IsEmpty());
            C.History(false);
        }
        if (Port.Kind==EKind::Hourly)
        {
            TestTrue(TEXT("Global slot"),C.SetPort(Port,"Ticket") && C.Data()->HourlyClues[2]=="Ticket");
            C.History(false);
        }
        if (Port.Kind==EKind::Grant)
        {
            TestTrue(TEXT("Trigger reward"),C.SetPort(Port,"Duty") && C.Data()->Event("EVT_PRINT_03")->GrantClue=="Duty");
            C.History(false);
        }
    }
    C.FocusCase("Clues","Log17");
    TestTrue(TEXT("Group all K7 materials"),Slice().Clues.Contains("Ticket") && Slice().Clues.Contains("Log23"));
    C.FocusCase("Characters","Aaron");
    for (auto Port : Slice().Ports)
    {
        if (Port.Kind==EKind::Search && Port.Person=="Aaron")
        {
            TestFalse(TEXT("Required search cannot be disconnected"),C.SetPort(Port,NAME_None));
            TestTrue(TEXT("Edit investigation"),C.SetPort(Port,"Gate") && C.Data()->Person("Aaron")->SearchClue=="Gate");
            C.History(false);
        }
    }
    TestTrue(TEXT("Add match"),C.SetRelation("Third","Aaron",EKind::Match,true));
    TestFalse(TEXT("No implicit support"),C.Data()->Clue("Third")->Supports.Contains("Aaron"));
    TestFalse(TEXT("No duplicate relation"),C.SetRelation("Third","Aaron",EKind::Match,true));
    TestTrue(TEXT("Add support"),C.SetRelation("Third","Aaron",EKind::Support,true));
    TestTrue(TEXT("Remove match independently"),C.SetRelation("Third","Aaron",EKind::Match,false) &&
        C.Data()->Clue("Third")->Supports.Contains("Aaron"));
    TestTrue(TEXT("Remove support independently"),C.SetRelation("Third","Aaron",EKind::Support,false));
    TestFalse(TEXT("Read-only paper"),C.SetRelation("Jam","Aaron",EKind::Match,true));
    TestTrue(TEXT("Identity is separate"),C.TogglePersonFlag(true) && C.Data()->Person("Aaron")->bTarget);
    C.History(false);
    TestTrue(TEXT("Reverted edits"),!C.Draft.IsDirty());
    if (!TestTrue(TEXT("Exercise"),C.ExampleEvidence())) return false;
    TestFalse(TEXT("Protect existing content"),C.ExampleEvidence());
    TestTrue(TEXT("Exercise available once"),C.Problems().IsEmpty() && C.Data()->Event("Union")->GrantClue=="PaperMargin");
    TestTrue(TEXT("Player view uses a real run"),C.PlayerPreview() && C.Playback.Frames.Num()==7 &&
        !C.Playback.Frames[4].Evidence.Contains("PaperMargin") && C.Playback.Frames[5].Evidence.Contains("PaperMargin"));
    const auto Elena=C.Coverage("Elena");
    const auto Aaron=C.Coverage("Aaron");
    TestTrue(TEXT("Distinct sources are different from supporting sources"),
        Elena.PairHour==1 && Elena.CorroboratedHour==4 && Aaron.PairHour==INDEX_NONE && Aaron.Observed==1);
    TestFalse(TEXT("Player preview is read-only"),C.SetRelation("Third","Aaron",EKind::Match,true));
    C.History(false);
    TestTrue(TEXT("Undo invalidates frames and restores all three rows"),!C.Draft.IsDirty() &&
        C.Playback.Frames.IsEmpty() && !C.Data()->Clue("PaperMargin") && !Source->Clue("PaperMargin"));
    C.History(true);
    TestTrue(TEXT("Redo exercise"),C.Data()->Clue("PaperMargin") && C.Data()->Choice("TakeSheet")->FollowHour==5);
    return true;
}
#endif
