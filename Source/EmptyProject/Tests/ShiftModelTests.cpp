#include "Model/ShiftModel.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Model/ShiftSession.h"
#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"
#include "Kismet/GameplayStatics.h"

namespace ShiftTest
{
FName Lead(int32 Number) { return FCaseFiles::LeadId("Plant",Number-1); }
FName Reply(FName Person) { return FName(*(Person.ToString()+TEXT(".Verify"))); }

struct FCase
{
    FShiftModel M;
    FAutomationTestBase& Test;
    explicit FCase(FAutomationTestBase& InTest) : Test(InTest) {}
    bool Setup(EShiftMemory Memory = EShiftMemory::None,bool bAllDisclosed=false)
    {
        M.Data = LoadObject<UShiftSettings>(nullptr,TEXT("/Game/Survivor/Data/DA_GameSettings.DA_GameSettings"));
        if (!Test.TestNotNull(TEXT("Data asset loads"),M.Data)) return false;
        if (bAllDisclosed)
        {
            // Exercise first-hour reporting for any spy slot without altering the shipped schedule.
            auto* Rules=DuplicateObject<UShiftSettings>(M.Data,GetTransientPackage());
            for (auto& Scene:Rules->CaseRules.Scenes) if (Scene.Id=="Plant") Scene.Appearances.Reset();
            M.Data=Rules;
        }
        auto Errors = M.Data->CheckRules();
        for (const auto& Error : Errors) Test.AddError(Error);
        if (!Errors.IsEmpty()) return false;
        return Test.TestTrue(TEXT("Default generated cast"),M.Start(Memory,240011).bAccepted && M.View().People.Num()>=2);
    }
    FName DisclosedSubject(bool bSpy) const
    {
        for (const auto& Scene:M.Run.CasePlan.Scenes)
            if (Scene.Id=="Plant")
                for (const auto& Person:Scene.People)
                    if (Person.bSpy==bSpy && M.View().People.Contains(Person.Id)) return Person.Id;
        Test.AddError(TEXT("Missing disclosed test subject"));
        return NAME_None;
    }
    FDeskRequest Q(FName A,FName Subject=NAME_None,FName Proof=NAME_None) const
    {
        return {A,Subject,Proof,M.View().Revision,M.View().RunId};
    }
    void Do(FName A,FName Subject=NAME_None,FName Proof=NAME_None)
    {
        const auto Result = M.Execute(Q(A,Subject,Proof));
        if (!Result.bAccepted) Test.AddError(A.ToString()+TEXT(" rejected: ")+Result.Reason);
    }
    bool Reload()
    {
        auto* File = NewObject<UOfficeSave>();
        File->Run = M.Run;
        File->Archive = M.Archive;
        TArray<uint8> Bytes;
        if (!UGameplayStatics::SaveGameToMemory(File,Bytes)) return false;
        auto* Result = Cast<UOfficeSave>(UGameplayStatics::LoadGameFromMemory(Bytes));
        if (!Result || !M.Compatible(Result->Run)) return false;
        M.Run = Result->Run;
        M.RestoreCases();
        M.RefreshPower();
        M.Archive = Result->Archive;
        return true;
    }
    void RestorePower()
    {
        const auto& Meter = M.View().Power;
        const auto& Rules = M.Data->Power;
        const FName Lines[] = {"Line1", "Line2", "Line3"};
        if (!Test.TestTrue(TEXT("three clear gauges"), Meter.Volts.Num() == 3 && !Meter.bDistorted)) return;
        for (int32 Line = 0; Line < 3; ++Line)
        {
            const int32 Steps = (Meter.Volts[Line] - Rules.NominalVolts) / Rules.StepVolts;
            for (int32 N = FMath::Abs(Steps); N > 1; --N)
                Do("AdjustVoltage", Lines[Line], Steps > 0 ? "Lower" : "Raise");
        }
        Test.TestTrue(TEXT("terminal online"), !Meter.bBlackout && !Meter.bWarning);
    }
    void Morning()
    {
        Do("OpenBag");
        const FName Person=M.View().People[0];
        Do("Verify",Person);
        Do("Wait");
        Do("Pin",Person,Reply(Person));
        Do("Wait");
        RestorePower();
        Do("Wait");
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOfficeRoutes,"Survivor.Model.PrinterBranches",EAutomationTestFlags_ApplicationContextMask|EAutomationTestFlags::ProductFilter)
bool FOfficeRoutes::RunTest(const FString&)
{
    for (EShiftMemory Memo : {EShiftMemory::None,EShiftMemory::Worker,EShiftMemory::Operator})
    {
        ShiftTest::FCase C(*this);
        if (!C.Setup(Memo)) return false;
        C.Morning();
        auto& M = C.M;
        const auto& S = M.View();
        TestTrue(TEXT("Jam preserves routine leads"), S.ActiveEvent=="EVT_PRINT_03" &&
            S.Evidence.Contains(ShiftTest::Lead(4)) && !S.Evidence.Contains(ShiftTest::Lead(5)));
        TestFalse(TEXT("no time skip during jam"),M.Execute(C.Q("Wait")).bAccepted);
        TestEqual(TEXT("memory gate"),M.Preview(C.Q("TakeSheet","TakeSheet")).Allowed(),Memo==EShiftMemory::Worker);
        const FName Route = Memo==EShiftMemory::Worker ? "TakeSheet" : Memo==EShiftMemory::Operator ? "ReadQueue" : "CallDuty";
        if (Memo==EShiftMemory::Worker) M.Run.State.Vitals.Water=.5f;
        const auto Request=C.Q(Route,Route);
        const auto* Choice=M.Data->Choice(Route);
        if (!TestNotNull(TEXT("Printer branch"),Choice)) return false;
        const FName Gift=Choice->GrantItem;
        const int32 Before=S.Stock.FindRef(Gift);
        TestEqual(TEXT("route takes exactly one hour"),M.Preview(Request).Hours,1);
        TestTrue(TEXT("accept route"), M.Execute(Request).bAccepted);
        TestFalse(TEXT("stale double click"),M.Execute(Request).bAccepted);
        TestTrue(TEXT("restore after commitment"),C.Reload());
        if (!Gift.IsNone())
        {
            const auto* Reward=M.Data->Item(Gift);
            TestTrue(TEXT("branch reward retained once across reload"),S.Stock.FindRef(Gift)==Before+1);
            TestTrue(TEXT("restored equipment reveals its readings"),
                Reward && (!Reward->bRevealSanity || S.bShowSanity) && (!Reward->bRevealTrust || S.bShowTrust));
        }
        TestTrue(TEXT("04:00 ordinary and advance receipt"),S.Hour==4 && S.Evidence.Contains(ShiftTest::Lead(5)) &&
            S.Evidence.Contains(ShiftTest::Lead(6)) && !S.Evidence.Contains(ShiftTest::Lead(7)) &&
            M.Run.EarlyLeads.FindRef(ShiftTest::Lead(6))==Route);
        if (Memo==EShiftMemory::Worker)
            TestTrue(TEXT("Dry shift still receives its lead at 04"),S.Hour==4 && S.Vitals.Water==0);
        TestFalse(TEXT("callbacks not delivered early"),M.Run.Seen.Contains("Union") || M.Run.Seen.Contains("Audit"));
        for (int I=0;I<2 && !S.bEnded; ++I) C.Do("Wait");
        TestTrue(TEXT("finish at six"),S.Hour==6 && S.bEnded && !S.bDead && S.Promises.IsEmpty());
        TestEqual(TEXT("union callback"),M.Run.Seen.Contains("Union"),Memo==EShiftMemory::Worker);
        TestEqual(TEXT("audit callback"),M.Run.Seen.Contains("Audit"),Memo==EShiftMemory::Operator);
        TestTrue(TEXT("No repeated source when an advance lead becomes due"),
            S.Evidence.FilterByPredicate([](FName Id){return Id==ShiftTest::Lead(6);}).Num()==1);
        TestTrue(TEXT("archive persisted"),C.Reload() && M.Archive.Completed==1);
        M.Start(EShiftMemory::None,1);
        TestTrue(TEXT("new case has no old proof"),M.View().Evidence.IsEmpty() && M.Archive.Completed==1 && M.Archive.Keepsakes.IsEmpty());
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOfficeInvestigation,"Survivor.Model.Investigation",EAutomationTestFlags_ApplicationContextMask|EAutomationTestFlags::ProductFilter)
bool FOfficeInvestigation::RunTest(const FString&)
{
    ShiftTest::FCase C(*this);
    if (!C.Setup(EShiftMemory::None,true)) return false;
    auto& M=C.M;
    const auto& S=M.View();
    const FName Spy=C.DisclosedSubject(true);
    const FName Other=C.DisclosedSubject(false);
    const FName Dossier=ShiftTest::Reply(Spy);
    const FName Original(*(Spy.ToString()+TEXT(".Locker")));
    C.Do("OpenBag");
    TestFalse(TEXT("no duplicate bag"),M.Execute(C.Q("OpenBag")).bAccepted);
    C.Do("Verify",Spy);
    TestFalse(TEXT("one consultation per hour"),M.Execute(C.Q("Verify",Other)).bAccepted);
    TestFalse(TEXT("lead shares consultation slot"),M.Execute(C.Q("Verify",NAME_None,ShiftTest::Lead(1))).bAccepted);
    TestTrue(TEXT("resume pending"),C.Reload() && S.Hour==0);
    C.Do("Wait");
    TestTrue(TEXT("All dossiers are generated"),S.People.Num()==S.CasePeople.Num() && S.People.Num()==4 &&
        S.Evidence.Contains(Dossier) && S.PendingConsult.IsEmpty());
    const auto BeforeHear=S.Vitals;
    if (!TestTrue(TEXT("Both resonance actions configured"),M.Data->Action("Hear") && M.Data->Action("Deep"))) return false;
    const auto& Hear=M.Data->Action("Hear")->Cost;
    const auto& Deep=M.Data->Action("Deep")->Cost;
    C.Do("Hear",Spy);
    TestFalse(TEXT("one voice"),M.Execute(C.Q("Hear",Other)).bAccepted);
    C.Do("Deep",Spy);
    TestTrue(TEXT("resonance cost only"),S.Hour==1 &&
        S.Vitals.Satiety==BeforeHear.Satiety-Hear.Satiety-Deep.Satiety &&
        S.Vitals.Water==BeforeHear.Water-Hear.Water-Deep.Water &&
        S.Vitals.Sanity==BeforeHear.Sanity-Hear.Sanity-Deep.Sanity);
    TestFalse(TEXT("subjective note is not proof"),M.Execute(C.Q("Pin",Spy,"Voice")).bAccepted);
    C.Do("Fetch",Spy);
    TestTrue(TEXT("resume after payout"),C.Reload());
    TestFalse(TEXT("one original"),M.Execute(C.Q("Fetch",Spy)).bAccepted);
    M.Run.State.Vitals.Trust=24;
    C.Do("Pin",Spy,Dossier);
    TestFalse(TEXT("Low trust requires a second source"),M.Execute(C.Q("Report",Spy)).bAccepted);
    C.Do("Pin",Spy,Original);
    const auto N=S.Stock.FindRef("Bread");
    const auto Report = C.Q("Report",Spy);
    TestTrue(TEXT("report accepted"),M.Execute(Report).bAccepted);
    TestTrue(TEXT("correct receipt goes to the door"),S.CorrectReports()==1 && S.Stock.FindRef("Bread")==N &&
        S.DoorStock.FindRef("Bread")==1 && S.Vitals.Trust==39);
    TestTrue(TEXT("resume again"),C.Reload());
    TestFalse(TEXT("stale report rejected after reload"),M.Execute(Report).bAccepted);
    TestFalse(TEXT("no duplicate receipt"),M.Execute(C.Q("Report",Spy)).bAccepted);
    C.Do("Collect");
    TestTrue(TEXT("no second reward"),S.Hour==2 && S.Stock.FindRef("Bread")==N+1 && S.Vitals.Trust==39);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOfficeRoomInteractions,"Survivor.Model.RoomInteractions",EAutomationTestFlags_ApplicationContextMask|EAutomationTestFlags::ProductFilter)
bool FOfficeRoomInteractions::RunTest(const FString&)
{
    ShiftTest::FCase C(*this);
    if (!C.Setup(EShiftMemory::None,true)) return false;
    auto& M = C.M;
    const auto& S = M.View();
    const FName Spy=C.DisclosedSubject(true);
    const FName Reward = M.Data->RewardItem;
    TestFalse(TEXT("no delivery at start"),M.Preview(C.Q("Collect")).Allowed());
    const auto Before = S.Vitals;
    const auto Rest = C.Q("Rest");
    const auto O = M.Preview(Rest);
    TestTrue(TEXT("rest before opening the bag"),O.Allowed() && O.Hours==1 && O.FinishHour==1);
    C.Do("Rest");
    TestTrue(TEXT("single hour with the previewed recovery and upkeep"),S.Hour==1 &&
        S.Vitals.Sanity==O.After.Sanity && S.Vitals.Sanity==Before.Sanity+M.Data->RestSanity &&
        S.Vitals.Satiety==Before.Satiety-M.Data->HourlyCost.Satiety &&
        S.Vitals.Water==Before.Water-M.Data->HourlyCost.Water);
    TestFalse(TEXT("no double rest"),M.Execute(Rest).bAccepted);
    M.Start(EShiftMemory::None,240011);
    C.Do("OpenBag");
    C.Do("Verify",NAME_None,ShiftTest::Lead(1));
    C.Do("Rest");
    C.Do("Pin",Spy,ShiftTest::Lead(1));
    const int32 Original = S.Stock.FindRef(Reward);
    const auto Receipt = M.Execute(C.Q("Report",Spy));
    TestTrue(TEXT("delivery occurs once at the report hour"),Receipt.bAccepted && S.Hour==2 && S.Power.bBlackout &&
        Receipt.Facts.ContainsByPredicate([Reward,Spy](const FShiftFact& Fact){
            return Fact.Type==EShiftFact::SuppliesDelivered && Fact.Id==Reward && Fact.Subject==Spy && Fact.Hour==2;
        }));
    const int32 InDark = S.Vitals.Sanity;
    const auto DarkOffer = M.Preview(C.Q("Rest"));
    C.Do("Rest");
    TestTrue(TEXT("rest in darkness applies both changes once"),S.Hour==3 && S.Vitals.Sanity==DarkOffer.After.Sanity &&
        S.Vitals.Sanity==InDark+M.Data->RestSanity-M.Data->Power.DarkSanityCost);
    TestTrue(TEXT("delivery survives event and reload"),C.Reload() && S.DoorStock.FindRef(Reward)==1 &&
        S.Stock.FindRef(Reward)==Original && S.ActiveEvent=="EVT_PRINT_03");
    // Earlier schema 03 builds put the reward directly into Stock.
    auto Paid = M;
    Paid.Run.State.DoorStock.Reset();
    ++Paid.Run.State.Stock.FindChecked(Reward);
    TestTrue(TEXT("old paid receipt stays paid"),Paid.Compatible(Paid.Run) && !Paid.Preview(C.Q("Collect")).Allowed());
    auto Invalid = M.Run;
    Invalid.State.DoorStock.Add(Reward,-1);
    TestFalse(TEXT("negative parcel rejected"),M.Compatible(Invalid));
    Invalid.State.DoorStock.Add(Reward,2);
    TestFalse(TEXT("excess parcels rejected"),M.Compatible(Invalid));
    TestFalse(TEXT("cannot rest through event"),M.Execute(C.Q("Rest")).bAccepted);
    const auto Collect = C.Q("Collect");
    const auto Pickup = M.Execute(Collect);
    TestTrue(TEXT("collect without advancing the active event"),Pickup.bAccepted && S.Hour==3 &&
        S.ActiveEvent=="EVT_PRINT_03" && S.Stock.FindRef(Reward)==Original+1 && S.DoorStock.IsEmpty() &&
        Pickup.Facts.ContainsByPredicate([Reward](const FShiftFact& Fact){
            return Fact.Type==EShiftFact::SuppliesCollected && Fact.Id==Reward;
        }));
    TestTrue(TEXT("stored supplies never reappear"),!M.Execute(Collect).bAccepted && C.Reload() &&
        !M.Execute(C.Q("Collect")).bAccepted && S.Stock.FindRef(Reward)==Original+1);
    M.Start(EShiftMemory::None,7);
    M.Run.State.Vitals.Sanity=99;
    TestEqual(TEXT("rest preview capped"),M.Preview(C.Q("Rest")).After.Sanity,100);
    C.Do("Rest");
    TestEqual(TEXT("rest recovery capped"),S.Vitals.Sanity,100);
    M.Run.State.Vitals.Satiety=M.Data->HourlyCost.Satiety;
    M.Run.State.Vitals.Sanity=7;
    C.Do("Rest");
    TestTrue(TEXT("starvation preempts rest"),S.bEnded && S.bDead && S.Hour==2 && S.Vitals.Sanity==7);
    M.Start(EShiftMemory::None,7);
    C.Do("Wait"); C.Do("Wait"); C.Do("Wait");
    C.Do("OpenBag");
    TestTrue(TEXT("delayed bag available during event"),S.Hour==3 && S.ActiveEvent=="EVT_PRINT_03" &&
        S.bBagOpen && S.Evidence.Contains(ShiftTest::Lead(1)) && S.Evidence.Contains(ShiftTest::Lead(4)));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOfficeBoundary,"Survivor.Model.TimeAndSave",EAutomationTestFlags_ApplicationContextMask|EAutomationTestFlags::ProductFilter)
bool FOfficeBoundary::RunTest(const FString&)
{
    ShiftTest::FCase C(*this);
    if (!C.Setup()) return false;
    auto& M=C.M;
    auto& S=M.Run.State;
    C.Do("OpenBag");
    C.Do("Wait"); C.Do("Wait");
    C.RestorePower();
    S.Vitals.Water=1.f;
    const FName Person=FCasePlan::PersonId("Plant",1);
    const FName SearchPaper(*(Person.ToString()+TEXT(".Search")));
    TestEqual(TEXT("low water search preview"),M.Preview(C.Q("Search",Person)).Hours,1);
    C.Do("Search",Person);
    TestTrue(TEXT("search resolved before jam"),S.Hour==3 && S.ActiveEvent=="EVT_PRINT_03" && S.Evidence.Contains(SearchPaper));
    TestTrue(TEXT("restore at choice"),C.Reload() && S.ActiveEvent=="EVT_PRINT_03");
    C.Do("Leave","Leave");
    TestTrue(TEXT("leaving is instant, search paid once"),S.Hour==3 && S.ActiveEvent.IsNone() && S.Evidence.Contains(SearchPaper) && S.Vitals.Trust==35);
    auto* LongCase=DuplicateObject<UShiftSettings>(M.Data,GetTransientPackage());
    LongCase->EndHour=24;
    for (auto& Scene:LongCase->CaseRules.Scenes)
        if (Scene.Id=="Plant")
        {
            Scene.Appearances.Reset();
            Scene.SuspectPercent=0;
        }
    M.Data=LongCase;
    M.Start(EShiftMemory::None,7);
    C.Do("OpenBag");
    S.Hour=23;
    S.Vitals.Water=.5f;
    C.Do("Search",Person);
    TestTrue(TEXT("last hour search delivered before end"),S.Hour==24 && S.bEnded && S.Evidence.Contains(SearchPaper));
    for (bool Death : {false,true})
    {
        M.Start(EShiftMemory::None,7);
        C.Do("OpenBag");
        const auto Spy=C.DisclosedSubject(true);
        C.Do("Pin",Spy,ShiftTest::Lead(1));
        S.Hour=23;
        S.Vitals.Water=.5f;
        S.Vitals.Satiety=M.Data->HourlyCost.Satiety+(Death ? 0.f : .5f);
        C.Do("Verify",Spy);
        C.Do("Report",Spy);
        TestTrue(TEXT("midnight"),S.Hour==24 && S.bEnded && S.bDead==Death);
        TestEqual(TEXT("death before delivery"),S.CorrectReports(),Death ? 0 : 1);
        TestTrue(TEXT("no midnight parcel"),S.DoorStock.IsEmpty() && !M.Execute(C.Q("Collect")).bAccepted);
        TestEqual(TEXT("midnight trust requires a surviving report"),S.Vitals.Trust,
            M.Data->Initial.Trust+(Death ? 0 : M.Data->CorrectTrust));
        TestEqual(TEXT("consult and report at 24"),S.Evidence.Contains(ShiftTest::Reply(Spy)),!Death);
        TestFalse(TEXT("no next day"),M.Execute(C.Q("Wait")).bAccepted);
    }
    M.Start(EShiftMemory::None,7);
    C.Do("OpenBag");
    for (int32 Left=S.Stock.FindRef("Bottle");Left>0;--Left)
    {
        S.Vitals.Water=0;
        C.Do("Use","Bottle");
    }
    TestFalse(TEXT("inventory cannot go negative"),M.Execute(C.Q("Use","Bottle")).bAccepted);
    const auto Innocent=C.DisclosedSubject(false);
    C.Do("Verify",Innocent);
    C.Do("Wait");
    C.Do("Pin",Innocent,ShiftTest::Reply(Innocent));
    C.Do("Report",Innocent);
    TestEqual(TEXT("mistake penalty"),S.Vitals.Trust,25);
    TestTrue(TEXT("no parcel for incorrect reports"),S.DoorStock.IsEmpty());
    C.RestorePower();
    S.Vitals.Trust=M.Data->Initial.Trust;
    if (!TestTrue(TEXT("resonance available before lowering satiety"),M.Preview(C.Q("Hear",Person)).Allowed())) return false;
    S.Vitals.Satiety=M.Data->Action("Hear")->Cost.Satiety;
    TestFalse(TEXT("resonance cannot pay last point"),M.Execute(C.Q("Hear",Person)).bAccepted);
    ++LongCase->RulesVersion;
    TestFalse(TEXT("mismatched save version"),M.Compatible(M.Run));
    LongCase->Actions = DuplicateObject<UDataTable>(M.Data->Actions.Get(),LongCase);
    LongCase->Events = DuplicateObject<UDataTable>(M.Data->Events.Get(),LongCase);
    LongCase->Options = DuplicateObject<UDataTable>(M.Data->Options.Get(),LongCase);
    TestTrue(TEXT("baseline valid"),LongCase->CheckRules().IsEmpty());
    for (FName Id : LongCase->Actions->GetRowNames())
    {
        auto* Row = LongCase->Actions->FindRow<FDeskActionRow>(Id,TEXT("Test"));
        if (!TestNotNull(TEXT("action row"),Row)) return false;
        const int32 OriginalHours = Row->Hours;
        Row->Hours = 2;
        TestFalse(TEXT("no action takes two hours"), Row->HasValidDuration());
        if (Row->Verb != EDeskVerb::Option)
        {
            Row->Hours = 1 - OriginalHours;
            TestFalse(TEXT("fixed duration for non-options"), Row->HasValidDuration());
        }
        Row->Hours = OriginalHours;
    }
    auto* Search = LongCase->Actions->FindRow<FDeskActionRow>("Search",TEXT("Test"));
    auto* Signal = LongCase->Events->FindRow<FDeskEventRow>("Voice",TEXT("Test"));
    auto* Choice = LongCase->Options->FindRow<FDeskChoiceRow>("TakeSheet",TEXT("Test"));
    if (!TestNotNull(TEXT("search row"),Search) || !TestNotNull(TEXT("signal row"),Signal) || !TestNotNull(TEXT("option row"),Choice)) return false;
    Search->Hours = 2;
    TestTrue(TEXT("reject long search at startup"),LongCase->CheckRules().Num()>0);
    Search->Hours = 1;
    Signal->Hour = LongCase->EndHour;
    TestTrue(TEXT("ordinary event cannot start at the endpoint"),LongCase->CheckRules().Num()>0);
    Signal->Hour = 1;
    Choice->FollowHour = 4;
    TestTrue(TEXT("callback allowed at action completion"),LongCase->CheckRules().IsEmpty());
    Choice->FollowHour = LongCase->EndHour;
    TestTrue(TEXT("callback allowed at endpoint"),LongCase->CheckRules().IsEmpty());
    Choice->FollowHour = LongCase->EndHour + 1;
    TestTrue(TEXT("late callback rejected"),LongCase->CheckRules().Num()>0);
    Choice->FollowHour = 6;
    TestTrue(TEXT("restored rules"),LongCase->CheckRules().IsEmpty());
    Signal->RequireClue="Case.Missing.Trace.1";
    TestTrue(TEXT("bad link detected"),LongCase->CheckRules().Num()>0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOfficeBoardRisk,"Survivor.Model.BoardAndRisk",EAutomationTestFlags_ApplicationContextMask|EAutomationTestFlags::ProductFilter)
bool FOfficeBoardRisk::RunTest(const FString&)
{
    ShiftTest::FCase C(*this);
    if (!C.Setup(EShiftMemory::Worker)) return false;
    auto& M = C.M;
    const auto& S = M.View();
    C.Do("OpenBag");
    const FName First=S.People[0],Second=S.People[1];
    const FName Note=ShiftTest::Reply(First);
    const FName OtherNote=ShiftTest::Reply(Second);
    C.Do("Verify",First);
    C.Do("Wait");
    const int32 Start = S.Vitals.Sanity;
    const auto Stale = C.Q("Pin",First,Note);
    TestTrue(TEXT("no answer leaked on preview"),M.Preview(C.Q("Pin",Second,Note)).Allowed() && M.Preview(Stale).Allowed());
    C.Do("Pin",Second,Note);
    TestTrue(TEXT("miss leaves the reply available"),S.Pins.IsEmpty() && S.MatchedClues.IsEmpty() && S.Vitals.Sanity==Start);
    TestFalse(TEXT("reject drag from stale board"),M.Execute(Stale).bAccepted);
    auto Match = M.Execute(C.Q("Pin",First,Note));
    TestTrue(TEXT("first match fact precedes any threshold notification"),Match.Facts.Num()>=2 && Match.Facts[1].Type==EShiftFact::ClueMatched &&
        Match.Facts[1].Id==Note && Match.Facts[1].Subject==First && Match.Facts[1].SanityGained==M.Data->MatchSanity);
    C.Do("Pin",First,Note);
    TestTrue(TEXT("detached reward persists"),C.Reload() && S.Pins.IsEmpty() && S.MatchedClues.Contains(Note));
    C.Do("Pin",First,Note);
    TestTrue(TEXT("no farming"),S.Hour==1 && S.Vitals.Sanity==Start+M.Data->MatchSanity);
    if (!TestTrue(TEXT("Pin restored"),S.Pinned(First,Note))) return false;
    auto Invalid = M.Run;
    Invalid.State.Pins[0].Person = Second;
    TestFalse(TEXT("invalid saved association rejected"),M.Compatible(Invalid));
    TestFalse(TEXT("unknown line denied"),M.Preview(C.Q("AdjustVoltage","Line4","Raise")).Allowed());

    M.Start(EShiftMemory::Worker,240011);
    C.Do("OpenBag");
    C.Do("Verify",First);
    C.Do("Wait");
    C.Do("Verify",Second);
    C.Do("Wait");
    TestTrue(TEXT("trip does not charge retroactive darkness"),S.Power.bBlackout && S.Vitals.Sanity==Start);
    TestFalse(TEXT("offline at model boundary"),M.Preview(C.Q("Verify",FCasePlan::PersonId("Plant",3))).Allowed());
    const auto After = M.Preview(C.Q("Wait")).After;
    C.Do("Wait");
    TestTrue(TEXT("one dark hour matches preview"),S.Vitals.Sanity==Start-M.Data->Power.DarkSanityCost &&
        After.Sanity==S.Vitals.Sanity && S.Power.bDistorted);
    const auto Volts = S.Power.Volts;
    TestTrue(TEXT("power and distortion survive save"),C.Reload() && S.Power.Volts==Volts && S.Power.bBlackout);
    TestTrue(TEXT("free exit has no risk"),M.Preview(C.Q("Leave","Leave")).FailPercent==0);
    auto Risk = [&](){return M.Preview(C.Q("TakeSheet","TakeSheet")).FailPercent;};
    TestTrue(TEXT("critical risk stable on preview"),Risk()==M.Data->CriticalFailPercent && Risk()==M.Data->CriticalFailPercent);
    TestFalse(TEXT("hidden sanity cannot reveal the numeric chance in the warning"),
        M.Preview(C.Q("TakeSheet","TakeSheet")).Warning.Contains(FString::Printf(TEXT("%d%%"),Risk())));
    const auto Before = M.Run;
    C.Do("Pin",First,Note);
    TestTrue(TEXT("recover clear gauges while power still out"),!S.Power.bDistorted && S.Power.bBlackout && Risk()==M.Data->LowFailPercent);
    C.Do("Pin",Second,OtherNote);
    TestTrue(TEXT("recovered before choosing"),S.Hour==3 && Risk()==0 && !S.ActiveEvent.IsNone());
    C.RestorePower();
    C.Do("TakeSheet","TakeSheet");
    TestTrue(TEXT("successful option includes callback"),S.Evidence.Contains(ShiftTest::Lead(6)) && !S.Promises.IsEmpty());

    auto* Forced = DuplicateObject<UShiftSettings>(M.Data,GetTransientPackage());
    Forced->CriticalFailPercent=100;
    M.Data=Forced;
    M.Run=Before;
    const auto Request = C.Q("TakeSheet","TakeSheet");
    const auto FailedItem=Forced->Choice("TakeSheet")->GrantItem;
    const int32 BeforeFailure=S.Stock.FindRef(FailedItem);
    const auto Failure = M.Execute(Request);
    TestTrue(TEXT("failure spends hour without reward or callback"),Failure.bAccepted && S.Hour==4 &&
        S.ActiveEvent.IsNone() && !S.Evidence.Contains(ShiftTest::Lead(6)) && S.Evidence.Contains(ShiftTest::Lead(5)) && S.Promises.IsEmpty() &&
        Failure.Facts.ContainsByPredicate([](const FShiftFact& F){return F.Type==EShiftFact::ChoiceFailed && F.Id=="TakeSheet";}));
    TestTrue(TEXT("failure is final"),!M.Execute(Request).bAccepted && C.Reload() && !S.Evidence.Contains(ShiftTest::Lead(6)));
    TestEqual(TEXT("failure never grants a successful choice's equipment"),S.Stock.FindRef(FailedItem),BeforeFailure);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOfficeSignals,"Survivor.Model.RandomSignals",EAutomationTestFlags_ApplicationContextMask|EAutomationTestFlags::ProductFilter)
bool FOfficeSignals::RunTest(const FString&)
{
    ShiftTest::FCase C(*this);
    if (!C.Setup()) return false;
    auto& M = C.M;
    auto Signal = [&](int32 Seed, bool bHasLead)
    {
        M.Start(EShiftMemory::None,Seed);
        if (bHasLead) C.Do("OpenBag");
        C.Do("Wait");
        TestTrue(TEXT("one signal"),M.Run.Seen.Contains("Voice") != M.Run.Seen.Contains("Static"));
        return M.Run.Seen.Contains("Voice");
    };
    int32 Hits = 0;
    for (int32 Seed = 1; Seed <= 32; ++Seed)
    {
        const bool bVoice = Signal(Seed,true);
        Hits += bVoice;
        TestEqual(TEXT("same seed reproduces signal"),Signal(Seed,true),bVoice);
        TestFalse(TEXT("generated lead prerequisite"),Signal(Seed,false));
    }
    TestTrue(TEXT("both paths reachable"),Hits > 0 && Hits < 32);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOfficeDiskTest,"Survivor.Model.DiskRoundTrip",EAutomationTestFlags_ApplicationContextMask|EAutomationTestFlags::ProductFilter)
bool FOfficeDiskTest::RunTest(const FString&)
{
    auto* Settings = LoadObject<UShiftSettings>(nullptr,TEXT("/Game/Survivor/Data/DA_GameSettings.DA_GameSettings"));
    if (!TestNotNull(TEXT("case data"),Settings)) return false;
    const FString Slot = TEXT("OfficeTest_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    if (!TestFalse(TEXT("fresh isolated slot"),UGameplayStatics::DoesSaveGameExist(Slot,0))) return false;
    auto MakeSession = [&]()
    {
        auto* Session = NewObject<UShiftSession>(NewObject<UGameInstance>());
        Session->OfficeSaveSlot = Slot;
        Session->Configure(Settings);
        return Session;
    };
    auto* A = MakeSession();
    TestTrue(TEXT("begin"),A->Start(EShiftMemory::Worker,123));
    const auto Submit = [](UShiftSession* Session, FName Action, FName Subject = NAME_None)
    {
        const auto& S = Session->Read();
        return Session->Execute({Action,Subject,NAME_None,S.Revision,S.RunId}).bAccepted;
    };
    TestTrue(TEXT("open"),Submit(A,"OpenBag"));
    const auto Person=FCasePlan::PersonId("Plant",1);
    TestTrue(TEXT("ask"),Submit(A,"Verify",Person));
    auto* B = MakeSession();
    TestTrue(TEXT("pending after restart"),B->CanResume() && B->Resume() && !B->Read().PendingConsult.IsEmpty());
    TestTrue(TEXT("receive once"),Submit(B,"Wait") &&
        B->Read().Evidence.Contains(ShiftTest::Reply(Person)) && B->Read().PendingConsult.IsEmpty());
    const auto Count = B->Read().Journal.Num();
    TestTrue(TEXT("sandbox restart"),B->Start(EShiftMemory::Operator,456,true));
    auto* C = MakeSession();
    TestTrue(TEXT("sandbox keeps real progress"),C->Resume() && C->Read().Hour == 1 &&
        C->Seed() == 123 && C->Read().Memory == EShiftMemory::Worker && C->Read().Journal.Num() == Count);
    TestFalse(TEXT("no repeat on reload"),Submit(C,"Verify",Person));
    TestTrue(TEXT("remove isolated test slot"),UGameplayStatics::DeleteGameInSlot(Slot,0));
    TestTrue(TEXT("remove second test slot"),UGameplayStatics::DeleteGameInSlot(Slot + TEXT("_B"),0));
    return true;
}
#endif
