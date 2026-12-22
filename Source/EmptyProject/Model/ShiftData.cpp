#include "Model/ShiftData.h"

bool FShiftVitals::ValidMeter(float Value, float Limit)
{
    return FMath::IsFinite(Value) && Value>=0.f && Value<=Limit && FMath::Frac(Value*2.f)==0.f;
}

bool FShiftVitals::IsValid() const
{
    return ValidMeter(Satiety) && ValidMeter(Water) &&
        FMath::IsWithinInclusive(Trust,0,100) && FMath::IsWithinInclusive(Sanity,0,100);
}

void FShiftVitals::Add(const FShiftVitals& D, int32 Sign, const FShiftVitals& Limits)
{
    Satiety = FMath::Clamp(Satiety + Sign * D.Satiety, 0.f, Limits.Satiety);
    Water = FMath::Clamp(Water + Sign * D.Water, 0.f, Limits.Water);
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
    case EDeskVerb::Rest:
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

    if (EndHour < 1 || EndHour > 24 || !Initial.IsValid() || !Initial.Satiety || !Initial.Water || !HourlyCost.IsValid()
        || !FMath::IsWithinInclusive(LowTrust,0,100) || !FShiftVitals::ValidMeter(DryBelow,Initial.Water))
        Errors.Add(TEXT("检查班次及资源。食水满值 0.5–5，每小时消耗 0–5，按半格填写。缺水阈值不可超过水分满值。"));
    if (!Power.IsValid() || !FMath::IsWithinInclusive(MatchSanity,0,100) || !FMath::IsWithinInclusive(RestSanity,0,100) ||
        !FMath::IsWithinInclusive(LowSanity,Power.CriticalSanity,100) ||
        !FMath::IsWithinInclusive(LowFailPercent,0,100) || !FMath::IsWithinInclusive(CriticalFailPercent,LowFailPercent,100))
        Errors.Add(TEXT("检查电压、理智奖励、风险阈值与失败率"));
    if (Quiz.Seconds < 0 || Quiz.Seconds > 120 || (Quiz.Seconds && (Quiz.Prompt.IsEmpty() ||
        Quiz.Answers.Num()<2 || !Quiz.Answers.IsValidIndex(Quiz.CorrectIndex) || !Item(Quiz.Prize) ||
        Quiz.Answers.ContainsByPredicate([](const FString& Answer){ return Answer.IsEmpty(); }))))
        Errors.Add(TEXT("请检查抢答时间、题目、备选答案、正确选项序号与奖品"));
    if (!Clue(BagClue) || !Item(RewardItem)) Errors.Add(TEXT("基础纸联或奖励物资 ID 无效"));
    for (FName Id : HourlyClues)
        if (!Id.IsNone() && !Clue(Id)) Errors.Add(TEXT("例行材料不存在  ") + Id.ToString());
    int64 PossibleReports=Characters->GetRowMap().Num();
    for (const auto& Scene:CaseRules.Scenes) PossibleReports+=FMath::Max(Scene.Spies,0);
    for (FName Id : Items->GetRowNames())
    {
        const auto& R = *Item(Id);
        if (R.Initial < 0 || R.InBag < 0 || !R.Restore.IsValid()) Errors.Add(TEXT("物资数值无效  ") + Id.ToString());
        if (R.IsPassive() && !R.Restore.IsZero())
            Errors.Add(TEXT("监测道具持有即生效，使用恢复值须全部为零  ")+Id.ToString());
        // One hourly event, its choice and one follow-up can each grant a supply.
        const int64 Possible=int64(R.Initial)+R.InBag+(Quiz.Prize==Id ? 1 : 0)+
            (RewardItem==Id ? PossibleReports : 0);
        if (Possible>MAX_int32-3*24) Errors.Add(TEXT("物资库存可能溢出  ")+Id.ToString());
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
        if (R.bCanPin && R.MatchPersonIds.IsEmpty()) Errors.Add(TEXT("可匹配材料缺少归属  ") + Id.ToString());
        for (FName P : R.MatchPersonIds) if (!Person(P)) Errors.Add(TEXT("线索归属人物不存在  ") + Id.ToString());
        for (FName P : R.Supports) if (!Person(P)) Errors.Add(TEXT("材料关联人物不存在  ") + Id.ToString());
    }
    TSet<EDeskVerb> Verbs;
    bool bCanWaitOneHour = false;
    for (FName Id : Actions->GetRowNames())
    {
        const auto& R = *Action(Id);
        if (Id == "Pin" && (R.Verb != EDeskVerb::Pin || !R.Unrestricted()))
            Errors.Add(TEXT("线索板需保留免费 Pin 行动"));
        if (!R.HasValidDuration())
            Errors.Add(TEXT("DT_Actions 行动时长无效，等待、休息、搜查和举报固定 1 小时，事件选项可选 0 或 1，其他行动即时  ") + Id.ToString());
        if (!R.Cost.IsValid() || R.MinTrust < 0 || R.MinTrust > 100)
            Errors.Add(TEXT("DT_Actions 行动成本或信任要求无效  ") + Id.ToString());
        Verbs.Add(R.Verb);
        if (R.Verb == EDeskVerb::Wait && R.HasValidDuration() && R.Unrestricted())
            bCanWaitOneHour = true;
    }
    if (!Action("Pin")) Errors.Add(TEXT("缺少线索板 Pin 行动"));
    const auto* Collect = Action("Collect");
    if (!Collect || Collect->Verb != EDeskVerb::Collect || !Collect->Unrestricted())
        Errors.Add(TEXT("需保留免费领取行动 Collect"));
    const auto* Rest = Action("Rest");
    if (!Rest || Rest->Verb != EDeskVerb::Rest) Errors.Add(TEXT("缺少休息行动 Rest"));
    const auto* Voltage = Action("AdjustVoltage");
    if (!Voltage || Voltage->Verb != EDeskVerb::AdjustVoltage || !Voltage->Unrestricted())
        Errors.Add(TEXT("需保留免费调压行动 AdjustVoltage"));
    if (!bCanWaitOneHour) Errors.Add(TEXT("需保留一项无需记忆、无额外成本的单小时等待，避免最后一小时无法交班"));
    for (auto V : {EDeskVerb::OpenBag, EDeskVerb::UseItem, EDeskVerb::Pin, EDeskVerb::Verify, EDeskVerb::Report})
        if (!Verbs.Contains(V)) Errors.Add(TEXT("缺少基础行动  ") + StaticEnum<EDeskVerb>()->GetNameStringByValue(int64(V)));
    for (FName Id : Options->GetRowNames())
    {
        const auto& R = *Choice(Id);
        if (!R.GrantItem.IsNone() && !Item(R.GrantItem))
            Errors.Add(TEXT("选项发放物资不存在  ")+Id.ToString());
        if (R.bSanityRisk && R.FailureText.IsEmpty()) Errors.Add(TEXT("风险选项缺少失败反馈  ") + Id.ToString());
        if (!Action(R.Action) || Action(R.Action)->Verb != EDeskVerb::Option ||
            (!R.GrantClue.IsNone() && !Clue(R.GrantClue)) ||
            (!R.FollowUp.IsNone() && (!Event(R.FollowUp) || !Event(R.FollowUp)->Choices.IsEmpty()
              || !Event(R.FollowUp)->IsCallback() || R.FollowHour > 24 || R.FollowHour < 1)))
            Errors.Add(TEXT("选项的行动、材料或后续无效  ") + Id.ToString());
    }
    for (FName Id : Events->GetRowNames())
    {
        const auto& R = *Event(Id);
        if (!R.GrantItem.IsNone() && !Item(R.GrantItem))
            Errors.Add(TEXT("事件发放物资不存在  ")+Id.ToString());
        if (!R.TriggerCost.IsEventCost())
            Errors.Add(TEXT("触发额外消耗仅可填写食水，范围 0–5，按半格填写  ")+Id.ToString());
        if (!R.IsRandom() && (R.Hour < -1 || R.Hour >= EndHour || (R.IsCallback() && !R.Choices.IsEmpty())))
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
            if (!A.Hours && A.Unrestricted() && !C->bSanityRisk && !C->bNeedsPower) bExit = true;
            if (!C->FollowUp.IsNone() && (int64(R.LastHour()) + A.Hours > C->FollowHour ||
                (R.FirstHour()<EndHour && C->FollowHour>EndHour)))
                Errors.Add(TEXT("回访早于可能完成时间或超过班次终点  ") + Key.ToString());
        }
        if (!bExit) Errors.Add(TEXT("事件需保留一个免费退出选项  ") + Id.ToString());
    }
    FEventPlan::Validate(*this, Errors);
    FStoryVariables::Validate(*this, Errors);
    CheckCaseRules(Errors);
    return Errors;
}
