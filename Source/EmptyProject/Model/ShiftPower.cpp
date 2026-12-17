#include "Model/ShiftPower.h"

bool FPowerRules::IsValid() const
{
    return FMath::IsWithinInclusive(CriticalSanity, 0, 100) &&
        FMath::IsWithinInclusive(DarkSanityCost, 0, 100) &&
        FMath::IsWithinInclusive(StepVolts, 1, 50) &&
        NominalVolts > 4 * StepVolts && NominalVolts <= 1000;
}

bool FShiftPower::Unbalanced() const
{
    for (int32 Step : Steps)
        if (Step < -1 || Step > 1) return true;
    return false;
}

bool FShiftPower::IsValid(const FPowerRules& Rules) const
{
    if (!Rules.IsValid() || (bBlackout && !Unbalanced())) return false;
    for (int32 Step : Steps)
        if (!FMath::IsWithinInclusive(Step, -3, 3)) return false;
    return true;
}

bool FShiftPower::CanAdjust(int32 Line, int32 Direction) const
{
    return Line >= 0 && Line < int32(UE_ARRAY_COUNT(Steps)) &&
        (Direction == 1 || Direction == -1) && FMath::IsWithinInclusive(Steps[Line] + Direction, -3, 3);
}

bool FShiftPower::Adjust(int32 Line, int32 Direction)
{
    if (!CanAdjust(Line, Direction)) return false;
    Steps[Line] += Direction;
    if (!Unbalanced()) bBlackout = false;
    return true;
}

void FShiftPower::Advance(int32 Seed, int32 Hour, bool bRollNew)
{
    // The caller charges darkness for the hour just spent. Only old deviations may trip the breaker.
    bBlackout = Unbalanced();
    if (!bRollNew) return;

    const uint32 Key = HashCombine(uint32(Seed) ^ 0x504F5752u, uint32(Hour));
    const int32 FirstFault = Hour == 1 ? FRandomStream(int32(Key)).RandRange(0, 2) : INDEX_NONE;
    for (int32 Line = 0; Line < int32(UE_ARRAY_COUNT(Steps)); ++Line)
    {
        FRandomStream Dice(int32(HashCombine(Key, uint32(Line))));
        int32& Step = Steps[Line];
        const int32 Sign = Line == FirstFault && Step != 0 ? FMath::Sign(Step) : (Dice.RandRange(0, 1) ? 1 : -1);
        const int32 Delta = Sign * (Line == FirstFault ? 2 : Dice.RandRange(1, 2));
        // Persist each fault on its original side until the player intervenes.
        Step = FMath::Clamp(Step + Delta, Step > 1 ? 2 : -3, Step < -1 ? -2 : 3);
    }
}

FPowerReadout FShiftPower::Read(int32 Seed, int32 Hour, int32 Sanity, const FPowerRules& Rules) const
{
    FPowerReadout Out;
    for (int32 Step : Steps) Out.Volts.Add(Rules.NominalVolts + Step * Rules.StepVolts);
    Out.bWarning = Unbalanced();
    Out.bBlackout = bBlackout;
    Out.bDistorted = Sanity < Rules.CriticalSanity;
    if (Out.bDistorted)
    {
        // A fixed bias for this hour follows actual adjustments and survives re-opening the panel.
        FRandomStream Bias(int32(HashCombine(uint32(Seed) ^ 0x42494153u, uint32(Hour))));
        const int32 Line = Bias.RandRange(0, 2);
        Out.Volts[Line] += Bias.RandRange(0, 1) ? Rules.StepVolts : -Rules.StepVolts;
    }
    return Out;
}
