#include "Model/StoryVariables.h"
#include "Model/ShiftModel.h"

namespace
{
using EType = EStoryType;
using ESource = EStorySource;
using ECompare = EStoryCompare;
using EOp = EStoryOp;

const FStoryVariable* FindVariable(const UShiftSettings& Data, FName Key)
{
    return Data.StoryVariables.FindByPredicate([Key](const FStoryVariable& V){ return V.Id == Key; });
}

bool IsNumber(EType Type)
{
    return Type == EType::Integer || Type == EType::Decimal;
}

// Fixed-point arithmetic keeps repeated decimal changes and equality checks exact after a reload.
constexpr int64 StoryScale = 1000000;

bool ReadNumber(EType Type, const FString& Literal, int64& Out)
{
    const bool Negative = Literal.StartsWith(TEXT("-"));
    int32 I = Negative ? 1 : 0;
    int64 Whole = 0;
    const int32 Start = I;
    for (; I < Literal.Len() && Literal[I] != '.'; ++I)
    {
        const int32 Digit = Literal[I] - '0';
        if (Digit < 0 || Digit > 9) return false;
        Whole = Whole * 10 + Digit;
        if (Whole > int64(MAX_int32) + 1) return false;
    }
    if (I == Start) return false;
    int64 Value = Whole * StoryScale;
    if (I < Literal.Len())
    {
        if (Type != EType::Decimal || ++I == Literal.Len()) return false;
        int64 Place = StoryScale;
        for (; I < Literal.Len(); ++I)
        {
            Place /= 10;
            const int32 Digit = Literal[I] - '0';
            if (!Place || Digit < 0 || Digit > 9) return false;
            Value += Place * Digit;
        }
    }
    Out = Negative ? -Value : Value;
    return Out >= int64(MIN_int32) * StoryScale && Out <= int64(MAX_int32) * StoryScale;
}

FString WriteNumber(int64 Value)
{
    if (Value % StoryScale == 0) return FString::FromInt(int32(Value / StoryScale));
    const int64 Magnitude = FMath::Abs(Value);
    FString Text = FString::Printf(TEXT("%s%lld.%06d"), Value < 0 ? TEXT("-") : TEXT(""),
        Magnitude / StoryScale, int32(Magnitude % StoryScale));
    while (Text.EndsWith(TEXT("0"))) Text.LeftChopInline(1);
    return Text;
}

bool StoryBounds(const FStoryVariable& V, int64& Low, int64& High)
{
    return ReadNumber(V.Type, V.Min, Low) && ReadNumber(V.Type, V.Max, High) && Low <= High;
}

bool IsBoolean(const FString& Value)
{
    return Value.Equals(TEXT("true"), ESearchCase::IgnoreCase) || Value.Equals(TEXT("false"), ESearchCase::IgnoreCase);
}

bool ValidValue(const FStoryVariable& V, const FString& Value)
{
    int64 Number, Low, High;
    switch (V.Type)
    {
    case EType::Boolean: return IsBoolean(Value);
    case EType::Integer:
    case EType::Decimal:
        return StoryBounds(V, Low, High) && ReadNumber(V.Type, Value, Number) && Number >= Low && Number <= High;
    case EType::Enum:
        return V.Choices.ContainsByPredicate([&](const FString& Choice){ return Choice.Equals(Value, ESearchCase::CaseSensitive); });
    case EType::Text: return true;
    default: return false;
    }
}

bool ValidChange(const FStoryVariable* V, const FStoryChange& Change)
{
    if (!V) return false;
    if (Change.Op == EOp::Set) return ValidValue(*V, Change.Value);
    int64 Amount;
    return (Change.Op == EOp::Add || Change.Op == EOp::Subtract) &&
        IsNumber(V->Type) && ReadNumber(V->Type, Change.Value, Amount) && Amount >= 0;
}

bool ValidCondition(const UShiftSettings& Data, const FStoryCondition& C)
{
    if (C.Compare > ECompare::GreaterEqual) return false;
    const bool Equality = C.Compare == ECompare::Equal || C.Compare == ECompare::NotEqual;
    int64 Number;
    switch (C.Source)
    {
    case ESource::Variable:
    {
        const auto* V = FindVariable(Data, C.Key);
        return V && (Equality || IsNumber(V->Type)) && ValidValue(*V, C.Value);
    }
    case ESource::Satiety:
    case ESource::Water:
        return ReadNumber(EType::Decimal, C.Value, Number) && Number >= 0 && Number <= 5 * StoryScale &&
            Number % (StoryScale / 2) == 0;
    case ESource::Sanity:
    case ESource::Trust:
        return ReadNumber(EType::Integer, C.Value, Number) && Number >= 0 && Number <= 100 * StoryScale;
    case ESource::Stock: return Data.Item(C.Key) && ReadNumber(EType::Integer, C.Value, Number) && Number >= 0;
    case ESource::Clue: return Data.CaseClueIds().Contains(C.Key) && Equality && IsBoolean(C.Value);
    case ESource::Power: return Equality && IsBoolean(C.Value);
    default: return false;
    }
}

bool TestCondition(const UShiftSettings& Data, const FShiftRun& Run, const FStoryCondition& C)
{
    const auto& S = Run.State;
    int64 Actual = 0, Target = 0;
    const auto TestFlag = [&](bool Flag)
    {
        const bool Equal = Flag == C.Value.Equals(TEXT("true"), ESearchCase::IgnoreCase);
        return C.Compare == ECompare::Equal ? Equal : !Equal;
    };
    switch (C.Source)
    {
    case ESource::Variable:
    {
        const auto* V = FindVariable(Data, C.Key);
        const auto* Value = Run.StoryValues.Find(C.Key);
        if (!V || !Value) return false;
        if (V->Type == EType::Boolean) return TestFlag(Value->Equals(TEXT("true"), ESearchCase::IgnoreCase));
        if (!IsNumber(V->Type)) return Value->Equals(C.Value, ESearchCase::CaseSensitive) == (C.Compare == ECompare::Equal);
        if (!ReadNumber(V->Type, *Value, Actual)) return false;
        break;
    }
    case ESource::Satiety: Actual = int64(S.Vitals.Satiety * StoryScale); break;
    case ESource::Water: Actual = int64(S.Vitals.Water * StoryScale); break;
    case ESource::Sanity: Actual = S.Vitals.Sanity * StoryScale; break;
    case ESource::Trust: Actual = S.Vitals.Trust * StoryScale; break;
    case ESource::Stock: Actual = S.Stock.FindRef(C.Key) * StoryScale; break;
    case ESource::Clue: return TestFlag(S.Evidence.Contains(C.Key));
    case ESource::Power: return TestFlag(!Run.Grid.bBlackout);
    default: return false;
    }
    if (!ReadNumber(EType::Decimal, C.Value, Target)) return false;
    switch (C.Compare)
    {
    case ECompare::Equal: return Actual == Target;
    case ECompare::NotEqual: return Actual != Target;
    case ECompare::Less: return Actual < Target;
    case ECompare::LessEqual: return Actual <= Target;
    case ECompare::Greater: return Actual > Target;
    case ECompare::GreaterEqual: return Actual >= Target;
    default: return false;
    }
}
}

