#include "Model/ShiftModel.h"

namespace
{
int32 RequestedLine(FName Id)
{
    if (Id == "Line1") return 0;
    if (Id == "Line2") return 1;
    return Id == "Line3" ? 2 : INDEX_NONE;
}

int32 RequestedStep(FName Id)
{
    return Id == "Raise" ? 1 : Id == "Lower" ? -1 : 0;
}

bool UsesTerminal(EDeskVerb Verb)
{
    return Verb == EDeskVerb::Verify || Verb == EDeskVerb::Search || Verb == EDeskVerb::Hypothesis ||
        Verb == EDeskVerb::Listen || Verb == EDeskVerb::Deepen || Verb == EDeskVerb::Original || Verb == EDeskVerb::Consult;
}

FName SanityBand(int32 Value, const UShiftSettings& Rules)
{
    return Value < Rules.Power.CriticalSanity ? "SanityCritical" : Value < Rules.LowSanity ? "SanityLow" : "SanityNormal";
}
}

void FShiftModel::RefreshVisibility()
{
    auto& S = Run.State;
    S.bShowSanity = Data->bShowSanityByDefault;
    S.bShowTrust = Data->bShowTrustByDefault;
    for (const auto& Entry : S.Stock)
    {
        if (Entry.Value<=0) continue;
        if (const auto* Item=Data->Item(Entry.Key))
        {
            S.bShowSanity |= Item->bRevealSanity;
            S.bShowTrust |= Item->bRevealTrust;
        }
    }
}

void FShiftModel::RefreshPower()
{
    auto& S = Run.State;
    S.Power = Run.Grid.Read(Run.GridSeed,S.Hour,S.Vitals.Sanity,Data->Power);
    RefreshVisibility();
}

bool FOfficeSnapshot::Pinned(FName P, FName C) const
{
    return Pins.ContainsByPredicate([&](const FDeskPin& Pin){ return Pin.Person == P && Pin.Clue == C; });
}

int32 FOfficeSnapshot::CorrectReports() const
{
    int32 Count = 0;
    for (const auto& Pair : Reports) Count += Pair.Value;
    return Count;
}

void FShiftModel::Note(const FString& Text, FShiftResult& Out)
{
    if (!Text.IsEmpty())
    {
        ++Out.NewRecords;
        Out.Feedback = FString::Printf(TEXT("%02d:00   %s"), View().Hour, *Text);
        Run.State.Journal.Insert(Out.Feedback, 0);
    }
}

void FShiftModel::Give(FName Id, FShiftResult& Out)
{
    const auto* C = Cases.Clue(*Data,Id);
    if (C && !View().Evidence.Contains(Id))
    {
        Run.State.Evidence.Add(Id);
        Out.Add(EShiftFact::ClueReceived, View().Hour, Id);
        Note(TEXT("收件  /  ") + C->Label + TEXT("    ") + C->Body, Out);
    }
}

void FShiftModel::Roster(FShiftResult& Out)
{
    if (View().bRosterOpen) return;
    Run.State.bRosterOpen = true;
    for (FName Id : Data->Characters->GetRowNames()) Run.State.People.AddUnique(Id);
    Note(TEXT("调档完成。两张替班工卡已送达，线索板已更新。"), Out);
}

