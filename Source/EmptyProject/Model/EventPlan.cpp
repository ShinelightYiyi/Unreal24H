#include "Model/EventPlan.h"
#include "Model/ShiftModel.h"

bool FDeskEventRow::AllowsHour(int32 H) const
{
    if (!IsRandom()) return !IsCallback() && Hour==H;
    return H>=1 && H<=22 && Plan.Periods.Contains(H/6+1);
}

int32 FDeskEventRow::FirstHour() const
{
    for (int32 H=0; H<24; ++H) if (AllowsHour(H)) return H;
    return -1;
}

int32 FDeskEventRow::LastHour() const
{
    for (int32 H=23; H>=0; --H) if (AllowsHour(H)) return H;
    return -1;
}

namespace
{
// Independent streams keep the calendar, pool membership and choice risk unrelated.
uint32 EventKey(int32 Seed, uint32 Domain, FName Id)
{
    return HashCombine(uint32(Seed)^Domain, FCrc::StrCrc32(*Id.ToString().ToLower()));
}

bool Permitted(const UShiftSettings& D,const FShiftRun& Run,FName Id,FString* Reason=nullptr)
{
    auto Block=[Reason](const TCHAR* Why){ if (Reason) *Reason=Why; return false; };
    const auto* Event=D.Event(Id);
    if (!Event || Run.Seen.Contains(Id) || Run.Excluded.Contains(Id)) return Block(TEXT("已发生或被排除"));
    const auto& P=Event->Plan;
    if (!P.Thread.IsNone() && !Run.EventPlan.Threads.Contains(P.Thread)) return Block(TEXT("本轮未选入任务线"));
    if (!P.RequireEvent.IsNone() && !Run.Seen.Contains(P.RequireEvent)) return Block(TEXT("等待前置事件"));
    if (!P.RequireChoice.IsNone() && (Run.EventChoices.FindRef(P.RequireEvent)!=P.RequireChoice ||
        Run.FailedEvents.Contains(P.RequireEvent))) return Block(TEXT("需要前置选项成功"));
    if (!Event->RequireClue.IsNone() && !Run.State.Evidence.Contains(Event->RequireClue)) return Block(TEXT("缺少前置线索"));
    return FStoryVariables::Matches(D,Run,*Event,Reason);
}
}

FEventPlan FEventPlan::Build(const UShiftSettings& D,int32 InSeed)
{
    FEventPlan Plan;
    Plan.Seed=InSeed;
    Plan.Hours.SetNum(24);
    for (const auto& Thread : D.EventRules.Threads)
    {
        FRandomStream Die(EventKey(InSeed,0x54485244u,Thread.Id));
        if (!Thread.Id.IsNone() && Die.RandRange(1,100)<=Thread.Chance) Plan.Threads.AddUnique(Thread.Id);
    }
    Plan.Threads.Sort(FNameLexicalLess());
    // The authoring page also previews incomplete drafts. Never index an invalid period.
    if (!D.Events || !D.Options) return Plan;
    TArray<FName> Keys=D.Events->GetRowNames();
    Keys.Sort([&](FName L,FName R)
    {
        const auto& A=*D.Event(L);
        const auto& B=*D.Event(R);
        if (A.Priority!=B.Priority) return A.Priority>B.Priority;
        if ((A.Chance==100)!=(B.Chance==100)) return A.Chance!=100;
        return L.LexicalLess(R);
    });
    const auto Options=D.Options->GetRowNames();
    for (int32 H=0; H<24; ++H)
    {
        auto& Slot=Plan.Hours[H];
        FRandomStream Fixed(HashCombineFast(uint32(InSeed),uint32(H)));
        for (FName Id:Keys)
        {
            const auto& Row=*D.Event(Id);
            if (!Row.IsRandom() && Row.AllowsHour(H) &&
                (Row.Plan.Thread.IsNone() || Plan.Threads.Contains(Row.Plan.Thread)) &&
                Fixed.RandRange(1,100)<=Row.Chance) Slot.Fixed.Add(Id);
        }
        // Pre-roll even unvisited branches. The player's sanity determines the threshold at commit time.
        const uint32 Risk=HashCombine(uint32(InSeed)^0x5249534Bu,uint32(H));
        for (FName Option:Options)
        {
            const auto* Row=D.Choice(Option);
            if (!Row || !Row->bSanityRisk) continue;
            FRandomStream Roll(int32(HashCombine(Risk,FCrc::StrCrc32(*Option.ToString()))));
            Slot.ChoiceRolls.Add(Option,Roll.RandRange(1,100));
        }
    }
    for (int32 I=0; I<4 && D.EventRules.Periods.IsValidIndex(I); ++I)
    {
        const auto& Budget=D.EventRules.Periods[I];
        FRandomStream Times(HashCombine(uint32(InSeed)^0x534C4F54u,uint32(I)));
        TArray<int32> Hours;
        for (int32 H=6*I; H<6*I+6; ++H)
            if (H>0 && H<23 && Plan.Hours[H].Fixed.IsEmpty()) Hours.Add(H);
        const int32 Min=FMath::Clamp(Budget.Min,1,5);
        const int32 Count=FMath::Min(Hours.Num(),Times.RandRange(Min,FMath::Clamp(Budget.Max,Min,5)));
        for (int32 N=0; N<Count; ++N)
        {
            const int32 Index=Times.RandRange(0,Hours.Num()-1);
            const int32 H=Hours[Index];
            Hours.RemoveAtSwap(Index);
            auto& Slot=Plan.Hours[H];
            Slot.bRandomSlot=true;
            for (FName Id : Keys)
            {
                const auto& Row=*D.Event(Id);
                if (!Row.IsRandom() || !Row.AllowsHour(H) ||
                    (!Row.Plan.Thread.IsNone() && !Plan.Threads.Contains(Row.Plan.Thread))) continue;
                FRandomStream Admission(EventKey(InSeed,0x504F4F4Cu+H,Id));
                if (Admission.RandRange(1,100)<=Row.Chance) Slot.Candidates.Add(Id);
            }
            // A stable ID sort precedes each shuffle. Equal priorities never depend on table iteration order.
            FRandomStream Order(HashCombine(uint32(InSeed)^0x4F524452u,uint32(H)));
            for (int32 Begin=0; Begin<Slot.Candidates.Num();)
            {
                int32 End=Begin+1;
                const int32 Priority=D.Event(Slot.Candidates[Begin])->Priority;
                while (End<Slot.Candidates.Num() && D.Event(Slot.Candidates[End])->Priority==Priority) ++End;
                for (int32 J=Begin; J<End-1; ++J) Slot.Candidates.Swap(J,Order.RandRange(J,End-1));
                Begin=End;
            }
        }
    }
    return Plan;
}

