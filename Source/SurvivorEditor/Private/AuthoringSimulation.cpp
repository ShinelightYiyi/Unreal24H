#include "AuthoringSimulation.h"
#include "Model/ShiftModel.h"

namespace AuthoringSimulation
{
namespace
{
// Retain fact IDs for tracing table rows and the actual journal text for copy review.
void AppendResult(FString& Log, const FOfficeSnapshot& State, const FShiftResult& Result)
{
    for (const auto& Fact : Result.Facts)
    {
        const TCHAR* Label = nullptr;
        switch (Fact.Type)
        {
        case EShiftFact::CaseRevealed: Label=TEXT("公开案件"); break;
        case EShiftFact::PersonRevealed: Label=TEXT("公开人物"); break;
        case EShiftFact::EventTriggered: Label = TEXT("事件"); break;
        case EShiftFact::ChoiceFailed: Label = TEXT("判定失败"); break;
        case EShiftFact::ClueReceived: Label = TEXT("线索"); break;
        case EShiftFact::SuppliesCollected: Label = TEXT("物资入库"); break;
        case EShiftFact::PowerLost: Label = TEXT("停电"); break;
        case EShiftFact::PowerRestored: Label = TEXT("复电"); break;
        case EShiftFact::DeliveryArrived:
            Label = Fact.DeliveryKind == EDeliveryKind::FollowUp ? TEXT("回访") : TEXT("回执");
            break;
        case EShiftFact::ShiftEnded: Label = State.bDead ? TEXT("死亡") : TEXT("交班"); break;
        default: break;
        }
        if (!Label) continue;
        Log.Appendf(TEXT("%02d:00 %s"), Fact.Hour, Label);
        if (!Fact.Id.IsNone()) Log += TEXT(" ") + Fact.Id.ToString();
        if (Fact.DeliveryId) Log.Appendf(TEXT("  #%d"), Fact.DeliveryId);
        Log += TEXT("\n");
    }
    for (int32 I = Result.NewRecords - 1; I >= 0; --I)
        Log += TEXT("  ") + State.Journal[I] + TEXT("\n");
}

void AppendVitals(FString& Log, const FOfficeSnapshot& S, const FPowerReadout& Actual)
{
    const auto& V = S.Vitals;
    const auto& Volts = S.Power.Volts;
    Log.Appendf(TEXT("%02d:00 饱食 %.1f  水分 %.1f  信任 %d（%s）  理智 %d（%s）  %s  表显 %d/%d/%d V"),
        S.Hour, V.Satiety, V.Water, V.Trust, S.bShowTrust ? TEXT("可见") : TEXT("隐藏"),
        V.Sanity, S.bShowSanity ? TEXT("可见") : TEXT("隐藏"),
        S.Power.bBlackout ? TEXT("停电") : S.Power.bWarning ? TEXT("失衡") : TEXT("正常"),
        Volts[0], Volts[1], Volts[2]);
    if (S.Power.bDistorted)
        Log.Appendf(TEXT("  失真，真值 %d/%d/%d V"), Actual.Volts[0], Actual.Volts[1], Actual.Volts[2]);
    Log += TEXT("\n");
}

FName FindExit(const UShiftSettings& Data, const FDeskEventRow& Event)
{
    for (FName Id : Event.Choices)
    {
        const auto& C = *Data.Choice(Id);
        const auto& A = *Data.Action(C.Action);
        if (!A.Hours && A.Unrestricted() && !C.bSanityRisk && !C.bNeedsPower) return Id;
    }
    return NAME_None;
}
}

FString Run(UShiftSettings* Settings, FName EventId, FName OptionId, EShiftMemory Memory,
    int32 Seed, int32 Sanity, bool bBlackout, bool bFullDay, FPlayback* Playback)
{
    if (Playback) Playback->Frames.Reset();
    if (!Settings) return TEXT("没有可试跑的配置。");
    const auto Errors = Settings->CheckRules();
    if (!Errors.IsEmpty()) return TEXT("请先修正配置。\n") + FString::Join(Errors, TEXT("\n"));
    const auto* Target = Settings->Event(EventId);
    if (!Target) return TEXT("找不到目标事件 ") + EventId.ToString();
    if (Target->IsCallback()) return TEXT("回访由选项预约。请选中引用该回访的事件和选项试跑。");
    if (!OptionId.IsNone() && !Target->Choices.Contains(OptionId))
        return TEXT("目标事件没有选项 ") + OptionId.ToString();
    if (!FMath::IsWithinInclusive(Sanity, -1, 100)) return TEXT("理智请输入 -1 或 0 至 100。");

    FShiftModel Model;
    Model.Data = Settings;
    const auto& S = Model.View();
    const auto Opening = Model.Start(Memory, Seed, {bFullDay, INDEX_NONE});
    if (!Opening.bAccepted) return TEXT("无法开始试跑，请检查记忆设置。");
    const TCHAR* Memo = Memory == EShiftMemory::Worker ? TEXT("工人") :
        Memory == EShiftMemory::Operator ? TEXT("终端熟练工") : TEXT("无");
    FString Log = FString::Printf(TEXT("草稿试跑  %s → %s  |  %d 小时  |  记忆 %s  |  种子 %d  |  规则 v%d\n"),
        *EventId.ToString(), OptionId.IsNone() ? TEXT("自动") : *OptionId.ToString(), S.EndHour, Memo, Seed, Settings->RulesVersion);
    Log += TEXT("跳过抢答，开袋后自动补给、按真值调压并等待。等待前若终端可用，按收到顺序申请核验一条疑似情报。未指定或受阻的选择走免费出口。\n");
    if (bBlackout) Log += TEXT("断电路线在目标时点前不调压，选项处理完再修复。\n");
    AppendResult(Log, S, Opening);

    // Only the author trace gets task data. Player playback below exposes the ordinary snapshot.
    TMap<FName,FString> PreviousValues;
    FString PreviousStatus;
    auto Capture = [&]()
    {
        for (const auto& Variable : Settings->StoryVariables)
        {
            const FString* Value = Model.Run.StoryValues.Find(Variable.Id);
            const FString* Before = PreviousValues.Find(Variable.Id);
            if (!Value || (Before && *Before == *Value)) continue;
            Log.Appendf(TEXT("  任务数据  %s  %s%s%s\n"), *Variable.Id.ToString(),
                Before ? **Before : TEXT(""), Before ? TEXT(" → ") : TEXT(""), **Value);
            PreviousValues.Add(Variable.Id,*Value);
        }
        const FString Status = Model.Run.EventPlan.Status(*Settings,Model.Run,EventId);
        if (PreviousStatus != Status)
        {
            Log.Appendf(TEXT("%02d:00 目标状态  %s  %s\n"),S.Hour,*EventId.ToString(),*Status);
            PreviousStatus = Status;
        }
        if (!Playback) return;
        auto& Frames = Playback->Frames;
        if (Frames.IsEmpty() || Frames.Last().Hour != S.Hour) Frames.AddDefaulted();
        auto& Frame = Frames.Last();
        Frame.Hour = S.Hour;
        Frame.Satiety = S.Vitals.Satiety;
        Frame.Water = S.Vitals.Water;
        Frame.Sanity = S.bShowSanity ? TOptional<int32>(S.Vitals.Sanity) : TOptional<int32>();
        Frame.Trust = S.bShowTrust ? TOptional<int32>(S.Vitals.Trust) : TOptional<int32>();
        Frame.CasePeople=S.CasePeople;
        Frame.CaseEvidence=S.CaseEvidence;
        Frame.Cases.Reset();
        for (FName Id:S.CaseScenes) Frame.Cases.Add(S.CaseLabels.FindRef(Id)+TEXT("   ")+S.CaseBriefs.FindRef(Id));
        Frame.People = S.People;
        Frame.Evidence = S.Evidence;
        // The model adds callbacks to Seen on delivery, not on scheduling.
        Frame.Events = Model.Run.Seen;
        Frame.bEnded = S.bEnded;
    };
    Capture();

    auto Request = [&](FName Action, FName Subject = NAME_None, FName Evidence = NAME_None)
    {
        return FDeskRequest{Action, Subject, Evidence, S.Revision, S.RunId};
    };
    auto Commit = [&](const FDeskRequest& Q)
    {
        const auto Result = Model.Execute(Q);
        if (!Result.bAccepted)
            Log.Appendf(TEXT("%02d:00 %s 受阻，%s\n"), S.Hour, *Q.Action.ToString(), *Result.Reason);
        else
        {
            AppendResult(Log, S, Result);
            Capture();
        }
        return Result.bAccepted;
    };
    const auto Actions = Settings->Actions->GetRowNames();
    auto ActionFor = [&](EDeskVerb Verb) -> FName
    {
        for (FName Id : Actions)
        {
            const auto& Action = *Settings->Action(Id);
            if (Action.Verb == Verb && (Verb != EDeskVerb::Wait || Action.Unrestricted())) return Id;
        }
        return NAME_None;
    };
    const FName Wait = ActionFor(EDeskVerb::Wait);
    const FName Use = ActionFor(EDeskVerb::UseItem);
    const FName Verify = ActionFor(EDeskVerb::Verify);
    const auto Items = Settings->Items->GetRowNames();
    Commit(Request(ActionFor(EDeskVerb::OpenBag)));

    auto ActualPower = [&]() { return Model.Run.Grid.Read(Model.Run.GridSeed, S.Hour, 100, Settings->Power); };
    auto Repair = [&]()
    {
        const auto& Rules = Settings->Power;
        const FName Lines[] = {"Line1", "Line2", "Line3"};
        const auto Actual = ActualPower();
        int32 Adjustments = 0;
        for (int32 I = 0; I < 3; ++I)
        {
            const int32 Steps = (Actual.Volts[I] - Rules.NominalVolts) / Rules.StepVolts;
            for (int32 N = FMath::Abs(Steps); N > 1; --N)
            {
                if (!Commit(Request("AdjustVoltage", Lines[I], Steps > 0 ? "Lower" : "Raise"))) return false;
                ++Adjustments;
            }
        }
        if (Adjustments) Log.Appendf(TEXT("  自动调压 %d 次，耗时 0 小时。\n"), Adjustments);
        return true;
    };

    bool bReached = false;
    while (!S.bEnded)
    {
        const int32 Hour = S.Hour;
        // The target may land on any eligible hour, or never occur. Never force a draw.
        const bool bTarget = !bReached && Model.Run.Seen.Contains(EventId);
        bReached |= bTarget;
        const bool bHoldPower = bBlackout && (bTarget || (!bReached && Hour <= Target->LastHour()));
        if (bTarget && Sanity != INDEX_NONE)
        {
            Log.Appendf(TEXT("%02d:00 人工设置理智 %d → %d\n"), Hour, S.Vitals.Sanity, Sanity);
            Model.Run.State.Vitals.Sanity = Sanity;
            Model.RefreshPower();
        }
        if (bTarget && bBlackout && !S.Power.bBlackout)
        {
            // At hours 00/01 an unattended grid has not yet tripped naturally.
            Log += TEXT("  人工模拟跳闸。\n");
            auto& Grid = Model.Run.Grid;
            while (!ActualPower().bWarning && Grid.Adjust(0, 1)) {}
            Grid.Advance(Model.Run.GridSeed, Hour, false);
            Model.RefreshPower();
        }
        AppendVitals(Log, S, ActualPower());
        if (!bHoldPower && !Repair()) return Log;
        for (FName Id : Items)
        {
            const auto* Item = Settings->Item(Id);
            if (Item->IsPassive()) continue;
            const auto& Gain = Item->Restore;
            // Avoid wasting half a bottle whenever the warning threshold exceeds available capacity.
            const float DrinkAt = FMath::Max(Settings->HourlyCost.Water,
                FMath::Min(Settings->DryBelow, Settings->Initial.Water - Gain.Water));
            if (S.Stock.FindRef(Id) > 0 && ((Gain.Satiety && S.Vitals.Satiety <= Settings->HourlyCost.Satiety) ||
                (Gain.Water && S.Vitals.Water <= DrinkAt)))
                Commit(Request(Use, Id));
        }
        if (const auto* Event = Settings->Event(S.ActiveEvent))
        {
            const auto Exit = FindExit(*Settings, *Event);
            FName Choice = bTarget && S.ActiveEvent==EventId && !OptionId.IsNone() ? OptionId : Exit;
            for (FName Id : Event->Choices)
            {
                const auto Action = Settings->Choice(Id)->Action;
                const auto Offer = Model.Preview(Request(Action, Id));
                Log.Appendf(TEXT("  %s  %s  "), *Id.ToString(), *Settings->Action(Action)->Label);
                if (!Offer.Allowed())
                {
                    Log += TEXT("受阻，") + Offer.Reason + TEXT("\n");
                    if (Choice == Id) Choice = Exit;
                }
                else
                {
                    Log.Appendf(TEXT("%d 小时  失败率 %d%%"), Offer.Hours, Offer.FailPercent);
                    const auto& Cost = Offer.Cost;
                    if (!Cost.IsZero())
                        Log.Appendf(TEXT("  额外消耗 饱食 %.1f 水分 %.1f 信任 %d 理智 %d"),
                            Cost.Satiety, Cost.Water, Cost.Trust, Cost.Sanity);
                    Log += TEXT("  ") + Offer.Warning + TEXT("\n");
                }
            }
            Log.Appendf(TEXT("%02d:00 选择 %s\n"), Hour, *Choice.ToString());
            if (!Commit(Request(Settings->Choice(Choice)->Action, Choice))) return Log;
        }
        if (S.Hour == Hour)
        {
            if (bHoldPower && (bTarget || Hour==Target->LastHour()) && !Repair()) return Log;
            // Verify only before an ordinary wait. A paid choice has already
            // used the hour, and an active event may block terminal actions.
            const auto* Pending=S.Evidence.FindByPredicate([&](FName Id){
                const auto* Clue=S.CaseEvidence.Find(Id);
                return Clue && Clue->bNeedsVerification;
            });
            if (Pending && !Verify.IsNone())
            {
                const auto Inquiry=Request(Verify,NAME_None,*Pending);
                if (Model.Preview(Inquiry).Allowed() && !Commit(Inquiry)) return Log;
            }
            if (!Commit(Request(Wait))) return Log;
        }
    }
    AppendVitals(Log, S, ActualPower());
    if (!Model.Run.Seen.Contains(EventId))
        Log.Appendf(TEXT("本次未触发 %s。请检查时段、任务线、前置条件和候选顺序，或换种子重试。"), *EventId.ToString());
    return Log;
}
}
