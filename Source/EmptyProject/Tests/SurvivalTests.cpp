#include "Model/ShiftModel.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurvivalDayTest, "Survivor.Model.SurvivalDay",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSurvivalDayTest::RunTest(const FString&)
{
    FShiftModel M;
    M.Data = LoadObject<UShiftSettings>(nullptr, TEXT("/Game/Survivor/Data/DA_GameSettings.DA_GameSettings"));
    if (!TestNotNull(TEXT("demo settings"), M.Data) ||
        !TestTrue(TEXT("valid demo rules"), M.Data->CheckRules().IsEmpty())) return false;
    const auto& S = M.View();
    const auto& Quiz = M.Data->Quiz;
    const auto* Prize = M.Data->Item(Quiz.Prize);
    if (!TestNotNull(TEXT("quiz prize"), Prize)) return false;
    const auto Start = [&](FShiftOpening Opening)
    {
        return M.Start(EShiftMemory::None, 240011, Opening).bAccepted && S.Hour == 0 && M.Compatible(M.Run);
    };
    if (!TestTrue(TEXT("default opening starts a six-hour demo"),
        M.Start(EShiftMemory::None, 240011).bAccepted && !S.bFullDay && S.EndHour == 6 && M.Compatible(M.Run))) return false;
    auto Mismatched = M.Run;
    Mismatched.State.bFullDay = true;
    TestFalse(TEXT("a six-hour save cannot claim a full day"), M.Compatible(Mismatched));
    TestEqual(TEXT("skipping does not award supplies"), S.Stock.FindRef(Quiz.Prize), Prize->Initial);
    FShiftOpening Opening;
    Opening.Answer = Quiz.CorrectIndex == 0 ? 1 : 0;
    TestTrue(TEXT("wrong answer still starts without prize"),
        Start(Opening) && S.Stock.FindRef(Quiz.Prize) == Prize->Initial);

    auto Do = [&](FName Action, FName Subject = NAME_None, FName Evidence = NAME_None)
    {
        const auto Result = M.Execute({Action, Subject, Evidence, S.Revision, S.RunId});
        if (!Result.bAccepted)
            AddError(FString::Printf(TEXT("%02d:00 %s rejected: %s"), S.Hour, *Action.ToString(), *Result.Reason));
        return Result.bAccepted;
    };

    // A receipt can arrive at closing, but a physical parcel would require a playable hour.
    const auto* Plant=M.Run.CasePlan.Scenes.FindByPredicate([](const auto& Scene){return Scene.Id=="Plant";});
    if (!TestNotNull(TEXT("Generated power plant"),Plant)) return false;
    const auto* Target=Plant->People.FindByPredicate([](const auto& P){return P.bSpy;});
    if (!TestNotNull(TEXT("Generated spy"),Target)) return false;
    const FName Spy=Target->Id;
    const FName First=FCasePlan::PersonId("Plant",1);
    const FName Reply(*(First.ToString()+TEXT(".Verify")));
    const FName Lead=FCaseFiles::LeadId("Plant",0);
    if (!Do("OpenBag") || !Do("Verify",NAME_None,Lead) || !Do("Wait") || !Do("Wait") || !Do("Pin",Spy,Lead)) return false;
    M.Run.State.Hour = S.EndHour - 1;
    const int32 StockAtClose = S.Stock.FindRef(M.Data->RewardItem);
    const auto Closing = M.Execute({"Report",Spy,NAME_None,S.Revision,S.RunId});
    TestTrue(TEXT("six-hour closing confirms without dispatching a parcel"),Closing.bAccepted && S.bEnded &&
        S.CorrectReports()==1 && S.DoorStock.IsEmpty() && S.Stock.FindRef(M.Data->RewardItem)==StockAtClose &&
        !Closing.Facts.ContainsByPredicate([](const FShiftFact& F){return F.Type==EShiftFact::SuppliesDelivered;}));

    // Repeat the same investigation and maintenance route, changing only whether the player eats.
    Opening.bFullDay = true;
    Opening.Answer = Quiz.CorrectIndex;
    for (bool bEat : {true, false})
    {
        if (!TestTrue(TEXT("full day starts with one prize"),
            Start(Opening) && S.bFullDay && S.EndHour == 24 && S.Stock.FindRef(Quiz.Prize) == Prize->Initial + 1)) return false;
        if (!Do("OpenBag") || !Do("Verify",NAME_None,Lead)) return false;
        TestEqual(TEXT("opening the bag preserves the prize"), S.Stock.FindRef(Quiz.Prize), Prize->Initial + Prize->InBag + 1);

        bool bFed = false, bDrank = false, bAdjusted = false;
        for (int32 Hour = 0; Hour < 24 && !S.bEnded; ++Hour)
        {
            if (Hour == 1 && !Do("Verify",First)) return false;
            if (Hour == 2 && (!Do("Pin",First,Reply) || !Do("Pin",Spy,Lead))) return false;
            if (Hour == 3 && (!Do("Collect") || !Do("Leave","Leave"))) return false;
            if (S.ActiveEvent=="CatDoor" && !Do("CatDismiss","CatDismiss")) return false;
            if (!TestTrue(TEXT("all three gauges readable"), S.Power.Volts.Num() == 3 && !S.Power.bDistorted)) return false;
            const FName Lines[] = {"Line1", "Line2", "Line3"};
            const auto& Rules = M.Data->Power;
            for (int32 I = 0; I < 3; ++I)
            {
                const int32 Steps = (S.Power.Volts[I] - Rules.NominalVolts) / Rules.StepVolts;
                for (int32 N = FMath::Abs(Steps); N > 1; --N)
                {
                    if (!Do("AdjustVoltage", Lines[I], Steps > 0 ? "Lower" : "Raise")) return false;
                    bAdjusted = true;
                }
            }
            if (bEat && S.Vitals.Satiety <= M.Data->HourlyCost.Satiety && S.Stock.FindRef("Bread") > 0)
            {
                const float Before = S.Vitals.Satiety;
                if (!Do("Use","Bread")) return false;
                bFed = TestTrue(TEXT("bread restores satiety"), S.Vitals.Satiety > Before);
            }
            if (S.Vitals.Water <= M.Data->HourlyCost.Water && S.Stock.FindRef("Bottle") > 0)
            {
                const float Before = S.Vitals.Water;
                if (!Do("Use","Bottle")) return false;
                bDrank = TestTrue(TEXT("water restores hydration"), S.Vitals.Water > Before);
            }
            TestTrue(TEXT("free maintenance before action"), S.Hour == Hour && !S.Power.bWarning && !S.Power.bBlackout);
            if (!(Hour == 2 ? Do("Report",Spy) : Do("Wait"))) return false;
            if (!TestTrue(TEXT("one hour, powered and saveable"), S.Hour == Hour + 1 && !S.Power.bBlackout &&
                M.Compatible(M.Run))) return false;
        }
        TestTrue(TEXT("case progressed during survival"), S.MatchedClues.Num() == 2 && S.CorrectReports() == 1 && bAdjusted);
        if (bEat)
            TestTrue(TEXT("fed and hydrated through midnight"), bFed && bDrank && S.Hour == 24 &&
                S.bEnded && !S.bDead && S.Vitals.Satiety > 0 && S.Vitals.Water > 0);
        else
            TestTrue(TEXT("unused food cannot prevent starvation"), S.bEnded && S.bDead && S.Hour < 24 &&
                S.Vitals.Satiety == 0 && S.Stock.FindRef("Bread") > 0);
    }
    return true;
}
#endif