bool FEventPlan::Compatible(const UShiftSettings& D,int32 InSeed) const
{
    if (Seed!=InSeed || Hours.Num()!=24) return false;
    // Compare against the versioned recipe, never replace a saved plan on resume.
    const FEventPlan Expected=Build(D,InSeed);
    if (Threads!=Expected.Threads) return false;
    for (int32 H=0;H<24;++H)
    {
        const auto& A=Hours[H];
        const auto& B=Expected.Hours[H];
        if (A.bRandomSlot!=B.bRandomSlot || A.Fixed!=B.Fixed || A.Candidates!=B.Candidates ||
            !A.ChoiceRolls.OrderIndependentCompareEqual(B.ChoiceRolls)) return false;
    }
    return true;
}

void FEventPlan::Validate(const UShiftSettings& D,TArray<FString>& Errors)
{
    const auto& Rules=D.EventRules;
    if (Rules.Periods.Num()!=4) Errors.Add(TEXT("事件调度需要四个六小时时间段"));
    for (const auto& Period:Rules.Periods)
        if (Period.Min<1 || Period.Max>5 || Period.Min>Period.Max)
            Errors.Add(TEXT("每段随机名额应满足 1 ≤ 最少 ≤ 最多 ≤ 5"));
    TSet<FName> Threads;
    for (const auto& Thread:Rules.Threads)
    {
        if (Thread.Id.IsNone() || Threads.Contains(Thread.Id) || !FMath::IsWithinInclusive(Thread.Chance,0,100))
            Errors.Add(TEXT("任务线 ID 为空、重复或入选概率无效  ")+Thread.Id.ToString());
        Threads.Add(Thread.Id);
    }
    auto CheckExclusions=[&](FName Owner,const TArray<FName>& List)
    {
        TSet<FName> Seen;
        for (FName Excluded:List)
        {
            const auto* Row=D.Event(Excluded);
            if (!Row || Row->IsCallback() || Seen.Contains(Excluded))
                Errors.Add(Owner.ToString()+TEXT("  排除对象不存在、重复或为承诺回访  ")+Excluded.ToString());
            Seen.Add(Excluded);
        }
    };
    for (FName Id:D.Options->GetRowNames()) CheckExclusions(Id,D.Choice(Id)->ExcludeEvents);
    for (FName Id:D.Events->GetRowNames())
    {
        const auto& E=*D.Event(Id);
        const auto& P=E.Plan;
        auto Error=[&](const TCHAR* Text){Errors.Add(Id.ToString()+TEXT("  ")+Text);};
        TSet<int32> Periods;
        for (int32 Period:P.Periods)
        {
            if (Period<1 || Period>4 || Periods.Contains(Period)) Error(TEXT("随机时段只能选 1 至 4，不能重复"));
            Periods.Add(Period);
        }
        if (!P.Thread.IsNone() && !Threads.Contains(P.Thread)) Error(TEXT("任务线不存在"));
        if (E.IsCallback() && (!P.Thread.IsNone() || !E.Conditions.IsEmpty() || !E.RequireClue.IsNone() ||
            !P.RequireEvent.IsNone() || !P.RequireChoice.IsNone())) Error(TEXT("已预约的回访不能再设置入选条件"));
        CheckExclusions(Id,P.ExcludeEvents);
        if (P.ExcludeEvents.Contains(Id)) Error(TEXT("不能排除自身"));
        for (FName Option:E.Choices)
            if (const auto* C=D.Choice(Option); C && C->ExcludeEvents.Contains(Id)) Error(TEXT("选项不能排除自身事件"));
        if (P.RequireEvent.IsNone() && !P.RequireChoice.IsNone()) Error(TEXT("前置选项需要指定来源事件"));
        if (P.RequireEvent.IsNone()) continue;
        const auto* Parent=D.Event(P.RequireEvent);
        if (!Parent) {Error(TEXT("前置事件不存在"));continue;}
        if (!P.RequireChoice.IsNone() && !Parent->Choices.Contains(P.RequireChoice)) Error(TEXT("前置选项不属于来源事件"));
        if (!Parent->IsCallback() && Parent->FirstHour()>=E.LastHour()) Error(TEXT("没有晚于前置事件的触发时间"));
        if (Parent->Plan.ExcludeEvents.Contains(Id)) Error(TEXT("前置事件同时排除了当前事件"));
        if (const auto* C=D.Choice(P.RequireChoice); C && C->ExcludeEvents.Contains(Id))
            Error(TEXT("前置选项同时排除了当前事件"));
        TSet<FName> Visited;
        for (FName Node=Id; !Node.IsNone();)
        {
            if (Visited.Contains(Node)) {Error(TEXT("前置事件循环依赖"));break;}
            Visited.Add(Node);
            const auto* Event=D.Event(Node);
            Node=Event ? Event->Plan.RequireEvent : NAME_None;
        }
    }
}