FShiftResult FShiftModel::Start(EShiftMemory Memory, int32 Seed, FShiftOpening Options)
{
    if (!Data || Memory > EShiftMemory::Operator) return {};
    FCasePlan Plan;
    TArray<FString> Errors;
    if (!FCasePlan::Build(Data->CaseRules,Seed,Plan,Errors))
    {
        FShiftResult Denied;
        Denied.Reason=FString::Join(Errors,TEXT(" / "));
        return Denied;
    }
    const int32 Next = View().Revision + 1;
    Run = FShiftRun();
    Run.CasePlan=MoveTemp(Plan);
    Cases.Build(Run.CasePlan,Data->CaseRules);
    Run.Seed = Seed;
    Run.GridSeed = Data->Seed;
    Run.EventPlan = FEventPlan::Build(*Data,Seed);
    FStoryVariables::Initialize(*Data,Run.StoryValues);
    Run.RulesVersion = Data->RulesVersion;
    FOfficeSnapshot& S = Run.State;
    S.RunId = FGuid::NewGuid();
    S.Revision = Next;
    FShiftResult Out;
    Out.bAccepted = true;
    Out.RunId = S.RunId;
    S.Vitals = Data->Initial;
    S.bFullDay = Options.bFullDay;
    S.EndHour = S.bFullDay ? 24 : Data->EndHour;
    S.Memory = Memory;
    for (FName Id : Data->Items->GetRowNames()) S.Stock.Add(Id, Data->Item(Id)->Initial);
    for (FName Id : Data->Characters->GetRowNames())
        if (Cases.Person(*Data,Id)->bOnFirstCard) S.People.Add(Id);
    Note(TEXT("门被反锁了。11 号，撑到交班，查出谁偷换了西门记录并打电话举报。"), Out);
    const auto& Quiz = Data->Quiz;
    if (Quiz.Seconds && Quiz.Answers.IsValidIndex(Options.Answer))
    {
        if (Options.Answer == Quiz.CorrectIndex)
        {
            ++S.Stock.FindChecked(Quiz.Prize);
            Note(TEXT("抢答正确，获得 ") + Data->Item(Quiz.Prize)->Label + TEXT(" × 1。"),Out);
        }
        else Note(TEXT("答错了。正确答案是") + Quiz.Answers[Quiz.CorrectIndex] + TEXT("。保留基础补给。"),Out);
    }
    Arrive(Out);
    RefreshPower();
    RevealCases(Out);
    return Out;
}

int32 FShiftModel::Sources(FName P, bool bOnlySupporting) const
{
    TSet<FName> Unique;
    for (const auto& Pin : View().Pins)
    {
        if (Pin.Person != P) continue;
        const auto* C = Cases.Clue(*Data,Pin.Clue);
        if (C && C->bCanPin && (!bOnlySupporting || C->Supports.Contains(P))) Unique.Add(C->SourceId);
    }
    return Unique.Num();
}

