#include "Model/ShiftModel.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"

namespace
{
// Each test mutates its own copy. Rules and the existing table assets must stay untouched.
UShiftSettings* MeterRules()
{
    auto* Source=LoadObject<UShiftSettings>(nullptr,TEXT("/Game/Survivor/Data/DA_GameSettings.DA_GameSettings"));
    if (!Source || !Source->CheckRules().IsEmpty()) return nullptr;
    auto* D=DuplicateObject<UShiftSettings>(Source,GetTransientPackage());
    for (auto* Table : {&D->Items,&D->Events,&D->Options,&D->Actions})
        *Table=DuplicateObject<UDataTable>(Table->Get(),D);
    return D;
}

FDeskRequest MeterRequest(const FShiftModel& M,FName Action,FName Subject=NAME_None,FName Evidence=NAME_None)
{
    const auto& S=M.View();
    return {Action,Subject,Evidence,S.Revision,S.RunId};
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FResourceEconomyTest,"Survivor.Model.ResourceEconomy",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FResourceEconomyTest::RunTest(const FString&)
{
    auto* D=MeterRules();
    if (!TestNotNull(TEXT("Load the configured survival rules"),D)) return false;
    auto* Signal=D->Events->FindRow<FDeskEventRow>("Static",TEXT("Meter test"));
    auto* Printer=D->Events->FindRow<FDeskEventRow>("EVT_PRINT_03",TEXT("Meter test"));
    auto* Call=D->Events->FindRow<FDeskEventRow>("Union",TEXT("Meter test"));
    auto* Choice=D->Options->FindRow<FDeskChoiceRow>("TakeSheet",TEXT("Meter test"));
    if (!TestTrue(TEXT("Demo rows"),Signal && Printer && Call && Choice && D->Item("Bread") && D->Item("Bottle"))) return false;
    FShiftModel M;
    M.Data=D;
    const auto& S=M.View();
    auto Q=[&](FName Action,FName Id=NAME_None){return MeterRequest(M,Action,Id);};
    auto Start=[&](){return M.Start(EShiftMemory::Worker,240011).bAccepted;};
    Signal->Priority=MAX_int32;
    Signal->Hour=1;
    Signal->Chance=100;
    Signal->RequireClue=NAME_None;
    Signal->TriggerCost={};
    if (!TestTrue(TEXT("Full meters before the first action"),Start() && S.Vitals.Satiety==5.f && S.Vitals.Water==5.f)) return false;
    TestTrue(TEXT("Instant actions do not charge upkeep"),M.Execute(Q("OpenBag")).bAccepted &&
        S.Hour==0 && S.Vitals.Satiety==5.f && S.Vitals.Water==5.f);
    const auto Wait=Q("Wait");
    const auto Offer=M.Preview(Wait);
    TestTrue(TEXT("Preview shows the half-point charge without mutation"),Offer.Allowed() && Offer.Hours==1 &&
        Offer.After.Satiety==4.5f && Offer.After.Water==4.5f && S.Vitals.Satiety==5.f && S.Vitals.Water==5.f);
    TestTrue(TEXT("One charge per committed hour"),M.Execute(Wait).bAccepted && !M.Execute(Wait).bAccepted &&
        S.Hour==1 && S.Vitals.Satiety==4.5f && S.Vitals.Water==4.5f);
    auto Invalid=M.Run;
    Invalid.State.Vitals.Water=4.75f;
    TestFalse(TEXT("Invalid fractional save"),M.Compatible(Invalid));
    Invalid=M.Run;
    Invalid.State.Vitals.Satiety=5.5f;
    TestFalse(TEXT("Over-cap save"),M.Compatible(Invalid));
    for (FName Id : TArray<FName>{"Bread","Bottle"})
    {
        const auto Use=Q("Use",Id);
        const auto Before=M.Preview(Use);
        TestTrue(TEXT("Instant restoration matches preview"),Before.Allowed() && M.Execute(Use).bAccepted &&
            S.Vitals.Satiety==Before.After.Satiety && S.Vitals.Water==Before.After.Water && S.Hour==1);
    }
    TestTrue(TEXT("Food and water clamp at full"),S.Vitals.Satiety==5.f && S.Vitals.Water==5.f);

    Signal->TriggerCost.Satiety=.5f;
    Signal->TriggerCost.Water=1.f;
    Signal->GrantItem="MindGauge";
    if (!TestTrue(TEXT("Extra event cost is valid"),D->CheckRules().IsEmpty() && Start())) return false;
    const auto Hour=Q("Wait");
    const auto Hit=M.Execute(Hour);
    TestTrue(TEXT("Specific event loss and direct grant settle once"),Hit.bAccepted && S.Hour==1 &&
        S.Vitals.Satiety==4.f && S.Vitals.Water==3.5f && S.bShowSanity &&
        Hit.Facts.ContainsByPredicate([](const FShiftFact& F){return F.Type==EShiftFact::SuppliesCollected && F.Id=="MindGauge";}));
    TestTrue(TEXT("No extra payment for stale input or next hour"),!M.Execute(Hour).bAccepted &&
        M.Execute(Q("Wait")).bAccepted && S.Vitals.Satiety==3.5f && S.Vitals.Water==3.f);
    Signal->TriggerCost={};
    Signal->GrantItem=NAME_None;

    // Reserve the callback for closing. A lethal loss must not also trigger the normal end.
    Printer->Hour=0;
    Printer->RequireClue=NAME_None;
    Choice->bSanityRisk=false;
    Choice->FollowUp="Union";
    Choice->FollowHour=D->EndHour;
    Call->TriggerCost.Satiety=D->Initial.Satiety-D->EndHour*D->HourlyCost.Satiety;
    const int32 Completed=M.Archive.Completed;
    if (!TestTrue(TEXT("Printer event available"),D->Item("MindGauge") && D->CheckRules().IsEmpty() && Start())) return false;
    const auto Receipt=M.Execute(Q("TakeSheet","TakeSheet"));
    TestTrue(TEXT("The reward does not replace the story"),Receipt.Feedback.Contains(Choice->Result) &&
        Receipt.Feedback.Contains(D->Item("MindGauge")->Label) && S.bShowSanity);
    if (!TestTrue(TEXT("Callback scheduled at closing"),Receipt.bAccepted &&
        S.Hour==1 && !S.Promises.IsEmpty() && M.Compatible(M.Run))) return false;
    // Reauthoring a callback cannot change a delivery the player has already scheduled.
    Call->TriggerCost={};
    Invalid=M.Run;
    if (auto* Pending=Invalid.Queue.FindByPredicate([](const FShiftDelivery& Delivery){return Delivery.Kind==EDeliveryKind::FollowUp;}))
    {
        Pending->TriggerCost.Water=.25f;
        TestFalse(TEXT("Invalid callback cost"),M.Compatible(Invalid));
        Pending->TriggerCost={};
        Pending->GrantItem="DeletedItem";
        TestFalse(TEXT("Invalid callback grant"),M.Compatible(Invalid));
    }
    for (int32 I=1;I<D->EndHour-1;++I)
        if (!TestTrue(TEXT("Wait until the final hour"),M.Execute(Q("Wait")).bAccepted)) return false;
    const auto Close=M.Execute(Q("Wait"));
    TestTrue(TEXT("Lethal callback takes priority over a regular ending"),Close.bAccepted && S.Hour==D->EndHour && S.bDead && S.bEnded &&
        M.Archive.Completed==Completed+1 && S.Promises.IsEmpty() && M.Compatible(M.Run));

    Printer->Hour=1;
    Printer->Priority=MAX_int32;
    Signal->Priority=0;
    Printer->TriggerCost.Satiety=5.f;
    TestTrue(TEXT("Lethal incoming event leaves no pending choice"),Start() && M.Execute(Q("Wait")).bAccepted &&
        S.Hour==1 && S.bDead && S.ActiveEvent.IsNone() && S.Promises.IsEmpty() && M.Compatible(M.Run));

    Printer->TriggerCost={};
    TestTrue(TEXT("Fixture valid before testing diagnostics"),D->CheckRules().IsEmpty());
    Signal->TriggerCost.Water=.25f;
    TestFalse(TEXT("Quarter points rejected"),D->CheckRules().IsEmpty());
    Signal->TriggerCost.Water=0.f;
    Signal->GrantItem="AbsentItem";
    TestFalse(TEXT("Bad event award reference"),D->CheckRules().IsEmpty());
    Signal->GrantItem=NAME_None;
    Choice->GrantItem="AbsentItem";
    TestFalse(TEXT("Bad option award reference"),D->CheckRules().IsEmpty());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPassiveMonitorTest,"Survivor.Model.PassiveMonitors",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPassiveMonitorTest::RunTest(const FString&)
{
    auto* D=MeterRules();
    if (!TestNotNull(TEXT("Configured equipment"),D)) return false;
    auto* Gauge=D->Items->FindRow<FSupplyRow>("MindGauge",TEXT("Gauge"));
    auto* Receiver=D->Items->FindRow<FSupplyRow>("GovReceiver",TEXT("Receiver"));
    if (!TestTrue(TEXT("Items are non-consumable monitors"),Gauge && Receiver && Gauge->IsPassive() && Receiver->IsPassive())) return false;
    FShiftModel M;
    M.Data=D;
    const auto& S=M.View();
    auto Q=[&](FName Action,FName Subject=NAME_None,FName Evidence=NAME_None){return MeterRequest(M,Action,Subject,Evidence);};
    auto Start=[&](int32 Answer=INDEX_NONE){return M.Start(EShiftMemory::Worker,240011,{false,Answer}).bAccepted;};
    D->CaseRules.Scenes[0].Appearances.Reset();
    D->CaseRules.Scenes[0].SuspectPercent=0;
    TestTrue(TEXT("No readings on a fresh run"),Start() && !S.bShowTrust && !S.bShowSanity);
    D->Quiz.Prize="MindGauge";
    D->RewardItem="GovReceiver";
    if (!TestTrue(TEXT("Quiz prize activates on receipt"),Start(D->Quiz.CorrectIndex) &&
        S.bShowSanity && !S.bShowTrust && S.Stock.FindRef("MindGauge")==1)) return false;
    const auto Use=Q("Use","MindGauge");
    TestTrue(TEXT("Passive device cannot be used or consumed"),!M.Preview(Use).Allowed() &&
        !M.Execute(Use).bAccepted && S.Stock.FindRef("MindGauge")==1 && S.Hour==0 && S.CommitNo==0);
    const auto* Spy=M.Run.CasePlan.Scenes[0].People.FindByPredicate([](const auto& Person){return Person.bSpy;});
    if (!Spy) return false;
    if (!TestTrue(TEXT("Correct report produces an unclaimed receiver"),M.Execute(Q("OpenBag")).bAccepted &&
        M.Execute(Q("Pin",Spy->Id,"Case.Plant.Trace.1")).bAccepted && M.Execute(Q("Report",Spy->Id)).bAccepted &&
        S.DoorStock.FindRef("GovReceiver")==1 && !S.bShowTrust)) return false;
    const auto Collect=Q("Collect");
    TestTrue(TEXT("Collection reveals both without extra time"),M.Execute(Collect).bAccepted &&
        !M.Execute(Collect).bAccepted && S.bShowTrust && S.bShowSanity && S.Hour==1);

    auto* Save=NewObject<UOfficeSave>();
    Save->Run=M.Run;
    const auto SavedMeters=S.Vitals;
    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("Serialize half points and equipment"),UGameplayStatics::SaveGameToMemory(Save,Bytes))) return false;
    auto* Reloaded=Cast<UOfficeSave>(UGameplayStatics::LoadGameFromMemory(Bytes));
    if (!TestTrue(TEXT("Valid round trip"),Reloaded && M.Compatible(Reloaded->Run))) return false;
    M.Run=Reloaded->Run;
    M.RefreshPower();
    TestTrue(TEXT("Readings reconstructed from stock"),S.bShowSanity && S.bShowTrust &&
        S.Vitals.Satiety==SavedMeters.Satiety && S.Vitals.Water==SavedMeters.Water);
    M.Run.State.Stock.Remove("MindGauge");
    M.RefreshPower();
    TestTrue(TEXT("One device lost, the other remains"),!S.bShowSanity && S.bShowTrust);
    M.Run.State.Stock.Add("GovReceiver",0);
    M.RefreshPower();
    TestTrue(TEXT("Empty stacks hide readings"),!S.bShowSanity && !S.bShowTrust);

    Receiver->InBag=1;
    TestTrue(TEXT("Sealed equipment stays inactive until unsealed"),Start() && !S.bShowTrust &&
        M.Execute(Q("OpenBag")).bAccepted && S.bShowTrust && !S.bShowSanity);
    D->bShowSanityByDefault=true;
    TestTrue(TEXT("Independent default display"),Start() && S.bShowSanity && !S.bShowTrust);
    D->bShowSanityByDefault=false;
    Receiver->bRevealSanity=true;
    Receiver->Initial=1;
    TestTrue(TEXT("One device can reveal both at startup"),Start() && S.bShowSanity && S.bShowTrust);
    TestTrue(TEXT("Equipment fixture valid"),D->CheckRules().IsEmpty());
    Gauge->Restore.Sanity=1;
    TestFalse(TEXT("Reject mixed consumable and passive item"),D->CheckRules().IsEmpty());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FResourceBandsTest,"Survivor.Model.ResourceBands",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FResourceBandsTest::RunTest(const FString&)
{
    auto* D=MeterRules();
    if (!TestNotNull(TEXT("Configured meters"),D)) return false;
    auto* Use=D->Actions->FindRow<FDeskActionRow>("Use",TEXT("Band test"));
    auto* Bread=D->Items->FindRow<FSupplyRow>("Bread",TEXT("Band test"));
    auto* Bottle=D->Items->FindRow<FSupplyRow>("Bottle",TEXT("Band test"));
    if (!TestTrue(TEXT("Meter test supplies"),Use && Bread && Bottle)) return false;
    // 30 -> 29 -> 28 -> 27 -> 30. Only the committed net change should generate cues.
    D->Initial.Sanity=D->Initial.Trust=D->LowSanity=D->LowTrust=30;
    D->Power.CriticalSanity=28;
    Use->Cost={0.f,0.f,1,1};
    Bread->Initial=3;
    Bread->Restore={};
    Bottle->Initial=1;
    Bottle->Restore={0.f,0.f,4,4};
    if (!TestTrue(TEXT("Valid band fixture"),D->CheckRules().IsEmpty())) return false;
    FShiftModel M;
    M.Data=D;
    auto Bands=[](const FShiftResult& Result)
    {
        TArray<FName> Ids;
        for (const auto& Fact : Result.Facts)
            if (Fact.Type==EShiftFact::ResourceBandEntered) Ids.Add(Fact.Id);
        return Ids;
    };
    const auto Start=M.Start(EShiftMemory::Worker,240011);
    TestTrue(TEXT("Starting on a threshold is silent"),Start.bAccepted && Bands(Start).IsEmpty());
    const auto Request=MeterRequest(M,"Use","Bread");
    const auto Low=M.Execute(Request);
    const auto LowIds=Bands(Low);
    TestTrue(TEXT("One notification per new low band"),Low.bAccepted && LowIds.Num()==2 &&
        LowIds.Contains("SanityLow") && LowIds.Contains("TrustLow"));
    const auto Rejected=M.Execute(Request);
    TestTrue(TEXT("Rejected repeat never replays a transition"),!Rejected.bAccepted && Bands(Rejected).IsEmpty());

    auto* Save=NewObject<UOfficeSave>();
    Save->Run=M.Run;
    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("Save while low"),UGameplayStatics::SaveGameToMemory(Save,Bytes))) return false;
    auto* Reloaded=Cast<UOfficeSave>(UGameplayStatics::LoadGameFromMemory(Bytes));
    if (!TestTrue(TEXT("Load while low"),Reloaded && M.Compatible(Reloaded->Run))) return false;
    M.Run=Reloaded->Run;
    M.RefreshPower();
    const auto Same=M.Execute(MeterRequest(M,"Use","Bread"));
    TestTrue(TEXT("Same band after load is silent at the critical threshold"),Same.bAccepted && Bands(Same).IsEmpty());
    const auto Critical=M.Execute(MeterRequest(M,"Use","Bread"));
    const auto CriticalIds=Bands(Critical);
    TestTrue(TEXT("Only sanity crosses the critical threshold"),Critical.bAccepted && CriticalIds.Num()==1 &&
        CriticalIds[0]=="SanityCritical");
    const auto Normal=M.Execute(MeterRequest(M,"Use","Bottle"));
    const auto NormalIds=Bands(Normal);
    TestTrue(TEXT("Recovery reports final bands once without intermediate notifications"),Normal.bAccepted &&
        NormalIds.Num()==2 && NormalIds.Contains("SanityNormal") && NormalIds.Contains("TrustNormal"));
    return true;
}
#endif
