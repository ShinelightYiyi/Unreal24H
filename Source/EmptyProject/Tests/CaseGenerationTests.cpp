#include "Model/CasePlan.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace
{
FCaseRules CaseGenerationFixture()
{
    FCaseRules Rules;
    for (int32 I=0; I<10; ++I) Rules.Names.Add(FString::Printf(TEXT("Witness %d"),I));
    auto Trait=[&](FName Id,FName Group,int32 Limit=0) -> FCaseTrait&
    {
        auto& T=Rules.Traits.AddDefaulted_GetRef();
        T.Id=Id;
        T.Group=Group;
        T.Label=Id.ToString();
        T.Limit=Limit;
        return T;
    };
    Trait("Night","Shift");
    Trait("Day","Shift");
    Trait("Car","Travel",3);
    Trait("Walk","Travel");
    Trait("Tech","Job");
    Trait("Guard","Job").Excludes={"Car"};
    Trait("Badge","Pass",2).Requires={"Tech"};
    Trait("Visitor","Pass");
    for (FName Id : TArray<FName>{"Plant","Station"})
    {
        auto& S=Rules.Scenes.AddDefaulted_GetRef();
        S.Id=Id;
        S.Label=Id.ToString();
        S.People=Id=="Plant" ? 6 : 4;
        S.Spies=2;
        S.TraitCount=4;
        for (const auto& T:Rules.Traits)
        {
            S.Allowed.Add(T.Id);
            auto& A=S.Activities.AddDefaulted_GetRef();
            A.Id=T.Id;
            A.Place=TEXT("Lobby");
            A.Keyword=T.Label;
            A.Action=TEXT("Used ")+T.Label;
            A.Trait=T.Id;
        }
        S.Fixed={"Night"};
        S.Pool={"Car","Badge"};
        S.RandomCount=1;
    }
    Rules.Scenes[1].Gate.RequireSolved="Plant";
    Rules.Scenes[1].Appearances.AddDefaulted_GetRef().Gate.Hour=15;
    return Rules;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCaseGenerationTest,"Survivor.Model.CaseGeneration",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FCaseGenerationTest::RunTest(const FString&)
{
    const auto Rules=CaseGenerationFixture();
    TSet<FName> Draws;
    TSet<FString> Names;
    TSet<FName> SpySlots;
    TSet<int32> IncidentTimes;
    bool bCertain=false,bSuspect=false,bFalse=false;
    FCasePlan Plan;
    TArray<FString> Errors;
    for (int32 Seed=0; Seed<64; ++Seed)
    {
        if (!TestTrue(TEXT("Every seed has a repeatable cast, including the locked station"),
            FCasePlan::Build(Rules,Seed,Plan,Errors) && Errors.IsEmpty() && Plan.Scenes.Num()==2 &&
            Plan.Compatible(Rules,Seed))) return false;
        TSet<FString> UsedNames;
        for (int32 I=0; I<2; ++I)
        {
            const auto& Scene=Plan.Scenes[I];
            const auto& Rule=Rules.Scenes[I];
            if (!TestTrue(TEXT("Fixed plus random signature"),Scene.Id==Rule.Id && Scene.People.Num()==Rule.People &&
                Scene.Signature.Num()==2 && Scene.Signature[0]=="Night" && Rule.Pool.Contains(Scene.Signature[1]))) return false;
            Draws.Add(Scene.Signature[1]);
            int32 Spies=0, Cars=0, Badges=0;
            for (int32 J=0; J<Scene.People.Num(); ++J)
            {
                const auto& Person=Scene.People[J];
                const auto& Tags=Person.Traits;
                const bool Match=Tags.Contains("Night") && Tags.Contains(Scene.Signature[1]);
                TestTrue(TEXT("Stable slot IDs and unique names"),
                    Person.Id==FName(*FString::Printf(TEXT("Case.%s.%d"),*Scene.Id.ToString(),J+1)) &&
                    Rules.Names.Contains(Person.Label) && !UsedNames.Contains(Person.Label));
                UsedNames.Add(Person.Label);
                TestTrue(TEXT("One value per group, prerequisites, exclusions, no false positives"),
                    Tags.Num()==4 && Tags.Contains("Night")!=Tags.Contains("Day") &&
                    Tags.Contains("Car")!=Tags.Contains("Walk") && Tags.Contains("Tech")!=Tags.Contains("Guard") &&
                    Tags.Contains("Badge")!=Tags.Contains("Visitor") && (!Tags.Contains("Badge") || Tags.Contains("Tech")) &&
                    !(Tags.Contains("Guard") && Tags.Contains("Car")) && Person.bSpy==Match);
                Spies+=Person.bSpy;
                Cars+=Tags.Contains("Car");
                Badges+=Tags.Contains("Badge");
                if (!I && Person.bSpy) SpySlots.Add(Person.Id);
            }
            TestTrue(TEXT("Limits are per scene, shared traits allowed"),Spies==Rule.Spies && Cars<=3 && Badges<=2);
            if (!TestEqual(TEXT("A full pool is prepared even for a locked case"),Scene.Leads.Num(),Rule.LeadCount)) return false;
            TSet<int32> Minutes;
            bool bCivilian=false;
            for (int32 L=0; L<Scene.Leads.Num(); ++L)
            {
                const auto& Lead=Scene.Leads[L];
                const auto* Actor=Scene.People.FindByPredicate([&](const auto& P){return P.Id==Lead.Person;});
                const auto* Activity=Rule.Activities.FindByPredicate([&](const auto& A){return A.Id==Lead.Activity;});
                if (!TestTrue(TEXT("Activities belong to the scene and actor"),Actor && Activity &&
                    Lead.Trait==Activity->Trait && Actor->Traits.Contains(Lead.Trait) &&
                    (!Actor->bSpy || Scene.Signature.Contains(Lead.Trait)))) return false;
                TestTrue(TEXT("Only suspected claims can be false"),(Lead.bTrue || Lead.bSuspected) &&
                    (Lead.bReportedSpy==Actor->bSpy)==Lead.bTrue);
                TestTrue(TEXT("Distinct valid incident minutes"),FMath::IsWithinInclusive(Lead.Minute,0,1439) &&
                    !Minutes.Contains(Lead.Minute));
                Minutes.Add(Lead.Minute);
                if (!L) IncidentTimes.Add(Lead.Minute);
                if (Scene.Signature.IsValidIndex(L))
                    TestTrue(TEXT("All required traits can be recovered by verification"),
                        Actor->bSpy && Lead.Trait==Scene.Signature[L]);
                bCivilian|=!Actor->bSpy;
                bCertain|=!Lead.bSuspected;
                bSuspect|=Lead.bSuspected;
                bFalse|=!Lead.bTrue;
            }
            TestTrue(TEXT("Use an available civilian record when space allows"),bCivilian);
        }
        Names.Add(Plan.Scenes[0].People[0].Label);
    }
    TestTrue(TEXT("Different seeds vary names, spy positions and signatures"),Names.Num()>1 && SpySlots.Num()>2 && Draws.Num()==2);
    TestTrue(TEXT("Time, status and false claims vary across seeds"),IncidentTimes.Num()>1 && bCertain && bSuspect && bFalse);
    auto Reordered=Rules;
    Reordered.Scenes.Swap(0,1);
    Reordered.Names.Swap(0,1);
    Reordered.Traits.Swap(0,1);
    Reordered.Scenes[0].Activities.Swap(0,1);
    Plan.Scenes.Swap(0,1);
    TestTrue(TEXT("Scene, name and activity pools do not depend on list order"),Plan.Compatible(Reordered,63));
    auto Modified=Plan;
    Modified.Scenes[0].Leads[0].bTrue=!Modified.Scenes[0].Leads[0].bTrue;
    TestFalse(TEXT("Reject tampered report truth"),Modified.Compatible(Reordered,63));
    Modified=Plan;
    Modified.Scenes[0].Leads[0].Person=Plan.Scenes[1].People[0].Id;
    TestFalse(TEXT("Reject an actor from another scene"),Modified.Compatible(Reordered,63));
    Modified=Plan;
    Modified.Scenes[0].Leads[0].Minute++;
    TestFalse(TEXT("Reject a tampered time"),Modified.Compatible(Reordered,63));
    Plan.Scenes[0].People[0].bSpy=!Plan.Scenes[0].People[0].bSpy;
    TestFalse(TEXT("Reject tampered identity"),Plan.Compatible(Reordered,63));

    auto Status=Rules;
    Status.Scenes[0].SuspectPercent=100;
    Status.Scenes[0].FalsePercent=100;
    Status.Scenes[0].LeadCount=24;
    FCasePlan Suspected;
    if (!TestTrue(TEXT("Maximum uncertainty"),FCasePlan::Build(Status,7,Suspected,Errors))) return false;
    Status.Scenes[0].SuspectPercent=0;
    if (!TestTrue(TEXT("Certain claims override false alarm rate"),FCasePlan::Build(Status,7,Plan,Errors))) return false;
    for (int32 I=0; I<24; ++I)
    {
        const auto& A=Suspected.Scenes[0].Leads[I];
        const auto& B=Plan.Scenes[0].Leads[I];
        TestTrue(TEXT("All suspected roles can be wrong, even for required traits"),
            A.bSuspected && !A.bTrue && !B.bSuspected && B.bTrue);
        TestTrue(TEXT("Changing uncertainty never rerolls the underlying events"),
            A.Activity==B.Activity && A.Person==B.Person && A.Minute==B.Minute);
    }

    auto Tight=Rules;
    Tight.Traits[2].Limit=1;
    Tight.Scenes[0].Pool.Add("Day");
    for (int32 Seed=0; Seed<16; ++Seed)
        if (!TestTrue(TEXT("Infeasible random alternatives cannot break individual runs"),
            FCasePlan::Build(Tight,Seed,Plan,Errors) && Plan.Scenes[0].Signature.Contains("Badge"))) return false;
    // Night + Car is initially a possible spy profile, but the only civilian must use the sole car.
    auto Backtrack=Rules;
    Backtrack.Scenes.SetNum(1);
    auto& Single=Backtrack.Scenes[0];
    Single.People=2;
    Single.Spies=1;
    Single.TraitCount=2;
    Single.Allowed={"Night","Day","Car","Walk"};
    Single.Activities.SetNum(4);
    Single.Pool.Reset();
    Single.RandomCount=0;
    Backtrack.Traits[1].Requires={"Car"};
    Backtrack.Traits[2].Limit=1;
    if (!TestTrue(TEXT("Backtrack rather than exhausting a required civilian trait"),
        FCasePlan::Build(Backtrack,13,Plan,Errors) && Plan.Scenes[0].People.Num()==2)) return false;
    for (const auto& P:Plan.Scenes[0].People)
        TestTrue(TEXT("Cap satisfied for both roles"),P.Traits.Contains("Car")!=P.bSpy);
    Single.Activities.SetNum(1);
    if (!TestTrue(TEXT("Only signature activities are required"),FCasePlan::Build(Backtrack,13,Plan,Errors))) return false;
    for (const auto& Lead:Plan.Scenes[0].Leads)
        TestTrue(TEXT("No civilian is invented without an eligible action"),Lead.Trait=="Night" && Lead.bTrue==Lead.bReportedSpy);
    auto Reject=[&](const TCHAR* Why,const FCaseRules& Invalid)
    {
        Errors.Reset();
        TestTrue(Why,!FCasePlan::Build(Invalid,42,Plan,Errors) && !Errors.IsEmpty() && Plan.Scenes.IsEmpty());
    };
    Tight.Traits[6].Limit=1;
    Reject(TEXT("No valid signature under caps"),Tight);
    auto Invalid=Rules;
    Invalid.Names[0]=TEXT(" witness 1 ");
    Reject(TEXT("Duplicate display name"),Invalid);
    Invalid=Rules;
    Invalid.Scenes[1].Appearances.AddDefaulted();
    Reject(TEXT("Duplicate appearance slot"),Invalid);
    Invalid=Rules;
    Invalid.Scenes[1].Appearances[0].Slot=5;
    Reject(TEXT("Out-of-range appearance slot"),Invalid);
    Invalid=Rules;
    Invalid.Scenes[1].Fixed.Add("Day");
    Reject(TEXT("Conflicting signature"),Invalid);
    Invalid=Rules;
    Invalid.Scenes[1].Pool.Add("Night");
    Reject(TEXT("Fixed and pool must be disjoint"),Invalid);
    Invalid=Rules;
    Invalid.Traits[0].Requires={"Missing"};
    Reject(TEXT("Dangling dependency"),Invalid);
    Invalid=Rules;
    Invalid.Scenes[0].People=12;
    Reject(TEXT("Not enough names across all scenes"),Invalid);
    Invalid=Rules;
    Invalid.Scenes[0].LeadInterval=24;
    Reject(TEXT("Out-of-range lead interval"),Invalid);
    Invalid=Rules;
    Invalid.Scenes[1].Id="Plant.Trace";
    Reject(TEXT("Scene cannot impersonate another scene's trace IDs"),Invalid);
    TestTrue(TEXT("Draft IDs must be safe for generated keys"),
        FCasePlan::PersonId("Scene_2",1)=="Case.Scene_2.1" && FCasePlan::PersonId(" Scene",1).IsNone() &&
        FCasePlan::PersonId("Plant ",1).IsNone() && FCasePlan::PersonId(FName(*FString::ChrN(65,'A')),1).IsNone());
    Invalid=Rules;
    Invalid.Scenes[0].RandomCount=MAX_int32;
    Reject(TEXT("Invalid draft count cannot overflow"),Invalid);
    Invalid=Rules;
    Invalid.Scenes[0].Allowed.SetNum(65);
    Reject(TEXT("Oversized draft rejected before scene masks"),Invalid);
    Reject(TEXT("At least one case location required"),{});
    Invalid=Rules;
    Invalid.Scenes[0].LeadCount=1;
    Reject(TEXT("Missing space for mandatory traits"),Invalid);
    Invalid.Scenes[0].LeadCount=25;
    Reject(TEXT("Oversized lead pool"),Invalid);
    Invalid=Rules;
    Invalid.Scenes[0].FalsePercent=101;
    Reject(TEXT("Invalid false claim rate"),Invalid);
    Invalid=Rules;
    Invalid.Scenes[0].SuspectPercent=-1;
    Reject(TEXT("Invalid suspicion rate"),Invalid);
    Invalid=Rules;
    Invalid.Scenes[0].Activities.RemoveAt(0);
    Reject(TEXT("Missing activity for fixed trait"),Invalid);
    Invalid=Rules;
    Invalid.Scenes[0].Activities.RemoveAt(2);
    Reject(TEXT("Missing activity for random trait"),Invalid);
    Invalid=Rules;
    Invalid.Scenes[1].Activities[0].Id=Invalid.Scenes[1].Activities[1].Id;
    Reject(TEXT("Duplicate activity ID in one scene"),Invalid);
    Invalid=Rules;
    Invalid.Scenes[0].Activities[0].Place=TEXT(" ");
    Reject(TEXT("A report needs a location"),Invalid);
    Invalid=Rules;
    Invalid.Scenes[1].Activities[1].Trait="Unknown";
    Reject(TEXT("Activities cannot require unavailable traits"),Invalid);
    return true;
}
#endif
