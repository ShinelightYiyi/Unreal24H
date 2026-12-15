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

void FShiftModel::Note(const FString& Text)
{
    if (!Text.IsEmpty())
        Run.State.Journal.Insert(FString::Printf(TEXT("%02d:00   %s"), View().Hour, *Text), 0);
}

void FShiftModel::Give(FName Id)
{
    const auto* C = Data->Clue(Id);
    if (C && !View().Evidence.Contains(Id))
    {
        Run.State.Evidence.Add(Id);
        Note(TEXT("收件  /  ") + C->Label + TEXT("    ") + C->Body);
    }
}

void FShiftModel::Roster()
{
    if (View().bRosterOpen) return;
    Run.State.bRosterOpen = true;
    for (FName Id : Data->Characters->GetRowNames()) Run.State.People.AddUnique(Id);
    Note(TEXT("调档完成。两张替班工卡已送达，白板已更新。"));
}

void FShiftModel::Start(EShiftMemory Memory, int32 Seed)
{
    const int32 Next = View().Revision + 1;
    Run = FShiftRun();
    Run.Seed = Seed;
    Run.RulesVersion = Data->RulesVersion;
    FOfficeSnapshot& S = Run.State;
    S.Revision = Next;
    S.Vitals = Data->Initial;
    S.EndHour = Data->EndHour;
    S.Memory = Memory;
    for (FName Id : Data->Items->GetRowNames()) S.Stock.Add(Id, Data->Item(Id)->Initial);
    for (FName Id : Data->Characters->GetRowNames())
        if (Data->Person(Id)->bOnFirstCard) S.People.Add(Id);
    Note(TEXT("11 号，找出偷换交接记录的人。先拆开补给袋，再到终端核验纸联。"));
    Arrive();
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
    if (S.Revision != Q.Revision) return Deny(TEXT("状态已更新，请重新选择"));
    const auto* A = Data->Action(Q.Action);
    if (!A) return Deny(TEXT("行动配置不存在"));
    const auto V = A->Verb;
    O.Cost = A->Cost;
    O.Hours = A->Hours + int32(A->Hours > 0 && A->bStrenuous && Data->IsDehydrated(S.Vitals.Water));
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
        return Deny(TEXT("请先处理打印机旁的事件"));
    if (S.Remaining && (O.Hours || V != EDeskVerb::Option)) return Deny(TEXT("行动进行中，只能即时回应"));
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
            if (!S.PendingConsult.IsEmpty()) return Deny(TEXT("本小时已提交咨询"));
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
    for (int32 I=0; I<O.Hours && O.After.Satiety; ++I) O.After.Add(Data->HourlyCost,-1);
    if (!O.After.Satiety)
        O.Warning = TEXT("警告：本行动将使饱食归零。") + O.Warning;
    return O;
}

void FShiftModel::Schedule(FShiftDelivery D)
{
    if (!D.Promise.IsEmpty()) Run.State.Promises.Add(D.Promise);
    Run.Queue.Add(MoveTemp(D));
}

void FShiftModel::Resolve()
{
    auto& S = Run.State;
    for (int32 I = 0; I < Run.Queue.Num();)
    {
        if (Run.Queue[I].Due > S.Hour) { ++I; continue; }
        const FShiftDelivery D = Run.Queue[I];
        Run.Queue.RemoveAt(I);
        S.Promises.RemoveSingle(D.Promise);
        if (D.bConsult) S.PendingConsult.Reset();
        if (D.bRoster) Roster();
        if (!D.Report.IsNone())
        {
            if (S.Reports.Contains(D.Report)) continue;
            S.Reports.Add(D.Report, D.bCorrect);
            S.Vitals.Trust = FMath::Clamp(S.Vitals.Trust + D.TrustChange, 0, 100);
            if (!D.Reward.IsNone()) S.Stock.FindOrAdd(D.Reward)++;
        }
        Give(D.Clue);
        Note(D.Text);
    }
}

