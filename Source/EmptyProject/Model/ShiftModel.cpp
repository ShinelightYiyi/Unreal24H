#include "Model/ShiftModel.h"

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
    const auto* C = Data->Clue(Id);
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
    Note(TEXT("调档完成。两张替班工卡已送达，白板已更新。"), Out);
}

FShiftResult FShiftModel::Start(EShiftMemory Memory, int32 Seed)
{
    if (!Data || Memory > EShiftMemory::Operator) return {};
    const int32 Next = View().Revision + 1;
    Run = FShiftRun();
    Run.Seed = Seed;
    Run.RulesVersion = Data->RulesVersion;
    FOfficeSnapshot& S = Run.State;
    S.RunId = FGuid::NewGuid();
    S.Revision = Next;
    FShiftResult Out;
    Out.bAccepted = true;
    Out.RunId = S.RunId;
    S.Vitals = Data->Initial;
    S.EndHour = Data->EndHour;
    S.Memory = Memory;
    for (FName Id : Data->Items->GetRowNames()) S.Stock.Add(Id, Data->Item(Id)->Initial);
    for (FName Id : Data->Characters->GetRowNames())
        if (Data->Person(Id)->bOnFirstCard) S.People.Add(Id);
    Note(TEXT("11 号，找出偷换交接记录的人。先拆开补给袋，再到终端核验纸联。"), Out);
    Arrive(Out);
    return Out;
}

