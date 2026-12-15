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
        return {A,Subject,Proof,M.View().Revision};
    }
    void Do(FName A,FName Subject=NAME_None,FName Proof=NAME_None)
    {
        const auto Ask = Q(A,Subject,Proof);
        const auto Offer = M.Preview(Ask);
        if (!M.Accept(Ask)) { Test.AddError(A.ToString()+TEXT(" rejected: ")+Offer.Reason); return; }
        while (M.Step()) {}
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
        TestFalse(TEXT("no time skip during jam"),M.Accept(C.Q("Wait")));
        TestEqual(TEXT("memory gate"),M.Preview(C.Q("TakeSheet","TakeSheet")).Allowed(),Memo==EShiftMemory::Worker);
        const FName Route = Memo==EShiftMemory::Worker ? "TakeSheet" : Memo==EShiftMemory::Operator ? "ReadQueue" : "CallDuty";
        if (Memo==EShiftMemory::Worker) M.Run.State.Vitals.Water=20;
        const auto Request=C.Q(Route,Route);
        TestTrue(TEXT("accept route"), M.Accept(Request));
        TestFalse(TEXT("stale double click"),M.Accept(Request));
        TestTrue(TEXT("restore after commitment"),C.Reload());
        TestTrue(TEXT("first hour"), M.Step());
        TestTrue(TEXT("04:00 supplement and routine"),S.Hour==4 && S.Evidence.Contains("Boots") && S.Evidence.Contains("Bus"));
        if (Memo==EShiftMemory::Worker)
        {
            TestTrue(TEXT("dehydrated still working"),S.Remaining==1 && !S.Evidence.Contains("Third"));
            TestTrue(TEXT("restore halfway"), C.Reload());
            M.Step();
            TestTrue(TEXT("old paper at 05"),S.Hour==5 && S.Evidence.Contains("Third"));
        }
        else TestTrue(TEXT("receipt matches"),S.Evidence.Contains(Memo==EShiftMemory::Operator ? "Index" : "Roster"));
        for (int I=0;I<2 && !S.bEnded; ++I) C.Do("Wait");
        TestTrue(TEXT("finish at six"),S.Hour==6 && S.bEnded && !S.bDead && S.Promises.IsEmpty());
        const FString Log=FString::Join(S.Journal,TEXT(" "));
        TestEqual(TEXT("union callback"),Log.Contains(TEXT("旧同事来电")),Memo==EShiftMemory::Worker);
        TestEqual(TEXT("audit callback"),Log.Contains(TEXT("信息部来电")),Memo==EShiftMemory::Operator);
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
    TestFalse(TEXT("no duplicate bag"),M.Accept(C.Q("OpenBag")));
    C.Do("Verify","Elena");
    TestFalse(TEXT("one consultation per hour"),M.Accept(C.Q("Verify","Aaron")));
    TestTrue(TEXT("resume pending"),C.Reload() && S.Hour==0);
    C.Do("Wait");
    TestTrue(TEXT("four people"),S.People.Num()==4 && S.PendingConsult.IsEmpty());
    C.Do("Hear","Elena");
    TestFalse(TEXT("one voice"),M.Accept(C.Q("Hear","Aaron")));
    C.Do("Deep","Elena");
    TestTrue(TEXT("resonance cost only"),S.Hour==1 && S.Vitals.Satiety==16 && S.Vitals.Water==30 && S.Vitals.Sanity==60);
    TestFalse(TEXT("subjective note is not proof"),M.Accept(C.Q("Pin","Elena","Voice")));
    C.Do("Fetch","Elena");
    TestTrue(TEXT("resume after payout"),C.Reload());
    TestFalse(TEXT("one original"),M.Accept(C.Q("Fetch","Elena")));
    M.Run.State.Vitals.Trust=24;
    C.Do("Pin","Elena","Ticket");
    C.Do("Pin","Elena","Log17");
    TestFalse(TEXT("same source excluded"),M.Accept(C.Q("Report","Elena")));
    C.Do("Pin","Elena","Gate");
    const auto N=S.Stock.FindRef("Bread");
    C.Do("Report","Elena");
    TestTrue(TEXT("correct receipt"),S.CorrectReports()==1 && S.Stock.FindRef("Bread")==N+1 && S.Vitals.Trust==39);
    TestTrue(TEXT("resume again"),C.Reload());
    TestFalse(TEXT("no duplicate receipt"),M.Accept(C.Q("Report","Elena")));
    TestTrue(TEXT("no pending reward"),!M.Step() && S.Stock.FindRef("Bread")==N+1);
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
    TestEqual(TEXT("dry preview"),M.Preview(C.Q("Search","Elena")).Hours,2);
    C.Do("Search","Elena");
    TestTrue(TEXT("paused with one hour left"),S.Hour==3 && S.Remaining==1 && S.ActiveEvent=="EVT_PRINT_03");
    TestFalse(TEXT("cannot stack tasks"),M.Accept(C.Q("CallDuty","CallDuty")));
    TestTrue(TEXT("restore at choice"),C.Reload());
    C.Do("Leave","Leave");
    TestTrue(TEXT("search completes once"),S.Hour==4 && S.Evidence.Contains("Ink") && S.Vitals.Trust==35);
    auto* LongCase=DuplicateObject<UShiftSettings>(M.Data,GetTransientPackage());
    LongCase->EndHour=24;
    M.Data=LongCase;
    for (bool Death : {false,true})
    {
        M.Start(EShiftMemory::None,7);
        C.Do("OpenBag");
        C.Do("Pin","Elena","Ticket");
        S.Hour=23;
        S.Vitals.Water=10;
        S.Vitals.Satiety=Death ? 4 : 5;
        TestFalse(TEXT("too late"),M.Accept(C.Q("Search","Elena")));
        C.Do("Verify","Elena");
        C.Do("Report","Elena");
        TestTrue(TEXT("midnight"),S.Hour==24 && S.bEnded && S.bDead==Death);
        TestEqual(TEXT("death before delivery"),S.CorrectReports(),Death ? 0 : 1);
        TestEqual(TEXT("consult and report at 24"),S.Evidence.Contains("Log17"),!Death);
        TestFalse(TEXT("no next day"),M.Accept(C.Q("Wait")));
    }
    M.Start(EShiftMemory::None,7);
    C.Do("OpenBag");
    C.Do("Use","Bottle"); C.Do("Use","Bottle");
    TestFalse(TEXT("inventory cannot go negative"),M.Accept(C.Q("Use","Bottle")));
    C.Do("Pin","Aaron","Ticket");
    C.Do("Report","Aaron");
    TestEqual(TEXT("mistake penalty"),S.Vitals.Trust,25);
    S.Vitals.Satiety=8;
    S.bRosterOpen=true;
    TestFalse(TEXT("resonance cannot pay last point"),M.Accept(C.Q("Hear","Elena")));
    ++LongCase->RulesVersion;
    TestFalse(TEXT("mismatched save version"),M.Compatible(M.Run));
    LongCase->Actions = DuplicateObject<UDataTable>(M.Data->Actions.Get(),LongCase);
    auto* Wait = LongCase->Actions->FindRow<FDeskActionRow>("Wait",TEXT("Test"));
    if (!TestNotNull(TEXT("wait row"),Wait)) return false;
    Wait->Hours = 2;
    TestTrue(TEXT("prevent stranded final hour"),LongCase->CheckRules().Num()>0);
    Wait->Hours = 1;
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
    TestTrue(TEXT("open"),A->Execute({"OpenBag",NAME_None,NAME_None,A->Read().Revision}));
    TestTrue(TEXT("ask"),A->Execute({"Verify","Elena",NAME_None,A->Read().Revision}));
    auto* B = MakeSession();
    TestTrue(TEXT("pending after restart"),B->CanResume() && B->Resume() && !B->Read().PendingConsult.IsEmpty());
    TestTrue(TEXT("receive once"),B->Execute({"Wait",NAME_None,NAME_None,B->Read().Revision}) &&
        B->Read().Evidence.Contains("Log17") && B->Read().PendingConsult.IsEmpty());
    const auto Count = B->Read().Journal.Num();
    TestTrue(TEXT("sandbox restart"),B->Start(EShiftMemory::Operator,456,true));
    auto* C = MakeSession();
    TestTrue(TEXT("sandbox keeps real progress"),C->Resume() && C->Read().Hour == 1 &&
        C->Seed() == 123 && C->Read().Memory == EShiftMemory::Worker && C->Read().Journal.Num() == Count);
    TestFalse(TEXT("no repeat on reload"),C->Execute({"Verify","Elena",NAME_None,C->Read().Revision}));
    TestTrue(TEXT("remove isolated test slot"),UGameplayStatics::DeleteGameInSlot(Slot,0));
    return true;
}
#endif
