#include "Model/ShiftPower.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOfficePowerGridTest, "Survivor.Model.PowerGrid",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FOfficePowerGridTest::RunTest(const FString&)
{
    const FPowerRules Rules;
    FShiftPower Grid;
    TestTrue(TEXT("initial grid"), Grid.IsValid(Rules) && !Grid.bBlackout);
    TestFalse(TEXT("no line four"), Grid.Adjust(3, 1));
    TestFalse(TEXT("single step only"), Grid.Adjust(0, 2));
    TestFalse(TEXT("zero direction"), Grid.CanAdjust(1, 0));
    Grid.Adjust(0, 1);
    Grid.Adjust(1, -1);
    const auto Limits = Grid.Read(1, 0, 100, Rules);
    TestTrue(TEXT("both safety limits inclusive"), !Limits.bWarning &&
        Limits.Volts == TArray<int32>{225, 215, 220});
    Grid.Adjust(0, 1);
    Grid.Adjust(1, -1);
    TestTrue(TEXT("opposite faults do not cancel"), Grid.Read(1, 0, 100, Rules).bWarning && !Grid.bBlackout);
    TestTrue(TEXT("limits stop adjustment at three steps"), Grid.Adjust(0, 1) && Grid.Adjust(1, -1) &&
        !Grid.Adjust(0, 1) && !Grid.Adjust(1, -1));
    Grid.Adjust(0, -1);
    Grid.Adjust(1, 1);
    Grid.Advance(1, 1, false);
    TestTrue(TEXT("unresolved imbalance trips at crossing"), Grid.bBlackout);
    Grid.Adjust(0, -1);
    TestTrue(TEXT("partial repair stays dark"), Grid.bBlackout);
    Grid.Adjust(1, 1);
    TestTrue(TEXT("last repair restores immediately"), !Grid.bBlackout && !Grid.Read(1, 1, 100, Rules).bWarning);
    Grid.Advance(1, 2, false);
    TestTrue(TEXT("closing does not roll new faults"), Grid.Read(1, 2, 100, Rules).Volts == Limits.Volts);

    for (int32 Seed = 0; Seed < 32; ++Seed)
    {
        FShiftPower A;
        A.Advance(Seed, 1);
        const auto First = A.Read(Seed, 1, Rules.CriticalSanity, Rules);
        TestTrue(TEXT("first-hour warning grants time to repair"), First.bWarning && !First.bBlackout && !First.bDistorted);
        const auto Misread = A.Read(Seed, 1, Rules.CriticalSanity - 1, Rules);
        TestTrue(TEXT("only the gauge changes"), Misread.bDistorted && Misread.Volts != First.Volts &&
            Misread.bWarning == First.bWarning && Misread.bBlackout == First.bBlackout);
        TestTrue(TEXT("no re-roll on inspection"), A.Read(Seed, 1, 0, Rules).Volts == Misread.Volts);
        TestTrue(TEXT("clarity restores real values"), A.Read(Seed, 1, 100, Rules).Volts == First.Volts);

        FShiftPower Unrepaired = A;
        for (int32 Line = 0; Line < 3; ++Line)
        {
            const int32 Delta = First.Volts[Line] - Rules.NominalVolts;
            if (FMath::Abs(Delta) > Rules.StepVolts)
                A.Adjust(Line, Delta > 0 ? -1 : 1);
        }
        A.Advance(Seed, 2);
        TestFalse(TEXT("repair before next crossing prevents blackout"), A.bBlackout);
        Unrepaired.Advance(Seed, 2);
        Unrepaired.Advance(Seed, 3);
        TestTrue(TEXT("random drift cannot repair old faults"), Unrepaired.bBlackout && Unrepaired.IsValid(Rules));
        FShiftPower Replay;
        for (int32 Hour = 1; Hour <= 3; ++Hour) Replay.Advance(Seed, Hour);
        TestTrue(TEXT("independent of number of readings"), Replay.Read(Seed, 3, 100, Rules).Volts ==
            Unrepaired.Read(Seed, 3, 100, Rules).Volts);
        const auto Blackout = Unrepaired.Read(Seed, 3, 100, Rules);
        for (int32 Line = 0; Line < 3; ++Line)
        {
            const int32 Start = First.Volts[Line] - Rules.NominalVolts;
            const int32 Now = Blackout.Volts[Line] - Rules.NominalVolts;
            if (FMath::Abs(Start) > Rules.StepVolts)
                TestTrue(TEXT("each old fault persists"), Now * FMath::Sign(Start) > Rules.StepVolts);
            for (int32 Offset = FMath::Abs(Now); Offset > Rules.StepVolts; Offset -= Rules.StepVolts)
                Unrepaired.Adjust(Line, Now > 0 ? -1 : 1);
        }
        TestFalse(TEXT("extended blackout can still be repaired"), Unrepaired.bBlackout);
    }

    FPowerRules Bad = Rules;
    Bad.StepVolts = 0;
    TestFalse(TEXT("invalid zero step"), Bad.IsValid());
    Grid.bBlackout = true;
    TestFalse(TEXT("invalid save cannot be dark with healthy lines"), Grid.IsValid(Rules));
    return true;
}
#endif