int32 FShiftModel::Sources(FName P, bool bOnlySupporting) const
{
    TSet<FName> Unique;
    for (const auto& Pin : View().Pins)
    {
        if (Pin.Person != P) continue;
        const auto* C = Data->Clue(Pin.Clue);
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
    if (V == EDeskVerb::Option)
    {
        const auto* Event = Data->Event(S.ActiveEvent);
        const auto* C = Data->Choice(Q.Subject);
        if (!C || !Event || !Event->Choices.Contains(Q.Subject) || Q.Action != C->Action)
            return Deny(TEXT("现场已改变"));
        O.Warning = C->Warning;
    }
    else if (!S.ActiveEvent.IsNone() && V != EDeskVerb::UseItem && V != EDeskVerb::Pin)
        return Deny(TEXT("请先处理当前事件"));
    if (A->Memory != EShiftMemory::None && A->Memory != S.Memory)
        return Deny(A->Memory == EShiftMemory::Worker ? TEXT("需要工人回忆") : TEXT("需要终端熟练工"));
    if (O.FinishHour > S.EndHour) return Deny(TEXT("无法在交班前完成"));
    if (S.Vitals.Trust < A->MinTrust) return Deny(TEXT("政府信任不足"));
    if (!S.Vitals.CanPay(A->Cost)) return Deny(TEXT("资源不足，支付后饱食必须大于零"));
    if (V == EDeskVerb::OpenBag && S.bBagOpen) return Deny(TEXT("纸袋已打开"));
    if (V == EDeskVerb::UseItem && (!Data->Item(Q.Subject) || S.Stock.FindRef(Q.Subject) <= 0))
        return Deny(TEXT("库存不足"));
    if (V != EDeskVerb::Wait && V != EDeskVerb::OpenBag && V != EDeskVerb::UseItem && V != EDeskVerb::Option)
    {
        if (!S.bBagOpen) return Deny(TEXT("先在补给架拆开纸袋"));
        const auto* P = Data->Person(Q.Subject);
        if (!P || !S.People.Contains(Q.Subject)) return Deny(TEXT("人物未解锁"));
        const int32 Depth = S.Depth.FindRef(Q.Subject);
        if (V == EDeskVerb::Verify || V == EDeskVerb::Hypothesis || V == EDeskVerb::Consult)
        {
            if (Run.Queue.ContainsByPredicate([](const FShiftDelivery& D){ return D.Kind == EDeliveryKind::Consultation; }))
                return Deny(TEXT("本小时已提交咨询"));
            if (V == EDeskVerb::Verify && Run.Verified.Contains(Q.Subject)) return Deny(TEXT("已核验此人纸联"));
            if (V == EDeskVerb::Consult && (!Depth || S.Evidence.Contains(P->LockerClue)))
                return Deny(TEXT("需先共鸣且未取得原件"));
            if (V == EDeskVerb::Hypothesis && Sources(Q.Subject, false) == 0) return Deny(TEXT("先在白板挂上材料"));
            O.Warning = TEXT("下个整点回信，可继续其他行动");
        }
        if (V == EDeskVerb::Pin)
        {
            const auto* C = Data->Clue(Q.Evidence);
            if (!C || !C->bCanPin || !S.Evidence.Contains(Q.Evidence)) return Deny(TEXT("无法作为证据"));
        }
        if (V == EDeskVerb::Search && S.Evidence.Contains(P->SearchClue)) return Deny(TEXT("该项材料已取得"));
        if (V == EDeskVerb::Report)
        {
            if (S.Reports.Contains(Q.Subject)) return Deny(TEXT("本轮已举报"));
            const int32 Required = S.Vitals.Trust < Data->LowTrust ? 2 : 1;
            if (Sources(Q.Subject, false) < Required)
                return Deny(Required == 2 ? TEXT("低信任需两份独立原件") : TEXT("需要在白板挂一份原件"));
            O.Warning = FString::Printf(TEXT("不可撤回。误报信任 %+d，当事人本轮不再受理。"), Data->WrongTrust);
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
    O.After.Add(O.Cost,-1);
    if (O.Hours) O.After.Add(Data->HourlyCost,-1);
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
    Apply(Q, Offer, Out);
    if (Offer.Hours) Step(Out);
    else Resolve(Out);
    return Out;
}

void FShiftModel::Apply(const FDeskRequest& Q, const FDeskOffer& O, FShiftResult& Out)
{
    const auto& A = *Data->Action(Q.Action);
    auto& S = Run.State;
    S.Vitals.Add(O.Cost, -1);
    FShiftDelivery D;
    D.OriginId = Q.Action;
    D.Subject = Q.Subject;
    D.Due = O.FinishHour;
    const FName Id = Q.Subject;
    const auto* P = Data->Person(Id);
    switch (A.Verb)
    {
    case EDeskVerb::OpenBag:
        for (FName Key : Data->Items->GetRowNames()) S.Stock.FindOrAdd(Key) += Data->Item(Key)->InBag;
        S.bBagOpen = true;
        Give(Data->BagClue, Out);
        Note(TEXT("纸袋底有张蓝色纸联。去终端选人核验，再拨动时钟。"), Out);
        break;
    case EDeskVerb::UseItem:
        --S.Stock.FindChecked(Id);
        S.Vitals.Add(Data->Item(Id)->Restore);
        Note(TEXT("使用  /  ") + Data->Item(Id)->Label, Out);
        break;
    case EDeskVerb::Pin:
        Out.Feedback = TEXT("白板关系已更新。");
        if (S.Pinned(Id,Q.Evidence))
            S.Pins.RemoveAll([&](const FDeskPin& Pin){return Pin.Person == Id && Pin.Clue == Q.Evidence;});
        else S.Pins.Add(FDeskPin{Id,Q.Evidence});
        break;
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
            D.bRoster = true;
            D.Clue = P->VerifyClue;
            D.Text = TEXT("纸联核验已回，去白板比对原件。");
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
        D.Kind = EDeliveryKind::Report;
        D.bCorrect = P->bTarget;
        D.TrustChange = D.bCorrect ? Data->CorrectTrust : Data->WrongTrust;
        if (D.bCorrect) D.Reward = Data->RewardItem;
        D.Text = FString::Printf(TEXT("%s  /  %s   信任 %+d"), *P->Label,
            D.bCorrect ? TEXT("举报正确，配给已入库") : TEXT("误报，已确认不在场"), D.TrustChange);
        Schedule(D);
        break;
    case EDeskVerb::Option:
    {
        const auto& C = *Data->Choice(Id);
        S.ActiveEvent = NAME_None;
        D.Clue = C.GrantClue;
        D.Text = C.Result;
        Schedule(D);
        if (const auto* E = Data->Event(C.FollowUp))
        {
            FShiftDelivery Later;
            Later.Kind = EDeliveryKind::FollowUp;
            Later.OriginId = C.FollowUp;
            Later.Due = C.FollowHour;
            Later.Clue = E->GrantClue;
            Later.Text = E->Title + TEXT("  /  ") + E->Message;
            Later.Promise = FString::Printf(TEXT("%02d:00  约定回访"),Later.Due);
            Schedule(Later);
        }
        break;
    }
    case EDeskVerb::Wait: break;
    }
    if (O.Hours) Note(FString::Printf(TEXT("%s  →  %02d:00"), *A.Label,O.FinishHour), Out);
}

void FShiftModel::Step(FShiftResult& Out)
{
    auto& S = Run.State;
    ++S.Hour;
    Out.Add(EShiftFact::HourAdvanced, S.Hour);
    Run.HeardThisHour = NAME_None;
    S.Vitals.Add(Data->HourlyCost,-1);
    if (!S.Vitals.Satiety) { End(true, Out); return; }
    Resolve(Out);
    if (S.Hour == S.EndHour) End(false, Out);
    else Arrive(Out);
}

void FShiftModel::End(bool bDied, FShiftResult& Out)
{
    auto& S = Run.State;
    S.bEnded = true;
    S.bDead = bDied;
    Run.Queue.Reset();
    RefreshPromises();
    ++Archive.Completed;
    for (FName Id : S.Evidence) if (Data->Clue(Id)->bCanPin) Archive.Keepsakes.AddUnique(Id);
    Out.Add(EShiftFact::ShiftEnded, S.Hour, bDied ? FName("Death") : FName("EndHour"));
    Note(bDied ? TEXT("饱食归零。你没有等到下一次铃响。") : TEXT("本次值班结束。回执已归档。"), Out);
}
