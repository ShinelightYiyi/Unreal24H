#include "Model/ShiftModel.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSeededCaseTests,"Survivor.Model.CaseInvestigation",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSeededCaseTests::RunTest(const FString&)
{
    auto* Defaults=LoadObject<UShiftSettings>(nullptr,TEXT("/Game/Survivor/Data/DA_GameSettings.DA_GameSettings"));
    if (!TestTrue(TEXT("Two authored locations"),Defaults && Defaults->CaseRules.Scenes.Num()==2)) return false;
    auto* Data=DuplicateObject<UShiftSettings>(Defaults,GetTransientPackage());
    FShiftModel M;
    M.Data=Data;
    const auto& S=M.View();
    auto Play=[&](FName Key,FName Person=NAME_None,FName Clue=NAME_None){
        return M.Execute({Key,Person,Clue,S.Revision,S.RunId});
    };
    auto Balance=[&](){
        if (S.Power.bDistorted || S.Power.Volts.Num()!=3) return false;
        const FName Lines[]={"Line1","Line2","Line3"};
        for (int32 I=0; I<3; ++I)
        {
            const int32 Steps=(S.Power.Volts[I]-Data->Power.NominalVolts)/Data->Power.StepVolts;
            for (int32 N=FMath::Abs(Steps); N>1; --N)
                if (!Play("AdjustVoltage",Lines[I],Steps>0 ? "Lower" : "Raise").bAccepted) return false;
        }
        return !S.Power.bBlackout;
    };
    auto Start=[&](){return M.Start(EShiftMemory::Worker,240011,{true}).bAccepted;};
    if (!TestTrue(TEXT("Precompute all scenes, disclose only first two people"),Start() &&
        M.Run.CasePlan.Scenes.Num()==2 && S.CaseScenes.Num()==1 && S.CaseScenes.Contains("Plant") &&
        S.CasePeople.Num()==2 && S.CaseEvidence.IsEmpty() && !S.CaseLabels.Contains("Station"))) return false;
    TestTrue(TEXT("An unopened bag is a valid checkpoint"),M.Compatible(M.Run));
    auto Early=M.Run;
    Early.State.Evidence.Add("Case.Plant.1.Search");
    TestFalse(TEXT("No personal papers before opening the bag"),M.Compatible(Early));
    const auto Plant=M.Run.CasePlan.Scenes[0];
    const auto Hidden=FCasePlan::PersonId("Station",1);
    TestFalse(TEXT("Hidden person unavailable"),S.People.Contains(Hidden) || S.CaseById.Contains(Hidden));
    const FName Lead=FCaseFiles::LeadId("Plant",0);
    if (!TestTrue(TEXT("Open bag issues only the first generated trace"),Play("OpenBag").bAccepted &&
        S.People.Num()==2 && S.CasePeople.Num()==2 && S.Evidence.Num()==1 && S.CaseEvidence.Contains(Lead) &&
        !Play("Verify",Hidden).bAccepted && !Play("Verify",NAME_None,FCaseFiles::LeadId("Plant",1)).bAccepted)) return false;
    const auto& Record=Plant.Leads[0];
    const auto* Activity=Data->CaseRules.Scenes[0].Activities.FindByPredicate([&](const auto& A){return A.Id==Record.Activity;});
    const auto& Public=S.CaseEvidence[Lead];
    TestTrue(TEXT("Time, place, status, reported role, action and keyword, without the answer"),
        Activity && Public.Label.Contains(Activity->Keyword) && Public.Body.Contains(Activity->Place) &&
        Public.Body.Contains(FString::Printf(TEXT("%02d:%02d"),Record.Minute/60,Record.Minute%60)) &&
        Public.Body.Contains(Record.bReportedSpy ? TEXT("疑似间谍") : TEXT("疑似非间谍")) && Public.Body.Contains(Activity->Action) &&
        Public.MatchPersonIds.IsEmpty() && Public.Supports.IsEmpty() && Public.bNeedsVerification && !Public.bCanPin);
    const FName First=FCasePlan::PersonId("Plant",1);
    if (!TestTrue(TEXT("Unverified records cannot be pinned, and consultations share a slot"),
        !Play("Pin",First,Lead).bAccepted && Play("Verify",NAME_None,Lead).bAccepted && S.Hour==0 &&
        !Play("Verify",First).bAccepted && !Play("Verify",NAME_None,Lead).bAccepted &&
        M.Run.CheckedLeads.IsEmpty() && M.Compatible(M.Run))) return false;
    auto* Save=NewObject<UOfficeSave>();
    Save->Run=M.Run;
    TArray<uint8> Bytes;
    if (!UGameplayStatics::SaveGameToMemory(Save,Bytes)) return false;
    auto* Loaded=Cast<UOfficeSave>(UGameplayStatics::LoadGameFromMemory(Bytes));
    if (!TestTrue(TEXT("Pending investigation survives serialization"),Loaded && M.Compatible(Loaded->Run))) return false;
    M.Run=Loaded->Run;
    M.RestoreCases();
    M.RefreshPower();
    TestTrue(TEXT("Resume is silent and known cards are restored"),S.CasePeople.Num()==2 &&
        S.CaseEvidence.Contains(Lead) && S.CaseEvidence[Lead].bNeedsVerification && !S.PendingConsult.IsEmpty());
    auto& Flag=Loaded->Run.CasePlan.Scenes[0].People[0].bSpy;
    Flag=!Flag;
    TestFalse(TEXT("Reject modified identity"),M.Compatible(Loaded->Run));
    Loaded->Run=M.Run;
    Loaded->Run.State.People.Add(Hidden);
    TestFalse(TEXT("Reject premature disclosure"),M.Compatible(Loaded->Run));
    Loaded->Run=M.Run;
    Loaded->Run.CheckedLeads.Add(Lead);
    TestFalse(TEXT("Cannot both await and possess a reply"),M.Compatible(Loaded->Run));
    if (!TestTrue(TEXT("A genuine report becomes usable at the next hour only once"),
        Play("Wait").bAccepted && S.PendingConsult.IsEmpty() && S.Hour==1 && S.CasePeople.Num()==3 &&
        M.Run.CheckedLeads.Num()==1 && M.Run.CheckedLeads.Contains(Lead) &&
        S.CaseEvidence[Lead].Body.Contains(Record.bTrue ? TEXT("核验属实") : TEXT("核验更正")) && S.CaseEvidence[Lead].bCanPin &&
        !S.CaseEvidence[Lead].bNeedsVerification && !Play("Verify",NAME_None,Lead).bAccepted &&
        M.Compatible(M.Run))) return false;
    Loaded->Run=M.Run;
    Loaded->Run.CheckedLeads.Add(Lead);
    TestFalse(TEXT("No duplicate checked record"),M.Compatible(Loaded->Run));
    if (!TestTrue(TEXT("Generated person query shares the same limit and returns its own paper"),
        Balance() && Play("Verify",First).bAccepted &&
        !Play("Verify",NAME_None,FCaseFiles::LeadId("Plant",1)).bAccepted &&
        M.Compatible(M.Run) && Play("Wait").bAccepted && S.CasePeople.Num()==4 &&
        S.CaseEvidence.Contains("Case.Plant.1.Verify") && M.Compatible(M.Run))) return false;
    FName Spy,Innocent;
    for (const auto& Person:Plant.People)
    {
        TestTrue(TEXT("Card on board contains public traits only"),S.CasePeople.Contains(Person.Id) &&
            !S.CasePeople[Person.Id].bTarget && S.CasePeople[Person.Id].Tags.Num()==Person.Traits.Num());
        if (Person.bSpy) Spy=Person.Id;
        else if (!Person.Traits.Contains(Plant.Signature[0])) Innocent=Person.Id;
    }
    if (!Innocent.IsNone())
        TestTrue(TEXT("Mismatching trait has no reward"),Play("Pin",Innocent,Lead).bAccepted && !S.MatchedClues.Contains(Lead));
    TestTrue(TEXT("Matching a trace uses this seed"),Play("Pin",Spy,Lead).bAccepted && S.Pinned(Spy,Lead));
    const int32 After=S.Vitals.Sanity;
    TestTrue(TEXT("No repeated rewards"),Play("Pin",Spy,Lead).bAccepted && Play("Pin",Spy,Lead).bAccepted &&
        S.Vitals.Sanity==After && M.Compatible(M.Run));
    TestTrue(TEXT("Target judged by generated identity"),Balance() && Play("Report",Spy).bAccepted &&
        S.Reports.FindRef(Spy) && S.DoorStock.FindRef(Data->RewardItem)>0 && M.Compatible(M.Run));
    TestTrue(TEXT("Last scene still locked"),!S.CaseScenes.Contains("Station"));
    if (!TestTrue(TEXT("Same 24h, another location"),Play("Leave","Leave").bAccepted &&
        Balance() && Play("Wait").bAccepted && Balance() && Play("Wait").bAccepted && Balance() && Play("Wait").bAccepted &&
        S.Hour==6 && S.CaseScenes.Contains("Station") && S.People.Contains(Hidden) && M.Compatible(M.Run))) return false;
    TestTrue(TEXT("Event sequence independent"),S.ActiveEvent=="CatDoor" && M.Run.GridSeed==Data->Seed);
    if (!TestTrue(TEXT("Cat option accepted"),Play("CatWelcome","CatWelcome").bAccepted)) return false;
    for (int32 I=0; I<2; ++I)
    {
        const FName Trace=FCaseFiles::LeadId("Station",I);
        if (!TestTrue(TEXT("Station lead disclosed"),Balance() && S.CaseEvidence.Contains(Trace))) return false;
        const bool bNeedsCheck=S.CaseEvidence[Trace].bNeedsVerification;
        if (!TestTrue(TEXT("Inspect station reports at their first availability"),
            Play("Verify",NAME_None,Trace).bAccepted==bNeedsCheck &&
            Play("Wait").bAccepted && S.CaseEvidence[Trace].bCanPin)) return false;
    }
    if (!TestTrue(TEXT("All station records arrive"),S.CasePeople.Num()==9 && Play("Use","Bread").bAccepted)) return false;
    int32 Count=0;
    for (const auto& Person:M.Run.CasePlan.Scenes[1].People)
    {
        if (!Person.bSpy) continue;
        const FName Trace=FCaseFiles::LeadId("Station",Count++);
        TestTrue(TEXT("Separate targets, separate delivery and receipt"),Play("Pin",Person.Id,Trace).bAccepted &&
            Play("Report",Person.Id).bAccepted && S.Reports.FindRef(Person.Id) && S.CorrectReports()==Count+1 &&
            !Play("Report",Person.Id).bAccepted && M.Compatible(M.Run));
    }
    TestTrue(TEXT("Three caught across two cases"),Count==2 && S.DoorStock.FindRef(Data->RewardItem)==3);
    auto& Station=Data->CaseRules.Scenes[1];
    Station.Gate.Hour=0;
    Station.Gate.RequireSolved="Plant";
    TestTrue(TEXT("Solved prerequisite"),Start() && !S.CaseScenes.Contains("Station") && Play("OpenBag").bAccepted &&
        Play("Verify",NAME_None,Lead).bAccepted && Play("Wait").bAccepted && Play("Wait").bAccepted && Play("Pin",Spy,Lead).bAccepted &&
        Play("Report",Spy).bAccepted && S.CaseScenes.Contains("Station"));
    Data->CaseRules.Scenes[0].Gate.RequireSolved="Station";
    TestFalse(TEXT("Reject cyclic unlocks"),Data->CheckRules().IsEmpty());
    Data->CaseRules.Scenes[0].Gate.RequireSolved=NAME_None;
    Station.Gate.RequireSolved=NAME_None;
    Station.Gate.Conditions.AddDefaulted();
    TestFalse(TEXT("Reject invalid story test"),Data->CheckRules().IsEmpty());
    auto& Cond=Station.Gate.Conditions.Last();
    Cond.Key="Cat.Affinity";
    Cond.Compare=EStoryCompare::GreaterEqual;
    Cond.Value=TEXT("30");
    TestTrue(TEXT("Immediate response can reveal a scene"),Data->CheckRules().IsEmpty() && Start() &&
        Play("OpenBag").bAccepted && Play("Wait").bAccepted && Play("Wait").bAccepted &&
        Play("Wait").bAccepted && Play("Leave","Leave").bAccepted && Play("Wait").bAccepted &&
        Play("Wait").bAccepted && Play("Wait").bAccepted && !S.CaseScenes.Contains("Station") &&
        Play("CatWelcome","CatWelcome").bAccepted && S.Hour==6 && S.CaseScenes.Contains("Station") && M.Compatible(M.Run));

    auto& PlantRule=Data->CaseRules.Scenes[0];
    PlantRule.LeadInterval=0;
    PlantRule.SuspectPercent=100;
    PlantRule.FalsePercent=100;
    if (!TestTrue(TEXT("All extra reports are unverified false claims"),Start() && Play("OpenBag").bAccepted &&
        S.CaseEvidence.Num()==PlantRule.LeadCount && PlantRule.LeadCount>Plant.Signature.Num())) return false;
    const FName FalseLead=FCaseFiles::LeadId("Plant",Plant.Signature.Num());
    const auto& FalseRecord=M.Run.CasePlan.Scenes[0].Leads[Plant.Signature.Num()];
    const FString Claimed=FalseRecord.bReportedSpy ? TEXT("疑似间谍") : TEXT("疑似非间谍");
    const FString Actual=FalseRecord.bReportedSpy ? TEXT("确定非间谍") : TEXT("确定间谍");
    if (!TestTrue(TEXT("A false role is corrected on the same card without issuing another lead"),
        !FalseRecord.bTrue && S.CaseEvidence[FalseLead].Body.Contains(Claimed) &&
        Play("Verify",NAME_None,FalseLead).bAccepted && S.CaseEvidence[FalseLead].Body.Contains(Claimed) &&
        Play("Wait").bAccepted && S.CaseEvidence[FalseLead].Body.Contains(TEXT("核验更正")) &&
        S.CaseEvidence[FalseLead].Body.Contains(Actual) && S.CaseEvidence[FalseLead].bCanPin &&
        S.CaseEvidence.Num()==PlantRule.LeadCount && M.Compatible(M.Run))) return false;
    M.RestoreCases();
    TestTrue(TEXT("The corrected claim survives re-projection"),S.CaseEvidence[FalseLead].Body.Contains(Actual) &&
        !S.CaseEvidence[FalseLead].bNeedsVerification && !Play("Verify",NAME_None,FalseLead).bAccepted);
    return true;
}
#endif