bool FShiftModel::Accept(const FDeskRequest& Q)
{
    const FDeskOffer O = Preview(Q);
    if (!O.Allowed()) return false;
    const auto& A = *Data->Action(Q.Action);
    auto& S = Run.State;
    ++S.Revision;
    S.Vitals.Add(O.Cost, -1);
    if (O.Hours) S.Remaining = O.Hours;
    FShiftDelivery D;
    D.Due = O.FinishHour;
    const FName Id = Q.Subject;
    const auto* P = Data->Person(Id);
    switch (A.Verb)
    {
    case EDeskVerb::OpenBag:
        for (FName Key : Data->Items->GetRowNames()) S.Stock.FindOrAdd(Key) += Data->Item(Key)->InBag;
        S.bBagOpen = true;
        Give(Data->BagClue);
        Note(TEXT("纸袋底有张蓝色纸联。去终端选人核验，再拨动时钟。"));
        break;
    case EDeskVerb::UseItem:
        --S.Stock.FindChecked(Id);
        S.Vitals.Add(Data->Item(Id)->Restore);
        Note(TEXT("使用  /  ") + Data->Item(Id)->Label);
        break;
    case EDeskVerb::Pin:
        if (S.Pinned(Id,Q.Evidence))
            S.Pins.RemoveAll([&](const FDeskPin& Pin){return Pin.Person == Id && Pin.Clue == Q.Evidence;});
        else S.Pins.Add(FDeskPin{Id,Q.Evidence});
        break;
    case EDeskVerb::Listen:
    case EDeskVerb::Deepen:
        Run.HeardThisHour = Id;
        S.Depth.FindOrAdd(Id)++;
        Note(TEXT("主观记录  /  ") + P->Label + TEXT("   ") + (A.Verb == EDeskVerb::Listen ? P->Voice : P->Memory));
        break;
    case EDeskVerb::Original:
        Run.Redeemed.Add(Id);
        Give(P->LockerClue);
        break;
    case EDeskVerb::Hypothesis:
    case EDeskVerb::Consult:
    case EDeskVerb::Verify:
        D.bConsult = true;
        D.Due = S.Hour + 1;
        D.Promise = FString::Printf(TEXT("%02d:00  %s · %s"),D.Due,*P->Label,*A.Label);
        S.PendingConsult = D.Promise;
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
        Note(TEXT("已受理  /  ") + D.Promise);
        Schedule(D);
        break;
    case EDeskVerb::Search:
        D.Clue = P->SearchClue;
        D.Text = P->Label + TEXT("  /  搜查回执已送达。");
        Schedule(D);
        break;
    case EDeskVerb::Report:
        D.Report = Id;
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
    if (O.Hours) Note(FString::Printf(TEXT("%s  →  %02d:00"), *A.Label,O.FinishHour));
    Resolve();
    return true;
}

void FShiftModel::Trigger(FName Id)
{
    const auto* E = Data->Event(Id);
    if (!E || !View().ActiveEvent.IsNone()) return;
    Run.Seen.AddUnique(Id);
    Give(E->GrantClue);
    if (E->Choices.Num()) Run.State.ActiveEvent = Id;
    Note(E->Title + TEXT("  /  ") + E->Message);
}

void FShiftModel::Arrive()
{
    const auto& S = View();
    TArray<FName> Keys = Data->Events->GetRowNames();
    Keys.Sort([&](FName A, FName B)
    {
        const auto& Left = *Data->Event(A);
        const auto& Right = *Data->Event(B);
        if (Left.Priority != Right.Priority) return Left.Priority > Right.Priority;
        // At equal priority a guaranteed event is the fallback for probabilistic ones.
        if ((Left.Chance == 100) != (Right.Chance == 100)) return Left.Chance != 100;
        return A.LexicalLess(B);
    });
    FRandomStream Dice(HashCombineFast(uint32(Run.Seed), uint32(S.Hour)));
    FName Hit;
    for (FName Id : Keys)
    {
        const auto& E = *Data->Event(Id);
        if (E.Hour == S.Hour && !Run.Seen.Contains(Id)
            && (E.RequireClue.IsNone() || S.Evidence.Contains(E.RequireClue))
            && Dice.RandRange(1,100) <= E.Chance) { Hit = Id; break; }
    }
    const auto* E = Data->Event(Hit);
    if (Data->HourlyClues.IsValidIndex(S.Hour-1))
    {
        FName Brief = Data->HourlyClues[S.Hour-1];
        if (E && E->bHoldBrief && !Brief.IsNone())
        {
            FShiftDelivery Held;
            Held.Due = S.Hour + 1;
            Held.Clue = Brief;
            Held.Text = TEXT("缺件已经补发，见白板。");
            Held.Promise = FString::Printf(TEXT("%02d:00  缺件补发"),Held.Due);
            Schedule(Held);
        }
        else Give(Brief);
    }
    if (S.Hour == Data->BackupRosterHour) Roster();
    if (E) Trigger(Hit);
}

void FShiftModel::End(bool bDied)
{
    auto& S = Run.State;
    S.bEnded = true;
    S.bDead = bDied;
    ++Archive.Completed;
    for (FName Id : S.Evidence) if (Data->Clue(Id)->bCanPin) Archive.Keepsakes.AddUnique(Id);
    Note(bDied ? TEXT("饱食归零。你没有等到下一次铃响。") : TEXT("本次值班结束。回执已归档。"));
}

bool FShiftModel::NeedsStep() const
{
    return !View().bEnded && View().Remaining > 0 && View().ActiveEvent.IsNone();
}

bool FShiftModel::Step()
{
    if (!NeedsStep()) return false;
    auto& S = Run.State;
    ++S.Hour;
    ++S.Revision;
    --S.Remaining;
    Run.HeardThisHour = NAME_None;
    S.Vitals.Add(Data->HourlyCost, -1);
    if (!S.Vitals.Satiety) { End(true); return true; }
    Resolve();
    if (S.Hour >= S.EndHour) End(false);
    else Arrive();
    return true;
}

bool FShiftModel::Compatible(const FShiftRun& R) const
{
    const auto& S = R.State;
    if (!Data || Data->RulesVersion != R.RulesVersion || S.EndHour != Data->EndHour ||
        S.Hour < 0 || S.Hour > S.EndHour || S.Remaining < 0 || S.Hour + S.Remaining > S.EndHour ||
        (!S.ActiveEvent.IsNone() && !Data->Event(S.ActiveEvent)) || S.People.IsEmpty()) return false;
    for (FName Id : S.People) if (!Data->Person(Id)) return false;
    for (FName Id : S.Evidence) if (!Data->Clue(Id)) return false;
    if (!StaticEnum<EShiftMemory>()->IsValidEnumValue(int64(S.Memory)) || (!S.bEnded && S.Hour == S.EndHour)) return false;
    for (const auto& Entry : S.Stock) if (!Data->Item(Entry.Key) || Entry.Value < 0) return false;
    for (const auto& Entry : S.Reports) if (!Data->Person(Entry.Key)) return false;
    for (const auto& Pin : S.Pins) if (!S.People.Contains(Pin.Person) || !S.Evidence.Contains(Pin.Clue)) return false;
    for (const auto& D : R.Queue)
        if ((!D.Clue.IsNone() && !Data->Clue(D.Clue)) || (!D.Reward.IsNone() && !Data->Item(D.Reward)) ||
            (!D.Report.IsNone() && !Data->Person(D.Report))) return false;
    return true;
}
