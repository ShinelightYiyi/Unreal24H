#include "Model/ShiftModel.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Model/ShiftSession.h"
#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"
#include "Kismet/GameplayStatics.h"

namespace ShiftTest
{
struct FCase
{
    FShiftModel M;
    FAutomationTestBase& Test;
    explicit FCase(FAutomationTestBase& InTest) : Test(InTest) {}
    bool Setup(EShiftMemory Memory = EShiftMemory::None)
    {
        M.Data = LoadObject<UShiftSettings>(nullptr,TEXT("/Game/Survivor/Data/DA_GameSettings.DA_GameSettings"));
        if (!Test.TestNotNull(TEXT("Data asset loads"),M.Data)) return false;
        auto Errors = M.Data->CheckRules();
        for (const auto& Error : Errors) Test.AddError(Error);
        if (!Errors.IsEmpty()) return false;
        M.Start(Memory,240011);
        return true;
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
        M.Archive = Result->Archive;
        return true;
    }
    void Morning()
    {
        Do("OpenBag");
        Do("Verify","Elena");
        Do("Wait"); Do("Wait"); Do("Wait");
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
        TestTrue(TEXT("jam intercepts briefing"), S.ActiveEvent=="EVT_PRINT_03" && !S.Evidence.Contains("Boots"));
        TestFalse(TEXT("no time skip during jam"),M.Execute(C.Q("Wait")).bAccepted);
        TestEqual(TEXT("memory gate"),M.Preview(C.Q("TakeSheet","TakeSheet")).Allowed(),Memo==EShiftMemory::Worker);
        const FName Route = Memo==EShiftMemory::Worker ? "TakeSheet" : Memo==EShiftMemory::Operator ? "ReadQueue" : "CallDuty";
        if (Memo==EShiftMemory::Worker) M.Run.State.Vitals.Water=20;
        const auto Request=C.Q(Route,Route);
        TestEqual(TEXT("route takes exactly one hour"),M.Preview(Request).Hours,1);
        TestTrue(TEXT("accept route"), M.Execute(Request).bAccepted);
        TestFalse(TEXT("stale double click"),M.Execute(Request).bAccepted);
        TestTrue(TEXT("restore after commitment"),C.Reload());
        TestTrue(TEXT("04:00 supplement and routine"),S.Hour==4 && S.Evidence.Contains("Boots") && S.Evidence.Contains("Bus"));
        if (Memo==EShiftMemory::Worker)
            TestTrue(TEXT("low water still returns paper at 04"),S.Hour==4 && S.Evidence.Contains("Third"));
        else TestTrue(TEXT("receipt matches"),S.Evidence.Contains(Memo==EShiftMemory::Operator ? "Index" : "Roster"));
        TestFalse(TEXT("callbacks not delivered early"),M.Run.Seen.Contains("Union") || M.Run.Seen.Contains("Audit"));
        for (int I=0;I<2 && !S.bEnded; ++I) C.Do("Wait");
        TestTrue(TEXT("finish at six"),S.Hour==6 && S.bEnded && !S.bDead && S.Promises.IsEmpty());
        TestEqual(TEXT("union callback"),M.Run.Seen.Contains("Union"),Memo==EShiftMemory::Worker);
        TestEqual(TEXT("audit callback"),M.Run.Seen.Contains("Audit"),Memo==EShiftMemory::Operator);
        TestTrue(TEXT("archive persisted"),C.Reload() && M.Archive.Completed==1);
        M.Start(EShiftMemory::None,1);
        TestTrue(TEXT("new case has no old proof"),M.View().Evidence.IsEmpty() && !M.Archive.Keepsakes.IsEmpty());
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOfficeInvestigation,"Survivor.Model.Investigation",EAutomationTestFlags_ApplicationContextMask|EAutomationTestFlags::ProductFilter)
bool FOfficeInvestigation::RunTest(const FString&)
{
    ShiftTest::FCase C(*this);
    if (!C.Setup()) return false;
    auto& M=C.M;
    const auto& S=M.View();
    C.Do("OpenBag");
    TestFalse(TEXT("no duplicate bag"),M.Execute(C.Q("OpenBag")).bAccepted);
    C.Do("Verify","Elena");
    TestFalse(TEXT("one consultation per hour"),M.Execute(C.Q("Verify","Aaron")).bAccepted);
    TestTrue(TEXT("resume pending"),C.Reload() && S.Hour==0);
    C.Do("Wait");
    TestTrue(TEXT("four people"),S.People.Num()==4 && S.PendingConsult.IsEmpty());
    C.Do("Hear","Elena");
    TestFalse(TEXT("one voice"),M.Execute(C.Q("Hear","Aaron")).bAccepted);
    C.Do("Deep","Elena");
    TestTrue(TEXT("resonance cost only"),S.Hour==1 && S.Vitals.Satiety==16 && S.Vitals.Water==30 && S.Vitals.Sanity==60);
    TestFalse(TEXT("subjective note is not proof"),M.Execute(C.Q("Pin","Elena","Voice")).bAccepted);
    C.Do("Fetch","Elena");
    TestTrue(TEXT("resume after payout"),C.Reload());
    TestFalse(TEXT("one original"),M.Execute(C.Q("Fetch","Elena")).bAccepted);
    M.Run.State.Vitals.Trust=24;
    C.Do("Pin","Elena","Ticket");
    C.Do("Pin","Elena","Log17");
    TestFalse(TEXT("same source excluded"),M.Execute(C.Q("Report","Elena")).bAccepted);
    C.Do("Pin","Elena","Gate");
    const auto N=S.Stock.FindRef("Bread");
    const auto Report = C.Q("Report","Elena");
    TestTrue(TEXT("report accepted"),M.Execute(Report).bAccepted);
    TestTrue(TEXT("correct receipt"),S.CorrectReports()==1 && S.Stock.FindRef("Bread")==N+1 && S.Vitals.Trust==39);
    TestTrue(TEXT("resume again"),C.Reload());
    TestFalse(TEXT("stale report rejected after reload"),M.Execute(Report).bAccepted);
    TestFalse(TEXT("no duplicate receipt"),M.Execute(C.Q("Report","Elena")).bAccepted);
    TestTrue(TEXT("no second reward"),S.Hour==2 && S.Stock.FindRef("Bread")==N+1 && S.Vitals.Trust==39);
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
    S.Vitals.Water=12;
    TestEqual(TEXT("low water search preview"),M.Preview(C.Q("Search","Elena")).Hours,1);
    C.Do("Search","Elena");
    TestTrue(TEXT("search resolved before jam"),S.Hour==3 && S.ActiveEvent=="EVT_PRINT_03" && S.Evidence.Contains("Ink"));
    TestTrue(TEXT("restore at choice"),C.Reload() && S.ActiveEvent=="EVT_PRINT_03");
    C.Do("Leave","Leave");
    TestTrue(TEXT("leaving is instant, search paid once"),S.Hour==3 && S.ActiveEvent.IsNone() && S.Evidence.Contains("Ink") && S.Vitals.Trust==35);
    auto* LongCase=DuplicateObject<UShiftSettings>(M.Data,GetTransientPackage());
    LongCase->EndHour=24;
    M.Data=LongCase;
    M.Start(EShiftMemory::None,7);
    C.Do("OpenBag");
    S.Hour=23;
    S.Vitals.Water=10;
    C.Do("Search","Elena");
    TestTrue(TEXT("last hour search delivered before end"),S.Hour==24 && S.bEnded && S.Evidence.Contains("Ink"));
    for (bool Death : {false,true})
    {
        M.Start(EShiftMemory::None,7);
        C.Do("OpenBag");
        C.Do("Pin","Elena","Ticket");
        S.Hour=23;
        S.Vitals.Water=10;
        S.Vitals.Satiety=Death ? 4 : 5;
        C.Do("Verify","Elena");
        C.Do("Report","Elena");
        TestTrue(TEXT("midnight"),S.Hour==24 && S.bEnded && S.bDead==Death);
        TestEqual(TEXT("death before delivery"),S.CorrectReports(),Death ? 0 : 1);
        TestEqual(TEXT("consult and report at 24"),S.Evidence.Contains("Log17"),!Death);
        TestFalse(TEXT("no next day"),M.Execute(C.Q("Wait")).bAccepted);
    }
    M.Start(EShiftMemory::None,7);
    C.Do("OpenBag");
    C.Do("Use","Bottle"); C.Do("Use","Bottle");
    TestFalse(TEXT("inventory cannot go negative"),M.Execute(C.Q("Use","Bottle")).bAccepted);
    C.Do("Pin","Aaron","Ticket");
    C.Do("Report","Aaron");
    TestEqual(TEXT("mistake penalty"),S.Vitals.Trust,25);
    S.Vitals.Satiety=8;
    S.bRosterOpen=true;
    TestFalse(TEXT("resonance cannot pay last point"),M.Execute(C.Q("Hear","Elena")).bAccepted);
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
    LongCase->BagClue="Missing";
    TestTrue(TEXT("bad link detected"),LongCase->CheckRules().Num()>0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOfficeSignals,"Survivor.Model.RandomSignals",EAutomationTestFlags_ApplicationContextMask|EAutomationTestFlags::ProductFilter)
bool FOfficeSignals::RunTest(const FString&)
{
    ShiftTest::FCase C(*this);
    if (!C.Setup()) return false;
    auto& M = C.M;
    auto Signal = [&](int32 Seed, bool bTicket)
    {
        M.Start(EShiftMemory::None,Seed);
        if (bTicket) C.Do("OpenBag");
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
        TestFalse(TEXT("ticket prerequisite"),Signal(Seed,false));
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
    TestTrue(TEXT("ask"),Submit(A,"Verify","Elena"));
    auto* B = MakeSession();
    TestTrue(TEXT("pending after restart"),B->CanResume() && B->Resume() && !B->Read().PendingConsult.IsEmpty());
    TestTrue(TEXT("receive once"),Submit(B,"Wait") &&
        B->Read().Evidence.Contains("Log17") && B->Read().PendingConsult.IsEmpty());
    const auto Count = B->Read().Journal.Num();
    TestTrue(TEXT("sandbox restart"),B->Start(EShiftMemory::Operator,456,true));
    auto* C = MakeSession();
    TestTrue(TEXT("sandbox keeps real progress"),C->Resume() && C->Read().Hour == 1 &&
        C->Seed() == 123 && C->Read().Memory == EShiftMemory::Worker && C->Read().Journal.Num() == Count);
    TestFalse(TEXT("no repeat on reload"),Submit(C,"Verify","Elena"));
    TestTrue(TEXT("remove isolated test slot"),UGameplayStatics::DeleteGameInSlot(Slot,0));
    TestTrue(TEXT("remove second test slot"),UGameplayStatics::DeleteGameInSlot(Slot + TEXT("_B"),0));
    return true;
}
#endif
