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
    if (!TestTrue(TEXT("Ticket discloses third person and first trace"),Play("OpenBag").bAccepted &&
        S.CasePeople.Num()==3 && S.CaseEvidence.Num()==1 && !Play("Verify",Hidden).bAccepted)) return false;
    FName Lead=S.Evidence.Last();
    TestTrue(TEXT("No truth on public card"),S.CaseEvidence.Contains(Lead) &&
        S.CaseEvidence[Lead].MatchPersonIds.IsEmpty() && S.CaseEvidence[Lead].Supports.IsEmpty());
    const FName First=FCasePlan::PersonId("Plant",1);
    TestTrue(TEXT("Query generated person"),Play("Verify",First).bAccepted && M.Compatible(M.Run));
    auto* Save=NewObject<UOfficeSave>();
    Save->Run=M.Run;
    TArray<uint8> Bytes;
    if (!UGameplayStatics::SaveGameToMemory(Save,Bytes)) return false;
    auto* Loaded=Cast<UOfficeSave>(UGameplayStatics::LoadGameFromMemory(Bytes));
    if (!TestTrue(TEXT("Pending investigation survives serialization"),Loaded && M.Compatible(Loaded->Run))) return false;
    M.Run=Loaded->Run;
    M.RestoreCases();
    M.RefreshPower();
    TestTrue(TEXT("Resume is silent and known cards are restored"),S.CasePeople.Num()==3 && S.CaseEvidence.Contains(Lead));
    auto& Flag=Loaded->Run.CasePlan.Scenes[0].People[0].bSpy;
    Flag=!Flag;
    TestFalse(TEXT("Reject modified identity"),M.Compatible(Loaded->Run));
    Loaded->Run=M.Run;
    Loaded->Run.State.People.Add(Hidden);
    TestFalse(TEXT("Reject premature disclosure"),M.Compatible(Loaded->Run));
    if (!TestTrue(TEXT("Consultation returns once"),Play("Wait").bAccepted && S.PendingConsult.IsEmpty() &&
        S.CaseEvidence.Num()==3 && M.Compatible(M.Run) && Play("Wait").bAccepted && S.CasePeople.Num()==4)) return false;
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
    TestTrue(TEXT("Target judged by generated identity"),Play("Report",Spy).bAccepted &&
        S.Reports.FindRef(Spy) && S.DoorStock.FindRef(Data->RewardItem)>0 && M.Compatible(M.Run));
    TestTrue(TEXT("Last scene still locked"),!S.CaseScenes.Contains("Station"));
    if (!TestTrue(TEXT("Same 24h, another location"),Play("Leave","Leave").bAccepted &&
        Play("Wait").bAccepted && Play("Wait").bAccepted && Play("Wait").bAccepted &&
        S.Hour==6 && S.CaseScenes.Contains("Station") && S.People.Contains(Hidden) && M.Compatible(M.Run))) return false;
    TestTrue(TEXT("Event sequence independent"),S.ActiveEvent=="CatDoor" && M.Run.GridSeed==Data->Seed);
    if (!TestTrue(TEXT("All station records arrive"),Play("CatWelcome","CatWelcome").bAccepted &&
        Play("Wait").bAccepted && Play("Wait").bAccepted && S.CasePeople.Num()==9 &&
        Play("Use","Bread").bAccepted)) return false;
    int32 Count=0;
    for (const auto& Person:M.Run.CasePlan.Scenes[1].People)
    {
        if (!Person.bSpy) continue;
        const FName Trace(*FString::Printf(TEXT("Case.Station.Trace.%d"),++Count));
        TestTrue(TEXT("Separate targets, separate delivery and receipt"),Play("Pin",Person.Id,Trace).bAccepted &&
            Play("Report",Person.Id).bAccepted && S.Reports.FindRef(Person.Id) && S.CorrectReports()==Count+1 &&
            !Play("Report",Person.Id).bAccepted && M.Compatible(M.Run));
    }
    TestTrue(TEXT("Three caught across two cases"),Count==2 && S.DoorStock.FindRef(Data->RewardItem)==3);
    auto& Station=Data->CaseRules.Scenes[1];
    Station.Gate.Hour=0;
    Station.Gate.RequireSolved="Plant";
    TestTrue(TEXT("Solved prerequisite"),Start() && !S.CaseScenes.Contains("Station") && Play("OpenBag").bAccepted &&
        Play("Wait").bAccepted && Play("Wait").bAccepted && Play("Pin",Spy,Lead).bAccepted &&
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
    return true;
}
#endif