FName FEventPlan::Select(const UShiftSettings& D,const FShiftRun& Run) const
{
    if (!Hours.IsValidIndex(Run.State.Hour)) return NAME_None;
    const auto& Slot=Hours[Run.State.Hour];
    for (FName Id:Slot.Fixed) if (Permitted(D,Run,Id)) return Id;
    for (FName Id:Slot.Candidates) if (Permitted(D,Run,Id)) return Id;
    return NAME_None;
}

FString FEventPlan::Status(const UShiftSettings& D,const FShiftRun& Run,FName Id) const
{
    const auto* E=D.Event(Id);
    if (!E) return TEXT("事件不存在");
    if (Run.State.ActiveEvent==Id) return TEXT("处理中");
    if (Run.Seen.Contains(Id))
    {
        const FName Option=Run.EventChoices.FindRef(Id);
        if (Option.IsNone()) return TEXT("已触发");
        return FString(Run.FailedEvents.Contains(Id) ? TEXT("已失败 · ") : TEXT("已完成 · "))+Option.ToString();
    }
    if (Run.Excluded.Contains(Id)) return TEXT("已排除");
    if (E->IsCallback())
    {
        for (const auto& Pending:Run.Queue)
            if (Pending.Kind==EDeliveryKind::FollowUp && Pending.OriginId==Id)
                return FString::Printf(TEXT("已预约 %02d:00"),Pending.Due);
        return TEXT("未预约");
    }
    if (Run.State.bEnded) return TEXT("本轮已结束");
    if (!E->Plan.Thread.IsNone() && !Threads.Contains(E->Plan.Thread)) return TEXT("本轮未选入任务线");
    // Walk the chain backwards. Each ordinary prerequisite needs a distinct earlier slot.
    // Conditions can still change. Never permanently lock a branch merely for a low variable.
    int32 Deadline=FMath::Min(Run.State.EndHour,Hours.Num());
    FName Node=Id;
    while (const auto* Candidate=D.Event(Node))
    {
        if (Candidate->IsCallback()) break;
        int32 Last=Deadline-1;
        while (Last>Run.State.Hour && !Hours[Last].Fixed.Contains(Node) && !Hours[Last].Candidates.Contains(Node)) --Last;
        if (Last<=Run.State.Hour)
            return Node==Id ? TEXT("已过期或本轮无后续名额") : TEXT("已排除 · 前置已过期或未入选");
        Deadline=Last;
        const auto& P=Candidate->Plan;
        Node=P.RequireEvent;
        if (Node.IsNone()) break;
        if (Run.Excluded.Contains(Node)) return TEXT("已排除 · 前置事件不可达");
        if (Run.Seen.Contains(Node))
        {
            if (!P.RequireChoice.IsNone() && Run.State.ActiveEvent!=Node &&
                (Run.EventChoices.FindRef(Node)!=P.RequireChoice || Run.FailedEvents.Contains(Node)))
                return TEXT("已排除 · 前置分支未成功");
            break;
        }
    }
    FString Reason;
    if (!Permitted(D,Run,Id,&Reason)) return Reason;
    return Run.State.Hour<E->FirstHour() ? TEXT("时间未到") : TEXT("条件满足，等待候选整点");
}
