#include "AuthoringController.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAuthoringCaseLinksTest,"Survivor.Authoring.CaseLinks",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAuthoringCaseLinksTest::RunTest(const FString&)
{
    auto* Source=LoadObject<UShiftSettings>(nullptr,FAuthoringController::DefaultPath());
    FAuthoringController C;
    if (!TestTrue(TEXT("Open generated cases"),C.Open(Source) && C.Data()->CaseRules.Scenes.Num()>=2)) return false;
    auto Scene=[&]() -> const FCaseSceneRule& {return C.Data()->CaseRules.Scenes[0];};
    const int32 Count=Scene().Activities.Num();
    if (!TestTrue(TEXT("Default activity list"),Count>0)) return false;
    const FName OriginalId=Scene().Activities[0].Id;
    TestTrue(TEXT("Invalid references cannot mutate the draft"),
        C.AddActivity(-1)==INDEX_NONE && C.AddActivity(0,Count)==INDEX_NONE && !C.Draft.IsDirty());
    const int32 Copy=C.AddActivity(0,0);
    if (!TestTrue(TEXT("Copy has a fresh ID and preserves the action"),Copy==Count && Scene().Activities.IsValidIndex(Copy) &&
        Scene().Activities[Copy].Id!=OriginalId && Scene().Activities[Copy].Action==Scene().Activities[0].Action)) return false;
    C.RemoveActivity(0,Copy);
    TestTrue(TEXT("Removing copy returns to original rules"),!C.Draft.IsDirty() && C.Problems().IsEmpty());
    C.History(false);
    TestEqual(TEXT("Undo removal"),Scene().Activities.Num(),Count+1);
    C.History(false);
    TestTrue(TEXT("Undo duplication"),!C.Draft.IsDirty());
    C.History(true);
    TestTrue(TEXT("Redo is independent"),Scene().Activities.Num()==Count+1 &&
        Source->CaseRules.Scenes[0].Activities.Num()==Count);
    C.History(false);
    const int32 Fresh=C.AddActivity(0);
    TestTrue(TEXT("New behavior requires prose before applying"),Fresh==Count && !C.Problems().IsEmpty());
    C.History(false);

    C.Edit([](UShiftSettings& D){D.CaseRules.Scenes[0].LeadCount=19;});
    const auto Graph=AuthoringCase::Build(*C.Data(),C.Seed);
    if (!TestTrue(TEXT("Preview extended pool"),Graph.Errors.IsEmpty() && Graph.Plan.Scenes.Num()>=2)) return false;
    const auto& Plan=Graph.Plan.Scenes[0];
    const auto& Ids=Graph.Files.Leads.FindChecked(Plan.Id);
    C.FocusCase(Ids.Last(),Plan.Leads.Last().Person);
    const auto End=C.CaseSlice(Graph,0);
    TestTrue(TEXT("Selected actor and final page"),End.Selected==18 && End.First==16 && End.End==19 &&
        End.Activities.Contains(Plan.Leads.Last().Activity) && End.Related.Contains(End.Selected));
    TestTrue(TEXT("Changing scene does not attach stale selections"),C.CaseSlice(Graph,1).Selected==0 &&
        C.CaseSlice(Graph,1).Related.IsEmpty() && C.CaseSlice(Graph,99).Selected==INDEX_NONE);
    C.History(false);
    TestFalse(TEXT("Read-only graph made no edits"),C.Draft.IsDirty());
    const FName Lead=FCaseFiles::LeadId(Scene().Id,0);
    C.Edit([&](UShiftSettings& D){D.CaseRules.Scenes[0].Gate.RequireClue=Lead;});
    TestFalse(TEXT("A scene cannot require its own locked lead"),C.Problems().IsEmpty());
    C.History(false);
    C.Edit([](UShiftSettings& D){D.Events->FindRow<FDeskEventRow>("EVT_PRINT_03",TEXT("Test"))->LeadScene="Missing";});
    TestFalse(TEXT("Invalid delivery scene"),C.Problems().IsEmpty());
    C.History(false);
    C.Edit([](UShiftSettings& D){D.Options->FindRow<FDeskChoiceRow>("TakeSheet",TEXT("Test"))->LeadScene="Missing";});
    TestFalse(TEXT("Invalid choice reward scene"),C.Problems().IsEmpty());
    C.History(false);
    TestTrue(TEXT("Undo all changes"),!C.Draft.IsDirty() && C.Problems().IsEmpty());
    return true;
}
#endif
