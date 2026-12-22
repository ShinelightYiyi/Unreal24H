#include "AuthoringCase.h"
#include "Model/ShiftData.h"

namespace AuthoringCase
{
namespace
{
// Lower bounds for event prerequisites, not a second game simulation. Resources,
// memory, player choices and competing events can all make a route unavailable.
struct FEntry
{
    int32 First = MAX_int32;
    int32 FirstWithoutRandomEvent = MAX_int32;

    void Add(int32 Hour, bool bRandomEvent)
    {
        First = FMath::Min(First,Hour);
        if (!bRandomEvent) FirstWithoutRandomEvent = FMath::Min(FirstWithoutRandomEvent,Hour);
    }
};
}

FGraph Build(const UShiftSettings& D)
{
    FGraph Graph;
    if (!D.Characters || !D.Clues || !D.Events || !D.Actions || !D.Options)
    {
        Graph.Errors.Add(TEXT("案件图缺少人物、线索、事件、行动或选项表。"));
        return Graph;
    }

    TMap<FName,FEntry> Entries;
    auto Source = [&](const FEdge& Edge, int32 First, bool bRandom = false, bool bDraw = true)
    {
        if (!D.Clue(Edge.Clue)) return;
        if (bDraw) Graph.Edges.Add(Edge);
        if (First != MAX_int32) Entries.FindOrAdd(Edge.Clue).Add(First,bRandom);
    };

    // Arrive picks an event before the ordinary hourly material is handed out.
    // A held brief arrives before the next hour's draw, so the bound is the same.
    TSet<EDeskVerb> Actions;
    for (FName Id : D.Actions->GetRowNames())
        if (const auto* Row = D.Action(Id)) Actions.Add(Row->Verb);
    const bool bLocker = Actions.Contains(EDeskVerb::Listen) && (Actions.Contains(EDeskVerb::Consult) ||
        (Actions.Contains(EDeskVerb::Deepen) && Actions.Contains(EDeskVerb::Original)));
    Source({EKind::Bag,D.BagClue},Actions.Contains(EDeskVerb::OpenBag) ? 1 : MAX_int32);
    for (int32 I=0; I<D.HourlyClues.Num(); ++I)
    {
        const int32 Slot = I+1;
        Source({EKind::Hourly,D.HourlyClues[I],{},{},{},Slot},Slot<24 ? Slot+1 : MAX_int32);
    }

    for (FName Person : D.Characters->GetRowNames())
    {
        const auto* Row = D.Person(Person);
        if (!Row) continue;
        Source({EKind::Verify,Row->VerifyClue,Person},Actions.Contains(EDeskVerb::Verify) ? 1 : MAX_int32);
        Source({EKind::Search,Row->SearchClue,Person},Actions.Contains(EDeskVerb::Search) ? 1 : MAX_int32);
        Source({EKind::Locker,Row->LockerClue,Person},bLocker ? 1 : MAX_int32);
    }

    // Walk hours in order. A windowed event can obtain a prerequisite after
    // its first slot. Keep one set of links without claiming a fixed hour.
    TArray<FName> Events = D.Events->GetRowNames();
    Events.RemoveAll([&](FName Id){ return !D.Event(Id) || D.Event(Id)->IsCallback(); });
    Events.Sort(FNameLexicalLess());
    TSet<FName> Appointments;
    TSet<FName> Projected;
    for (int32 Hour=0;Hour<24;++Hour)
    for (FName Id : Events)
    {
        const auto& Event = *D.Event(Id);
        if (Projected.Contains(Id) || !Event.AllowsHour(Hour)) continue;
        const int32 DisplayHour = Event.IsRandom() ? INDEX_NONE : Hour;
        bool bPossible = Event.Chance>0;
        bool bRandom = Event.IsRandom() || Event.Chance<100 || !Event.Plan.Thread.IsNone();
        if (!Event.RequireClue.IsNone())
        {
            const FEntry* Entry = Entries.Find(Event.RequireClue);
            if (bPossible && (!Entry || Entry->First>Hour))
            {
                if (Hour<Event.LastHour()) continue;
                if (D.Clue(Event.RequireClue))
                    Graph.Errors.Add(FString::Printf(TEXT("%s  %02d:00 抽取前没有可提供前置线索 %s 的入口。"),
                        *Id.ToString(),Hour,*Event.RequireClue.ToString()));
                bPossible = false;
            }
            if (D.Clue(Event.RequireClue))
                Graph.Edges.Add({EKind::Require,Event.RequireClue,{},Id,{},DisplayHour});
            if (Entry && Entry->FirstWithoutRandomEvent>Hour) bRandom = true;
        }
        Projected.Add(Id);
        const int32 Next = bPossible ? Hour+1 : MAX_int32;
        Source({EKind::Grant,Event.GrantClue,{},Id,{},DisplayHour},Next,bRandom);
        for (FName Option : Event.Choices)
        {
            const auto* Choice = D.Choice(Option);
            if (!Choice) continue;
            const auto* Action = D.Action(Choice->Action);
            const bool bValid = Action && Action->Verb==EDeskVerb::Option && Action->HasValidDuration() && Hour<24;
            const int32 Due = bValid ? Hour+Action->Hours : -1;
            Source({EKind::Choice,Choice->GrantClue,{},Id,Option,Event.IsRandom() ? INDEX_NONE : Due},bValid ? Next : MAX_int32,bRandom);
            const auto* Later = D.Event(Choice->FollowUp);
            if (!Later || !Later->IsCallback()) continue;
            // One shared option owns one appointment. Keep all parent routes
            // for diagnostics even when the line is shown only once.
            bool bAlreadyShown = false;
            Appointments.Add(Option,&bAlreadyShown);
            const int32 At = Choice->FollowHour;
            const int32 First = bValid && At>=Due && At<=24 ? FMath::Max(Next,At) : MAX_int32;
            Source({EKind::Callback,Later->GrantClue,{},Choice->FollowUp,Option,At},First,bRandom,!bAlreadyShown);
        }
    }

    for (FName Clue : D.Clues->GetRowNames())
    {
        const auto* Row = D.Clue(Clue);
        if (!Row) continue;
        if (!Row->SourceId.IsNone()) Graph.SourceGroups.FindOrAdd(Row->SourceId).Add(Clue);
        const auto* Entry = Entries.Find(Clue);
        if (!Entry) Graph.Warnings.Add(Clue.ToString()+TEXT("  未找到启用的获取入口，请检查材料发放配置。"));
        else if (Entry->FirstWithoutRandomEvent==MAX_int32)
            Graph.Warnings.Add(Clue.ToString()+TEXT("  仅见随机事件路线，请试跑验证。"));

        auto People = [&](EKind Kind, const TArray<FName>& List)
        {
            TSet<FName> Seen;
            for (FName Person : List)
            {
                if (!D.Person(Person)) continue;
                const FString Pair = Clue.ToString()+TEXT(" → ")+Person.ToString();
                if (Seen.Contains(Person))
                {
                    Graph.Errors.AddUnique(Pair+(Kind==EKind::Match ? TEXT("  归属重复。") : TEXT("  印证重复。")));
                    continue;
                }
                Seen.Add(Person);
                Graph.Edges.Add({Kind,Clue,Person});
                if (Kind==EKind::Support && (!Row->bCanPin || !Row->MatchPersonIds.Contains(Person)))
                    Graph.Warnings.Add(Pair+TEXT("  当前无法挂到该人物，印证不会计入假设。"));
            }
        };
        People(EKind::Match,Row->MatchPersonIds);
        People(EKind::Support,Row->Supports);
    }
    for (const auto& Pair : Graph.SourceGroups)
        if (Pair.Value.Num()>1)
            Graph.Warnings.Add(Pair.Key.ToString()+TEXT("  同源材料对同一人最多计一份。  ")+
                FString::JoinBy(Pair.Value,TEXT("、"),[](FName Id){ return Id.ToString(); }));
    return Graph;
}
}