void FStoryVariables::Validate(const UShiftSettings& Data, TArray<FString>& Errors)
{
    TSet<FName> Ids;
    for (const auto& V : Data.StoryVariables)
    {
        const FString Name = V.Id.ToString();
        if (V.Id.IsNone() || Name.TrimStartAndEnd() != Name || Ids.Contains(V.Id))
            Errors.Add(TEXT("任务变量 ID 为空、带首尾空白或重复  ") + Name);
        Ids.Add(V.Id);
        if (V.Type == EType::Enum)
        {
            TSet<FString> Options;
            for (const auto& Value : V.Choices)
            {
                if (Value.TrimStartAndEnd().IsEmpty() || Options.Contains(Value))
                    Errors.Add(TEXT("任务变量的枚举项为空或重复  ") + Name);
                Options.Add(Value);
            }
        }
        if (!ValidValue(V, V.Initial)) Errors.Add(TEXT("任务变量的初值、类型或取值范围无效  ") + Name);
    }
    const auto CheckChanges = [&](const FString& Origin, const TArray<FStoryChange>& Changes)
    {
        for (int32 I = 0; I < Changes.Num(); ++I)
            if (!ValidChange(FindVariable(Data, Changes[I].Key), Changes[I]))
                Errors.Add(FString::Printf(TEXT("%s  第 %d 项变量修改无效  %s"), *Origin, I + 1, *Changes[I].Key.ToString()));
    };
    if (Data.Events)
        for (FName Id : Data.Events->GetRowNames())
        {
            const auto& E = *Data.Event(Id);
            for (int32 I = 0; I < E.Conditions.Num(); ++I)
                if (!ValidCondition(Data, E.Conditions[I]))
                    Errors.Add(FString::Printf(TEXT("事件 %s  第 %d 项条件的来源、比较或值无效"), *Id.ToString(), I + 1));
            CheckChanges(TEXT("事件 ") + Id.ToString(), E.Changes);
        }
    if (Data.Options)
        for (FName Id : Data.Options->GetRowNames()) CheckChanges(TEXT("选项 ") + Id.ToString(), Data.Choice(Id)->Changes);
}

