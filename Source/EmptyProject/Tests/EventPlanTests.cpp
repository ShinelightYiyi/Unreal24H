#include "Model/ShiftModel.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"

namespace
{
UShiftSettings* SeedFixture()
{
    auto* Settings=LoadObject<UShiftSettings>(nullptr,TEXT("/Game/Survivor/Data/DA_GameSettings.DA_GameSettings"));
    if (!Settings) return nullptr;
    auto* D=DuplicateObject<UShiftSettings>(Settings,GetTransientPackage());
    for (auto* Table : {&D->Events,&D->Options,&D->Actions}) *Table=DuplicateObject<UDataTable>(Table->Get(),D);
    return D;
}

bool Play(FShiftModel& M,FName Action,FName Subject=NAME_None)
{
    const auto& S=M.View();
    return M.Execute({Action,Subject,NAME_None,S.Revision,S.RunId}).bAccepted;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEventPlanTest,"Survivor.Model.EventPlan",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FEventPlanTest::RunTest(const FString&)
{
    auto* D=SeedFixture();
    if (!TestTrue(TEXT("Seed demo settings"),D && D->Event("CatDoor") && D->CheckRules().IsEmpty())) return false;
    const auto Base=FEventPlan::Build(*D,240011);
    TestTrue(TEXT("Demo includes the cat branch"),Base.Threads.Contains("Cat"));
    bool bDifferent=false;
    for (int32 Seed=0; Seed<64; ++Seed)
    {
        auto P=FEventPlan::Build(*D,Seed);
        if (!TestTrue(TEXT("Reproducible ordered candidate lists and risk rolls"),P.Compatible(*D,Seed) &&
            P.Hours.Num()==24 && !P.Hours[0].bRandomSlot && !P.Hours[23].bRandomSlot)) return false;
        for (int32 Period=0;Period<4;++Period)
        {
            int32 Slots=0;
            for (int32 H=6*Period;H<6*Period+6;++H)
            {
                const auto& Entry=P.Hours[H];
                Slots+=Entry.bRandomSlot ? 1 : 0;
                bDifferent|=Entry.bRandomSlot!=Base.Hours[H].bRandomSlot;
                for (FName Id : Entry.Candidates)
                    TestTrue(TEXT("Only eligible hours"),Entry.bRandomSlot && D->Event(Id) && D->Event(Id)->AllowsHour(H));
            }
            TestTrue(TEXT("Four independent budgets"),Slots>=1 && Slots<=5);
        }
        TestTrue(TEXT("Fixed printer remains available"),P.Hours[3].Fixed.Contains("EVT_PRINT_03"));
    }
    TestTrue(TEXT("Different seeds change the calendar"),bDifferent);
    auto Invalid=Base;
    Invalid.Hours[23].bRandomSlot=true;
    TestFalse(TEXT("Corrupt calendar"),Invalid.Compatible(*D,240011));
    Invalid=Base;
    Invalid.Hours[3].ChoiceRolls.Add("TakeSheet",101);
    TestFalse(TEXT("Forged option result"),Invalid.Compatible(*D,240011));
    FShiftModel M;
    M.Data=D;
    M.Start(EShiftMemory::None,240011);
    TestTrue(TEXT("Short game uses the same plan"),M.Run.EventPlan.Compatible(*D,240011) && M.View().EndHour==6);
    M.Start(EShiftMemory::None,32);
    TestTrue(TEXT("Event seed does not modify the electrical seed"),M.Run.GridSeed==D->Seed);
    auto* Door=D->Events->FindRow<FDeskEventRow>("CatDoor",TEXT("Test"));
    Door->Plan.RequireEvent="Voice";
    M.Start(EShiftMemory::None,240011,{true});
    if (!TestTrue(TEXT("Missing ticket filters the fixed signal"),Play(M,"Wait") && M.Run.Seen.Contains("Static"))) return false;
    TestTrue(TEXT("Missed ancestor blocks all downstream events"),
        M.Run.EventPlan.Status(*D,M.Run,"CatDoor").Contains(TEXT("已排除")) &&
        M.Run.EventPlan.Status(*D,M.Run,"CatGift").Contains(TEXT("已排除")));
    Door->Plan.RequireEvent=NAME_None;
    Door->Plan.Periods={0,5};
    TestFalse(TEXT("Invalid periods"),D->CheckRules().IsEmpty());
    Door->Plan.Periods={2};
    Door->Plan.RequireEvent="CatReturn";
    TestFalse(TEXT("Cyclic event prerequisites"),D->CheckRules().IsEmpty());
    Door->Plan.RequireEvent=NAME_None;
    D->EventRules.Periods[1].Max=6;
    TestFalse(TEXT("Invalid budget"),D->CheckRules().IsEmpty());
    D->EventRules.Periods[1].Max=5;
    for (auto& Thread:D->EventRules.Threads) Thread.Chance=0;
    const auto Without=FEventPlan::Build(*D,240011);
    for (const auto& H:Without.Hours) TestFalse(TEXT("Inactive thread filtered at generation"),H.Candidates.Contains("CatDoor"));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEventBranchesTest,"Survivor.Model.EventBranches",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FEventBranchesTest::RunTest(const FString&)
{
    auto* D=SeedFixture();
    if (!TestTrue(TEXT("Demo choices"),D && D->Choice("CatWelcome") && D->Choice("CatDismiss"))) return false;
    FShiftModel M;
    M.Data=D;
    const auto& S=M.View();
    for (bool Welcome : {true,false})
    {
        M.Start(EShiftMemory::Worker,240011,{true});
        if (!Play(M,"OpenBag")) return false;
        bool bReloaded=false;
        for (int32 H=0;H<24;++H)
        {
            if (S.ActiveEvent=="EVT_PRINT_03" && !Play(M,"Leave","Leave")) return false;
            if (S.ActiveEvent=="CatDoor")
            {
                const FName Option=Welcome ? "CatWelcome" : "CatDismiss";
                const auto Request=FDeskRequest{D->Choice(Option)->Action,Option,NAME_None,S.Revision,S.RunId};
                if (!TestTrue(TEXT("Choice can only settle once"),M.Execute(Request).bAccepted && !M.Execute(Request).bAccepted &&
                    M.Run.EventChoices.FindRef("CatDoor")==Option)) return false;
                TestTrue(TEXT("Branch exclusion"),Welcome ? M.Run.Excluded.Contains("CatSilence") : M.Run.Excluded.Contains("CatReturn"));
                auto* Save=NewObject<UOfficeSave>();
                Save->Run=M.Run;
                TArray<uint8> Bytes;
                if (!UGameplayStatics::SaveGameToMemory(Save,Bytes)) return false;
                const auto* Copy=Cast<UOfficeSave>(UGameplayStatics::LoadGameFromMemory(Bytes));
                if (!TestTrue(TEXT("Saved plan, variables and pending branch survive"),Copy && M.Compatible(Copy->Run) &&
                    Copy->Run.StoryValues.OrderIndependentCompareEqual(M.Run.StoryValues) &&
                    Copy->Run.EventChoices.OrderIndependentCompareEqual(M.Run.EventChoices))) return false;
                M.Run=Copy->Run;
                M.RefreshPower();
                bReloaded=true;
            }
            if (S.Vitals.Satiety<=.5f && !Play(M,"Use","Bread")) return false;
            if (!Play(M,"Wait")) return false;
        }
        TestTrue(TEXT("Full game crosses all four periods"),bReloaded && S.Hour==24 && !S.bDead);
        TestTrue(TEXT("Same plan produces different branches"),M.Run.Seen.Contains("CatReturn")==Welcome &&
            M.Run.Seen.Contains("CatGift")==Welcome && M.Run.Seen.Contains("CatSilence")!=Welcome);
    }
    return true;
}
#endif