FDeskOffer FShiftModel::Preview(const FDeskRequest& Q) const
{
    const auto& S = View();
    FDeskOffer O;
    auto Deny = [&](const TCHAR* Why){ O.Reason = Why; return O; };
    if (!Data || !S.EndHour || S.bEnded) return Deny(TEXT("本班次已结束"));
    if (!Q.RunId.IsValid() || S.RunId != Q.RunId || S.Revision != Q.Revision) return Deny(TEXT("状态已更新，请重新选择"));
    const auto* A = Data->Action(Q.Action);
    if (!A) return Deny(TEXT("行动配置不存在"));
    if (!A->HasValidDuration()) return Deny(TEXT("行动时长无效"));
    const auto V = A->Verb;
    O.Cost = A->Cost;
    O.Hours = A->Hours;
    O.FinishHour = S.Hour + O.Hours;
    const TCHAR* Offline = TEXT("停电，先去配电箱恢复供电");
    if (Run.Grid.bBlackout && UsesTerminal(V)) return Deny(Offline);
    if (V == EDeskVerb::AdjustVoltage && !Run.Grid.CanAdjust(RequestedLine(Q.Subject),RequestedStep(Q.Evidence)))
        return Deny(TEXT("无法调节，请检查线路和调节方向"));
    if (V == EDeskVerb::Option)
    {
        const auto* Event = Data->Event(S.ActiveEvent);
        const auto* C = Data->Choice(Q.Subject);
        if (!C || !Event || !Event->Choices.Contains(Q.Subject) || Q.Action != C->Action)
            return Deny(TEXT("现场已改变"));
        if (Run.Grid.bBlackout && C->bNeedsPower) return Deny(Offline);
        O.Warning = C->Warning;
        if (C->bSanityRisk)
        {
            O.FailPercent = S.Vitals.Sanity < Data->Power.CriticalSanity ? Data->CriticalFailPercent :
                S.Vitals.Sanity < Data->LowSanity ? Data->LowFailPercent : 0;
            if (O.FailPercent)
            {
                O.Warning += S.bShowSanity ? FString::Printf(TEXT("  失败率 %d%%。"),O.FailPercent) :
                    FString(TEXT("  你无法集中注意力，这次操作可能失败。"));
                O.Warning += O.Hours ? TEXT("失败仍消耗时间，不获得奖励。") : TEXT("失败不获得奖励。");
            }
        }
    }
    else if (!S.ActiveEvent.IsNone() && V != EDeskVerb::UseItem && V != EDeskVerb::Pin && V != EDeskVerb::AdjustVoltage &&
        V != EDeskVerb::Collect && V != EDeskVerb::OpenBag)
        return Deny(TEXT("请先处理当前事件"));
    if (A->Memory != EShiftMemory::None && A->Memory != S.Memory)
        return Deny(A->Memory == EShiftMemory::Worker ? TEXT("需要工人回忆") : TEXT("需要终端熟练工"));
    if (O.FinishHour > S.EndHour) return Deny(TEXT("无法在交班前完成"));
    if (S.Vitals.Trust < A->MinTrust) return Deny(S.bShowTrust ? TEXT("政府信任不足") : TEXT("该请求未获批准"));
    if (!S.Vitals.CanPay(A->Cost))
        return Deny(S.Vitals.Satiety<=A->Cost.Satiety ? TEXT("支付后饱食必须大于零") :
            S.Vitals.Water<A->Cost.Water ? TEXT("水分不足") : TEXT("当前条件不足"));
    if (V == EDeskVerb::OpenBag && S.bBagOpen) return Deny(TEXT("纸袋已打开"));
    if (V == EDeskVerb::Collect && S.DoorStock.IsEmpty()) return Deny(TEXT("门口没有待领配给"));
    if (V == EDeskVerb::UseItem && (!Data->Item(Q.Subject) || S.Stock.FindRef(Q.Subject) <= 0))
        return Deny(TEXT("库存不足"));
    if (V == EDeskVerb::UseItem && Data->Item(Q.Subject)->IsPassive())
        return Deny(TEXT("监测设备持有即生效，无需使用"));
    if (UsesTerminal(V) || V == EDeskVerb::Pin || V == EDeskVerb::Report)
    {
        if (!S.bBagOpen) return Deny(TEXT("先拆开密封纸袋"));
        const auto* P = Cases.Person(*Data,Q.Subject);
        if (!P || !S.People.Contains(Q.Subject)) return Deny(TEXT("人物未解锁"));
        const int32 Depth = S.Depth.FindRef(Q.Subject);
        if (V == EDeskVerb::Verify || V == EDeskVerb::Hypothesis || V == EDeskVerb::Consult)
        {
            if (Run.Queue.ContainsByPredicate([](const FShiftDelivery& D){ return D.Kind == EDeliveryKind::Consultation; }))
                return Deny(TEXT("本小时已提交咨询"));
            if (V == EDeskVerb::Verify && Run.Verified.Contains(Q.Subject)) return Deny(TEXT("已核验此人纸联"));
            if (V == EDeskVerb::Consult && (!Depth || S.Evidence.Contains(P->LockerClue)))
                return Deny(TEXT("需先共鸣且未取得原件"));
            if (V == EDeskVerb::Hypothesis && Sources(Q.Subject, false) == 0) return Deny(TEXT("先在线索板挂上材料"));
            O.Warning = TEXT("下个整点回信，可继续其他行动");
        }
        if (V == EDeskVerb::Pin)
        {
            const auto* C = Cases.Clue(*Data,Q.Evidence);
            if (!C || !C->bCanPin || !S.Evidence.Contains(Q.Evidence)) return Deny(TEXT("无法作为证据"));
            if (S.Pins.ContainsByPredicate([&](const FDeskPin& Pin){ return Pin.Clue == Q.Evidence && Pin.Person != Q.Subject; }))
                return Deny(TEXT("请先从原人物卡撤下这份线索"));
        }
        if (V == EDeskVerb::Search && S.Evidence.Contains(P->SearchClue)) return Deny(TEXT("该项材料已取得"));
        if (V == EDeskVerb::Report)
        {
            if (S.Reports.Contains(Q.Subject)) return Deny(TEXT("本轮已举报"));
            const int32 Required = S.Vitals.Trust < Data->LowTrust ? 2 : 1;
            if (Sources(Q.Subject, false) < Required)
                return Deny(Required == 2 ? TEXT("接线员要求两份独立原件") : TEXT("需要在线索板挂一份原件"));
            O.Warning = S.bShowTrust ? FString::Printf(TEXT("不可撤回。误报信任 %+d，当事人本轮不再受理。"), Data->WrongTrust) :
                FString(TEXT("不可撤回。误报将损害政府信任，当事人本轮不再受理。"));
        }
        if (V == EDeskVerb::Listen || V == EDeskVerb::Deepen)
        {
            if (!S.bRosterOpen) return Deny(TEXT("需要先取得完整班表"));
            if (!Run.HeardThisHour.IsNone() && Run.HeardThisHour != Q.Subject) return Deny(TEXT("下一小时才能换人"));
            if ((V == EDeskVerb::Listen && Depth) || (V == EDeskVerb::Deepen && Depth != 1))
                return Deny(TEXT("本层已听过或尚未解锁"));
            O.Warning = TEXT("不走时。主观记忆不能挂证");
        }
        if (V == EDeskVerb::Original && (Depth != 2 || Run.Redeemed.Contains(Q.Subject) || S.Evidence.Contains(P->LockerClue)))
            return Deny(TEXT("需要未使用的柜号"));
    }
    O.After = S.Vitals;
    O.After.Add(O.Cost,-1,Data->Initial);
    if (V == EDeskVerb::UseItem) O.After.Add(Data->Item(Q.Subject)->Restore,1,Data->Initial);
    if (O.Hours)
    {
        // Clamp the combined hour once. Darkness can outweigh rest, even at very low sanity.
        auto Upkeep = Data->HourlyCost;
        if (Run.Grid.bBlackout) Upkeep.Sanity += Data->Power.DarkSanityCost;
        if (V == EDeskVerb::Rest && O.After.Satiety > Upkeep.Satiety) Upkeep.Sanity -= Data->RestSanity;
        O.After.Add(Upkeep,-1,Data->Initial);
        if (Run.Grid.bBlackout)
            O.Warning += S.bShowSanity ? FString::Printf(TEXT("  黑暗中度过一小时，理智 -%d。"),Data->Power.DarkSanityCost) :
                FString(TEXT("  在黑暗中度过一小时会加重精神负担。"));
        else if (S.Power.bWarning)
            O.Warning += TEXT("  电压失衡，继续将停电。可以返回先调压。");
    }
    if (!O.After.Satiety)
        O.Warning = TEXT("警告：本行动将使饱食归零。") + O.Warning;
    return O;
}