void FStoryVariables::Initialize(const UShiftSettings& Data, TMap<FName,FString>& Values)
{
    Values.Reset();
    for (const auto& V : Data.StoryVariables) Values.Add(V.Id, V.Initial);
}

bool FStoryVariables::Compatible(const UShiftSettings& Data, const TMap<FName,FString>& Values)
{
    if (Values.Num() != Data.StoryVariables.Num()) return false;
    for (const auto& V : Data.StoryVariables)
    {
        const auto* Value = Values.Find(V.Id);
        if (!Value || !ValidValue(V, *Value)) return false;
    }
    return true;
}

bool FStoryVariables::ValidChanges(const UShiftSettings& Data, const TArray<FStoryChange>& Changes)
{
    for (const auto& Change : Changes)
        if (!ValidChange(FindVariable(Data, Change.Key), Change)) return false;
    return true;
}

bool FStoryVariables::ValidConditionFor(const UShiftSettings& Data,const FStoryCondition& Condition)
{
    return ValidCondition(Data,Condition);
}

bool FStoryVariables::Matches(const UShiftSettings& Data, const FShiftRun& Run, const FDeskEventRow& Event, FString* Reason)
{
    return Matches(Data,Run,Event.Conditions,Event.bAnyCondition,Reason);
}

bool FStoryVariables::Matches(const UShiftSettings& Data,const FShiftRun& Run,const TArray<FStoryCondition>& Tests,
    bool bAny,FString* Reason)
{
    if (Reason) Reason->Reset();
    if (Tests.IsEmpty()) return true;
    for (int32 I = 0; I < Tests.Num(); ++I)
    {
        const auto& C = Tests[I];
        const bool Pass = ValidCondition(Data, C) && TestCondition(Data, Run, C);
        if (bAny && Pass) return true;
        if (!bAny && !Pass)
        {
            if (Reason) *Reason = FString::Printf(TEXT("第 %d 项条件未满足  %s"), I + 1, C.Key.IsNone() ? TEXT("") : *C.Key.ToString());
            return false;
        }
    }
    if (bAny && Reason) *Reason = TEXT("所有备选条件均未满足");
    return !bAny;
}

void FStoryVariables::Apply(const UShiftSettings& Data, TMap<FName,FString>& Values, const TArray<FStoryChange>& Changes)
{
    for (const auto& Change : Changes)
    {
        FString* Value = Values.Find(Change.Key);
        const auto* V = FindVariable(Data, Change.Key);
        if (!Value || !ValidChange(V, Change)) continue;
        if (Change.Op == EStoryOp::Set)
        {
            *Value = Change.Value;
            continue;
        }
        int64 Current, Amount, Low, High;
        if (StoryBounds(*V, Low, High) && ReadNumber(V->Type, *Value, Current) && ReadNumber(V->Type, Change.Value, Amount))
            *Value = WriteNumber(FMath::Clamp(Change.Op == EStoryOp::Add ? Current + Amount : Current - Amount, Low, High));
    }
}
