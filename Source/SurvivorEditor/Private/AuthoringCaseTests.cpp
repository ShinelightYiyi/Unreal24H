#include "AuthoringCase.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AuthoringDraft.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAuthoringCaseGraphTest,"Survivor.Authoring.CaseGraph",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAuthoringCaseGraphTest::RunTest(const FString&)
{
    auto* Assets=LoadObject<UShiftSettings>(nullptr,TEXT("/Game/Survivor/Data/DA_GameSettings.DA_GameSettings"));
    FAuthoringDraft Draft;
    FString Error;
    if (!TestTrue(TEXT("Detached cases"),Draft.Load(Assets,Error) && Draft.Get()->CaseRules.Scenes.Num()>=2)) return false;
    auto& D=*Draft.Get();
    constexpr int32 Seed=240011;
    const auto Graph=AuthoringCase::Build(D,Seed);
    if (!TestTrue(TEXT("Same plan as gameplay"),Graph.Errors.IsEmpty() && Graph.Plan.Compatible(D.CaseRules,Seed) &&
        Graph.Reviews.Num()==D.CaseRules.Scenes.Num())) return false;
    for (int32 I=0;I<Graph.Plan.Scenes.Num();++I)
    {
        const auto& Scene=Graph.Plan.Scenes[I];
        const auto& Rule=D.CaseRules.Scenes[I];
        const auto& Review=Graph.Reviews[I];
        const auto& Keys=Graph.Files.Leads.FindChecked(Scene.Id);
        TestTrue(TEXT("All spy traits are discoverable after verifying the pool"),
            Review.bDistinguishable && Review.Covered.Num()==Scene.Signature.Num() && Review.Candidates.Num()==Rule.Spies);
        if (!TestTrue(TEXT("One card per lead"),Keys.Num()==Rule.LeadCount && Scene.Leads.Num()==Keys.Num())) return false;
        for (int32 J=0;J<Keys.Num();++J)
        {
            const auto Key=Keys[J];
            const auto& Entry=Scene.Leads[J];
            const auto& Clue=Graph.Files.Clues.FindChecked(Key);
            const auto* Activity=Rule.Activities.FindByPredicate([&](const auto& A){return A.Id==Entry.Activity;});
            TestTrue(TEXT("Addressable by location and slot"),Key==FCaseFiles::LeadId(Scene.Id,J) &&
                Graph.Files.Locations.FindRef(Key)==Scene.Id && Clue.SourceId==Key);
            TestTrue(TEXT("Generated five-part lead"),Activity && Clue.Label.Contains(Activity->Keyword) &&
                Clue.Body.Contains(FString::Printf(TEXT("%02d:%02d"),Entry.Minute/60,Entry.Minute%60)) &&
                Clue.Body.Contains(Scene.Label) && Clue.Body.Contains(Activity->Place) && Clue.Body.Contains(Activity->Action) &&
                Clue.Body.Contains(Entry.bSuspected?TEXT("疑似"):TEXT("确定")) &&
                Clue.Body.Contains(Entry.bReportedSpy?TEXT("间谍"):TEXT("非间谍")));
            TestEqual(TEXT("Only suspected reports have a correction"),Graph.Files.Corrections.Contains(Key),Entry.bSuspected);
            for (const auto& Person:Scene.People)
            {
                const bool bCanMatch=Person.Traits.Contains(Entry.Trait);
                TestEqual(TEXT("Evidence matches traits"),Clue.MatchPersonIds.Contains(Person.Id),bCanMatch);
                TestEqual(TEXT("Only spy observations are supporting evidence"),Clue.Supports.Contains(Person.Id),
                    bCanMatch && Graph.Files.People.FindChecked(Entry.Person).bTarget);
                TestEqual(TEXT("Solvability reproduces the actual roles"),Review.Candidates.Contains(Person.Id),Person.bSpy);
            }
        }
    }
    auto& Rule=D.CaseRules.Scenes[0];
    const auto Count=Rule.LeadCount;
    Rule.LeadCount=24;
    Rule.LeadInterval=2;
    Rule.SuspectPercent=100;
    Rule.FalsePercent=100;
    const auto Difficult=AuthoringCase::Build(D,Seed);
    if (!TestTrue(TEXT("Overrun is advisory for late optional leads"),Difficult.Errors.IsEmpty() &&
        !Difficult.Warnings.IsEmpty() && Difficult.Reviews.Num()>0)) return false;
    const auto& Check=Difficult.Reviews[0];
    TestTrue(TEXT("Even the most unreliable pool can identify the spies after correction"),
        Check.Pending==Rule.LeadCount && Check.Incorrect>0 && Check.bDistinguishable);
    Rule.Activities.Reset();
    const auto Broken=AuthoringCase::Build(D,Seed);
    TestTrue(TEXT("No stale graph when coverage is lost"),!Broken.Errors.IsEmpty() &&
        Broken.Plan.Scenes.IsEmpty() && Broken.Files.Clues.IsEmpty() && Broken.Reviews.IsEmpty());
    TestTrue(TEXT("Original asset intact"),Assets->CaseRules.Scenes[0].LeadCount==Count &&
        !Assets->CaseRules.Scenes[0].Activities.IsEmpty());
    return true;
}
#endif