FShiftResult FShiftModel::Execute(const FDeskRequest& Q)
{
    FShiftResult Out;
    const FDeskOffer Offer = Preview(Q);
    if (!Offer.Allowed()) { Out.Reason = Offer.Reason; return Out; }

    auto& S = Run.State;
    ++S.Revision;
    Out.bAccepted = true;
    Out.RunId = S.RunId;
    Out.CommitNo = ++S.CommitNo;
    Out.Add(EShiftFact::ActionCommitted, S.Hour, Q.Action, Q.Subject);
    const FShiftVitals Before=S.Vitals;
    Apply(Q, Offer, Out);
    if (Offer.Hours) Step(Offer,Out);
    else Resolve(Out);
    RefreshPower();
    RevealCases(Out);
    // Notify only committed changes. Repainting, loading a save and passive display changes are silent.
    if (!S.bEnded)
    {
        const FName Band=SanityBand(S.Vitals.Sanity,*Data);
        if (Band!=SanityBand(Before.Sanity,*Data)) Out.Add(EShiftFact::ResourceBandEntered,S.Hour,Band);
        const bool bLow=S.Vitals.Trust<Data->LowTrust;
        if (bLow!=(Before.Trust<Data->LowTrust))
            Out.Add(EShiftFact::ResourceBandEntered,S.Hour,bLow ? "TrustLow" : "TrustNormal");
    }
    return Out;
}

