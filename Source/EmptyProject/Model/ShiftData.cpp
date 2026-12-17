#include "Model/ShiftData.h"

void FShiftVitals::Add(const FShiftVitals& D, int32 Sign)
{
    Satiety = FMath::Clamp(Satiety + Sign * D.Satiety, 0, 100);
    Water = FMath::Clamp(Water + Sign * D.Water, 0, 100);
    Trust = FMath::Clamp(Trust + Sign * D.Trust, 0, 100);
    Sanity = FMath::Clamp(Sanity + Sign * D.Sanity, 0, 100);
}

bool FShiftVitals::CanPay(const FShiftVitals& D) const
{
    return Satiety > D.Satiety && Water >= D.Water && Trust >= D.Trust && Sanity >= D.Sanity;
}

bool FDeskActionRow::HasValidDuration() const
{
    switch (Verb)
    {
    case EDeskVerb::Wait:
    case EDeskVerb::Search:
    case EDeskVerb::Report:
        return Hours == 1;
    case EDeskVerb::Option:
        return Hours == 0 || Hours == 1;
    default:
        return Hours == 0;
    }
}

TArray<FString> UShiftSettings::CheckRules() const
{
    TArray<FString> Errors;
    auto CheckTable = [&](UDataTable* T, const UScriptStruct* Type)
    {
        if (!T || T->GetRowStruct() != Type || T->GetRowMap().IsEmpty())
            Errors.Add(Type->GetName() + TEXT(" 表为空或行类型错误"));
    };
    CheckTable(Items, FSupplyRow::StaticStruct());
    CheckTable(Actions, FDeskActionRow::StaticStruct());
    CheckTable(Characters, FPersonRow::StaticStruct());
    CheckTable(Clues, FCaseClueRow::StaticStruct());
    CheckTable(Events, FDeskEventRow::StaticStruct());
    CheckTable(Options, FDeskChoiceRow::StaticStruct());
    if (!Errors.IsEmpty()) return Errors;

    auto Valid = [](const FShiftVitals& V)
    {
        for (int32 Value : {V.Satiety,V.Water,V.Trust,V.Sanity})
            if (Value < 0 || Value > 100) return false;
        return true;
    };
    if (EndHour < 1 || EndHour > 24 || !Valid(Initial) || !Initial.Satiety || !Valid(HourlyCost)
        || !FMath::IsWithinInclusive(LowTrust,0,100) || !FMath::IsWithinInclusive(DryBelow,0,100))
        Errors.Add(TEXT("请检查终点、资源初值、每小时消耗与阈值"));
    if (!Clue(BagClue) || !Item(RewardItem)) Errors.Add(TEXT("基础纸联或奖励物资 ID 无效"));
    for (FName Id : HourlyClues)
        if (!Id.IsNone() && !Clue(Id)) Errors.Add(TEXT("例行材料不存在  ") + Id.ToString());
    for (FName Id : Items->GetRowNames())
    {
        const auto& R = *Item(Id);
        if (R.Initial < 0 || R.InBag < 0 || !Valid(R.Restore)) Errors.Add(TEXT("物资数值无效  ") + Id.ToString());
    }
    int32 TargetCount = 0, FirstCount = 0;
    for (FName Id : Characters->GetRowNames())
    {
        const auto& R = *Person(Id);
        TargetCount += R.bTarget;
        FirstCount += R.bOnFirstCard;
        if (!Clue(R.VerifyClue) || !Clue(R.SearchClue) || !Clue(R.LockerClue))
            Errors.Add(TEXT("人物缺失调查材料  ") + Id.ToString());
    }
    if (!TargetCount || !FirstCount) Errors.Add(TEXT("需要目标及初始可见人物"));
    for (FName Id : Clues->GetRowNames())
    {
        const auto& R = *Clue(Id);
        if (R.SourceId.IsNone()) Errors.Add(TEXT("缺少来源  ") + Id.ToString());
        for (FName P : R.Supports) if (!Person(P)) Errors.Add(TEXT("材料关联人物不存在  ") + Id.ToString());
    }
    TSet<EDeskVerb> Verbs;
    bool bCanWaitOneHour = false;
    for (FName Id : Actions->GetRowNames())
    {
        const auto& R = *Action(Id);
        if (!R.HasValidDuration())
            Errors.Add(TEXT("DT_Actions 行动时长无效，等待、搜查和举报固定 1 小时，事件选项可选 0 或 1，其他行动即时  ") + Id.ToString());
        if (!Valid(R.Cost) || R.MinTrust < 0 || R.MinTrust > 100)
            Errors.Add(TEXT("DT_Actions 行动成本或信任要求无效  ") + Id.ToString());
        Verbs.Add(R.Verb);
        if (R.Verb == EDeskVerb::Wait && R.HasValidDuration() && R.Unrestricted())
            bCanWaitOneHour = true;
    }
    if (!bCanWaitOneHour) Errors.Add(TEXT("需保留一项无需记忆、无额外成本的单小时等待，避免最后一小时无法交班"));
    for (auto V : {EDeskVerb::OpenBag, EDeskVerb::UseItem, EDeskVerb::Pin, EDeskVerb::Verify, EDeskVerb::Report})
        if (!Verbs.Contains(V)) Errors.Add(TEXT("缺少基础行动  ") + StaticEnum<EDeskVerb>()->GetNameStringByValue(int64(V)));
    for (FName Id : Options->GetRowNames())
    {
        const auto& R = *Choice(Id);
        if (!Action(R.Action) || Action(R.Action)->Verb != EDeskVerb::Option ||
            (!R.GrantClue.IsNone() && !Clue(R.GrantClue)) ||
            (!R.FollowUp.IsNone() && (!Event(R.FollowUp) || !Event(R.FollowUp)->Choices.IsEmpty()
              || Event(R.FollowUp)->Hour != -1 || R.FollowHour > EndHour || R.FollowHour < 1)))
            Errors.Add(TEXT("选项的行动、材料或后续无效  ") + Id.ToString());
    }
    for (FName Id : Events->GetRowNames())
    {
        const auto& R = *Event(Id);
        if (R.Hour < -1 || R.Hour >= EndHour || (R.Hour == -1 && !R.Choices.IsEmpty()))
            Errors.Add(TEXT("DT_Events 普通事件必须在终点前，-1 只用于无选项回访  ") + Id.ToString());
        if (R.Chance < 0 || R.Chance > 100 ||
            (!R.RequireClue.IsNone() && !Clue(R.RequireClue)) || (!R.GrantClue.IsNone() && !Clue(R.GrantClue)))
            Errors.Add(TEXT("DT_Events 概率或线索引用无效  ") + Id.ToString());
        bool bExit = R.Choices.IsEmpty();
        for (FName Key : R.Choices)
        {
            const auto* C = Choice(Key);
            if (!C || !Action(C->Action)) { Errors.Add(TEXT("缺少事件选项  ") + Key.ToString()); continue; }
            const auto& A = *Action(C->Action);
            if (!A.Hours && A.Unrestricted()) bExit = true;
            if (!C->FollowUp.IsNone() && int64(R.Hour) + A.Hours > C->FollowHour)
                Errors.Add(TEXT("回访可能早于完成时间  ") + Key.ToString());
        }
        if (!bExit) Errors.Add(TEXT("事件需保留一个免费退出选项  ") + Id.ToString());
    }
    return Errors;
}
