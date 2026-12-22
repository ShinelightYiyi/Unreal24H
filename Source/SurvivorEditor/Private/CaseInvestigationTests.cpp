#include "AuthoringDraft.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Model/ShiftModel.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAuthoringCaseInvestigationTest, "Survivor.Authoring.CaseInvestigation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAuthoringCaseInvestigationTest::RunTest(const FString&)
{
    auto* Source=LoadObject<UShiftSettings>(nullptr,TEXT("/Game/Survivor/Data/DA_GameSettings.DA_GameSettings"));
    FAuthoringDraft Draft;
    FString Error;
    if (!TestTrue(TEXT("Detached demo"),Draft.Load(Source,Error) && !Source->CaseRules.Scenes.IsEmpty())) return false;
    const int32 OriginalInterval=Source->CaseRules.Scenes[0].LeadInterval;
    Draft.Edit([](UShiftSettings& D){
        // Force immediate distribution to isolate evidence and reporting from time gates.
        auto& Rule=D.CaseRules.Scenes[0];
        Rule.Appearances.Reset();
        Rule.LeadInterval=0;
        Rule.SuspectPercent=0;
        D.Initial.Sanity=60;
        D.Initial.Trust=50;
        D.LowTrust=60;
        D.MatchSanity=15;
        for (FName Id:D.Events->GetRowNames())
            D.Events->FindRow<FDeskEventRow>(Id,TEXT("Case"))->Chance=0;
    });
    if (!TestTrue(TEXT("Valid investigation configuration"),Draft.Validate().IsEmpty())) return false;
    auto Exercise=[&](bool bSpy){
        FShiftModel Model;
        Model.Data=Draft.Get();
        const auto& S=Model.View();
        auto Request=[&](FName Action,FName Subject=NAME_None,FName Evidence=NAME_None){
            return FDeskRequest{Action,Subject,Evidence,S.Revision,S.RunId};
        };
        auto Do=[&](FName Action,FName Subject=NAME_None,FName Evidence=NAME_None){
            const auto Result=Model.Execute(Request(Action,Subject,Evidence));
            return TestTrue(FString::Printf(TEXT("%s %s %s  %s"),*Action.ToString(),*Subject.ToString(),
                *Evidence.ToString(),*Result.Reason),Result.bAccepted);
        };
        if (!TestTrue(TEXT("Seeded opening"),Model.Start(EShiftMemory::Worker,240011).bAccepted) || !Do("OpenBag")) return false;
        const auto& Scene=Model.Run.CasePlan.Scenes[0];
        const auto* Suspect=Scene.People.FindByPredicate([bSpy](const auto& P){return P.bSpy==bSpy;});
        if (!TestTrue(TEXT("Visible generated suspect"),Suspect && S.People.Contains(Suspect->Id))) return false;
        const FName Person=Suspect->Id;
        FName First,Second;
        if (bSpy)
        {
            // Each mandatory observation is an independent source about the spy.
            First=FCaseFiles::LeadId(Scene.Id,0);
            Second=FCaseFiles::LeadId(Scene.Id,1);
            if (!TestTrue(TEXT("Two available generated leads"),Scene.Signature.Num()>=2 &&
                S.CaseEvidence.Contains(First) && S.CaseEvidence.Contains(Second))) return false;
        }
        else
        {
            // Personal evidence can be linked to an innocent subject but never supports an accusation.
            if (!Do("Verify",Person) || !Do("Search",Person)) return false;
            First=FName(*(Person.ToString()+TEXT(".Verify")));
            Second=FName(*(Person.ToString()+TEXT(".Search")));
            if (!TestTrue(TEXT("Independent personal papers delivered together"),
                S.Hour==1 && S.CaseEvidence.Contains(First) && S.CaseEvidence.Contains(Second))) return false;
            const auto* Other=Scene.People.FindByPredicate([](const auto& P){return P.bSpy;});
            const int32 Before=S.Vitals.Sanity;
            if (!Other || !Do("Pin",Other->Id,First)) return false;
            TestTrue(TEXT("No sanity for a mismatch"),S.Pins.IsEmpty() && S.Vitals.Sanity==Before);
        }
        const int32 Before=S.Vitals.Sanity;
        if (!Do("Pin",Person,First)) return false;
        TestTrue(TEXT("Matching even an alibi restores sanity"),S.Pinned(Person,First) && S.Vitals.Sanity==Before+15);
        if (!Do("Pin",Person,First) || !Do("Pin",Person,First)) return false;
        TestTrue(TEXT("No duplicate source or recurring reward"),S.Pins.Num()==1 && S.Vitals.Sanity==Before+15 &&
            !Model.Preview(Request("Report",Person)).Allowed());
        if (!Do("Pin",Person,Second) || !Do("Test",Person) || !Do("Report",Person)) return false;
        const TCHAR* Assessment=bSpy ? TEXT("两份材料支持指控") : TEXT("材料无法同时印证此人");
        TestTrue(TEXT("Only corroborating material supports the hypothesis"),S.Journal.ContainsByPredicate(
            [Assessment](const FString& Entry){return Entry.Contains(Assessment);}));
        TestTrue(TEXT("Report follows this seed's identity"),S.Reports.Contains(Person) &&
            S.Reports.FindRef(Person)==bSpy && !Model.Preview(Request("Report",Person)).Allowed());
        const FName Reward=Model.Data->RewardItem;
        TestEqual(TEXT("Correct reports alone create parcels"),S.DoorStock.FindRef(Reward),bSpy ? 1 : 0);
        const int32 Stock=S.Stock.FindRef(Reward);
        if (bSpy && !Do("Collect")) return false;
        TestEqual(TEXT("Collection credits once"),S.Stock.FindRef(Reward),Stock+(bSpy?1:0));
        TestFalse(TEXT("No undeserved or duplicate parcel"),Model.Preview(Request("Collect")).Allowed());
        return true;
    };
    if (!Exercise(true) || !Exercise(false)) return false;
    TestEqual(TEXT("Unmodified source"),Source->CaseRules.Scenes[0].LeadInterval,OriginalInterval);
    return true;
}
#endif