void FShiftModel::Apply(const FDeskRequest& Q, const FDeskOffer& O, FShiftResult& Out)
{
    const auto& A = *Data->Action(Q.Action);
    auto& S = Run.State;
    if (!O.Hours) S.Vitals = O.After;
    FShiftDelivery D;
    D.OriginId = Q.Action;
    D.Subject = Q.Subject;
    D.Due = O.FinishHour;
    const FName Id = Q.Subject;
    const auto* P = Cases.Person(*Data,Id);
    switch (A.Verb)
    {
    case EDeskVerb::OpenBag:
        for (FName Key : Data->Items->GetRowNames()) S.Stock.FindOrAdd(Key) += Data->Item(Key)->InBag;
        S.bBagOpen = true;
        Give(Data->BagClue, Out);
        Note(TEXT("拿到蓝色纸联。去线索板，按班次和用车情况把纸联拖给对应的人。"), Out);
        break;
    case EDeskVerb::Collect:
        for (const auto& Entry : S.DoorStock)
        {
            S.Stock.FindOrAdd(Entry.Key) += Entry.Value;
            Out.Add(EShiftFact::SuppliesCollected,S.Hour,Entry.Key);
            Note(FString::Printf(TEXT("领取配给  /  %s × %d"),*Data->Item(Entry.Key)->Label,Entry.Value),Out);
        }
        S.DoorStock.Reset();
        break;
    case EDeskVerb::UseItem:
        --S.Stock.FindChecked(Id);
        Note(TEXT("使用  /  ") + Data->Item(Id)->Label, Out);
        break;
    case EDeskVerb::Pin:
    {
        const auto& Clue = *Cases.Clue(*Data,Q.Evidence);
        if (S.Pinned(Id,Q.Evidence))
        {
            S.Pins.RemoveAll([&](const FDeskPin& Pin){ return Pin.Clue == Q.Evidence; });
            Out.Feedback = TEXT("已撤下线索。再次匹配不重复恢复理智。");
        }
        else if (!Clue.MatchPersonIds.Contains(Id))
            Out.Feedback = TEXT("线索与此人不符。再核对标签、工号或时间。");
        else
        {
            S.Pins.Add(FDeskPin{Id,Q.Evidence});
            if (S.MatchedClues.Contains(Q.Evidence))
            {
                Out.Feedback = TEXT("关联已恢复。本轮已领取这条线索的奖励。");
                break;
            }
            S.MatchedClues.Add(Q.Evidence);
            const int32 Gain = FMath::Min(100-S.Vitals.Sanity,Data->MatchSanity);
            S.Vitals.Sanity += Gain;
            Out.Add(EShiftFact::ClueMatched,S.Hour,Q.Evidence,Id).SanityGained = Gain;
            Note(Clue.Label + TEXT(" → ") + P->Label +
                (Gain ? TEXT("   思绪逐渐清晰。") : TEXT("   材料已关联。")) + TEXT("关联不代表有罪，去终端核验。"),Out);
        }
        break;
    }
    case EDeskVerb::AdjustVoltage:
    {
        const bool bWasOut = Run.Grid.bBlackout;
        Run.Grid.Adjust(RequestedLine(Id),RequestedStep(Q.Evidence));
        if (bWasOut && !Run.Grid.bBlackout)
        {
            Out.Add(EShiftFact::PowerRestored,S.Hour,Id);
            Note(TEXT("三路电压已恢复平衡。灯亮了，终端可以使用。"),Out);
        }
        else Out.Feedback = FString::Printf(TEXT("%d 号线路   %+d V    /    调压不消耗时间"),
            RequestedLine(Id)+1,RequestedStep(Q.Evidence)*Data->Power.StepVolts);
        break;
    }
    case EDeskVerb::Listen:
    case EDeskVerb::Deepen:
        Run.HeardThisHour = Id;
        S.Depth.FindOrAdd(Id)++;
        Note(TEXT("主观记录  /  ") + P->Label + TEXT("   ") + (A.Verb == EDeskVerb::Listen ? P->Voice : P->Memory), Out);
        break;
    case EDeskVerb::Original:
        Run.Redeemed.Add(Id);
        Give(P->LockerClue, Out);
        break;
    case EDeskVerb::Hypothesis:
    case EDeskVerb::Consult:
    case EDeskVerb::Verify:
        D.Kind = EDeliveryKind::Consultation;
        D.Due = S.Hour + 1;
        D.Promise = FString::Printf(TEXT("%02d:00  %s · %s"),D.Due,*P->Label,*A.Label);
        if (A.Verb == EDeskVerb::Verify)
        {
            Run.Verified.Add(Id);
            D.bRoster = !Cases.People.Contains(Id);
            D.Clue = P->VerifyClue;
            D.Text = TEXT("纸联核验已回，去线索板比对原件。");
        }
        else if (A.Verb == EDeskVerb::Consult) D.Clue = P->LockerClue;
        else
        {
            const bool bEnough = Sources(Id,false) >= 2;
            D.Text = P->Label + FString(TEXT("  /  ")) + (!bEnough ? TEXT("依据不足，需不同来源。") :
                (Sources(Id,true) >= 2 ? TEXT("两份材料支持指控。") : TEXT("材料无法同时印证此人，核对时间和地点。")));
        }
        Note(TEXT("已受理  /  ") + D.Promise, Out);
        Schedule(D);
        break;
    case EDeskVerb::Search:
        D.Clue = P->SearchClue;
        D.Text = P->Label + TEXT("  /  搜查回执已送达。");
        Schedule(D);
        break;
    case EDeskVerb::Report:
    {
        D.Kind = EDeliveryKind::Report;
        D.bCorrect = P->bTarget;
        D.TrustChange = D.bCorrect ? Data->CorrectTrust : Data->WrongTrust;
        // Closing receipts still count. Dispatch only if the player can collect afterwards.
        if (D.bCorrect && D.Due < S.EndHour) D.Reward = Data->RewardItem;
        const TCHAR* Receipt = !D.bCorrect ? TEXT("误报，已确认不在场") :
            D.Reward.IsNone() ? TEXT("举报正确，交班时不再配送配给") : TEXT("举报正确，配给已送到门口");
        D.Text = P->Label + TEXT("  /  ") + Receipt;
        Schedule(D);
        break;
    }
    case EDeskVerb::Option:
    {
        const auto& C = *Data->Choice(Id);
        D.ChoiceEvent=S.ActiveEvent;
        S.ActiveEvent = NAME_None;
        if (O.FailPercent > 0)
        {
            if (Run.EventPlan.Hours[S.Hour].ChoiceRolls.FindRef(Id) <= O.FailPercent)
            {
                D.bFailed=true;
                Out.Add(EShiftFact::ChoiceFailed,S.Hour,Id);
                D.Text = TEXT("判定失败  /  ") + C.FailureText;
                Schedule(D);
                break;
            }
        }
        D.Clue = C.GrantClue;
        D.Changes = C.Changes;
        D.ExcludeEvents = C.ExcludeEvents;
        D.GrantItem = C.GrantItem;
        D.Text = C.Result;
        Schedule(D);
        if (const auto* E = Data->Event(C.FollowUp))
        {
            FShiftDelivery Later;
            Later.Kind = EDeliveryKind::FollowUp;
            Later.OriginId = C.FollowUp;
            Later.Due = C.FollowHour;
            Later.Clue = E->GrantClue;
            Later.GrantItem = E->GrantItem;
            Later.TriggerCost = E->TriggerCost;
            Later.Changes = E->Changes;
            Later.ExcludeEvents = E->Plan.ExcludeEvents;
            Later.Text = E->Title + TEXT("  /  ") + E->Message;
            Later.Promise = FString::Printf(TEXT("%02d:00  约定回访"),Later.Due);
            Schedule(Later);
        }
        break;
    }
    case EDeskVerb::Rest:
    case EDeskVerb::Wait: break;
    }
    if (O.Hours) Note(FString::Printf(TEXT("%s  →  %02d:00"), *A.Label,O.FinishHour), Out);
}

void FShiftModel::Step(const FDeskOffer& Offer, FShiftResult& Out)
{
    auto& S = Run.State;
    ++S.Hour;
    Out.Add(EShiftFact::HourAdvanced, S.Hour);
    Run.HeardThisHour = NAME_None;
    const bool bInDark = Run.Grid.bBlackout;
    // Execute has just revalidated this offer. Due deliveries are settled separately below.
    S.Vitals = Offer.After;
    if (bInDark) Note(TEXT("黑暗持续一小时，耳边的杂音更近了。"),Out);
    Run.Grid.Advance(Run.GridSeed,S.Hour,S.Hour < S.EndHour && S.Vitals.Satiety > 0);
    if (!bInDark && Run.Grid.bBlackout)
    {
        Out.Add(EShiftFact::PowerLost,S.Hour);
        Note(TEXT("电路跳闸，终端离线。检查配电箱，调回安全区即可复电。"),Out);
    }
    if (!S.Vitals.Satiety) { End(true, Out); return; }
    const FString Outcome = Resolve(Out);
    if (S.bEnded) return;
    if (S.Hour == S.EndHour) End(false, Out);
    else
    {
        Arrive(Out);
        // Prioritize the player's decision over incidental mail arriving in the same hour.
        if (!S.bEnded && !Outcome.IsEmpty() && S.ActiveEvent.IsNone()) Out.Feedback = Outcome;
    }
}

void FShiftModel::End(bool bDied, FShiftResult& Out)
{
    auto& S = Run.State;
    S.bEnded = true;
    S.bDead = bDied;
    S.ActiveEvent = NAME_None;
    Run.Queue.Reset();
    RefreshPromises();
    ++Archive.Completed;
    // Procedural IDs identify slots in one run only. Never carry their evidence into a different cast.
    for (FName Id : S.Evidence)
        if (const auto* Paper=Data->Clue(Id); Paper && Paper->bCanPin) Archive.Keepsakes.AddUnique(Id);
    Out.Add(EShiftFact::ShiftEnded, S.Hour, bDied ? FName("Death") : FName("EndHour"));
    Note(bDied ? TEXT("饱食归零。你没有等到下一次铃响。") : TEXT("本次值班结束。回执已归档。"), Out);
}
