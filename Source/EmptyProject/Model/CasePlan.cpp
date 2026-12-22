#include "Model/CasePlan.h"
#include "Misc/Crc.h"

namespace
{
using FCaseTraitIndex = TMap<FName,const FCaseTrait*>;

void CheckActivities(const FCaseSceneRule& Scene,TArray<FString>& Errors)
{
    const FString Prefix=Scene.Id.ToString()+TEXT("  ");
    if (!FMath::IsWithinInclusive(Scene.LeadCount,1,24) ||
        Scene.LeadCount<int64(Scene.Fixed.Num())+Scene.RandomCount)
        Errors.Add(Prefix+TEXT("线索数须为 1–24，且不少于固定与随机间谍特征总数"));
    if (!FMath::IsWithinInclusive(Scene.SuspectPercent,0,100) || !FMath::IsWithinInclusive(Scene.FalsePercent,0,100))
        Errors.Add(Prefix+TEXT("疑似概率和疑似误报概率须为 0–100"));
    TSet<FName> Ids,Traits;
    for (const auto& A:Scene.Activities)
    {
        const FString Context=Prefix+A.Id.ToString()+TEXT("  ");
        const FString Key=A.Id.ToString();
        if (A.Id.IsNone() || Key.Len()>64 || Key.TrimStartAndEnd()!=Key || Ids.Contains(A.Id))
            Errors.Add(Context+TEXT("行为 ID 须在场景内唯一，限 1–64 个字符，无首尾空格"));
        Ids.Add(A.Id);
        if (A.Place.TrimStartAndEnd().IsEmpty() || A.Keyword.TrimStartAndEnd().IsEmpty() || A.Action.TrimStartAndEnd().IsEmpty())
            Errors.Add(Context+TEXT("请填写内部地点、地点关键词与行为描述"));
        if (!Scene.Allowed.Contains(A.Trait))
            Errors.Add(Context+TEXT("行为要求的要素未列入场景可用池  ")+A.Trait.ToString());
        Traits.Add(A.Trait);
    }
    // Every possible signature must have a way to surface each of its traits.
    auto CheckCoverage=[&](const TArray<FName>& Pool)
    {
        for (FName Id:Pool)
            if (!Traits.Contains(Id)) Errors.Add(Prefix+TEXT("间谍特征缺少对应的地点行为  ")+Id.ToString());
    };
    CheckCoverage(Scene.Fixed);
    if (Scene.RandomCount>0) CheckCoverage(Scene.Pool);
}

// A draft can be previewed mid-edit. Validate every reference before indexing any pool.
void CheckCaseRules(const FCaseRules& Rules,FCaseTraitIndex& Index,TArray<FString>& Errors)
{
    TSet<FString> Names,Labels,SceneLabels;
    TSet<FName> Scenes;
    auto Unique=[](TSet<FString>& Set,const FString& Label)
    {
        const auto Key=Label.TrimStartAndEnd().ToLower();
        if (Key.IsEmpty() || Set.Contains(Key)) return false;
        Set.Add(Key);
        return true;
    };
    for (const FString& Name:Rules.Names)
        if (!Unique(Names,Name)) Errors.Add(TEXT("姓名池有空白或重名  ")+Name);
    for (const auto& T:Rules.Traits)
    {
        if (T.Id.IsNone() || Index.Contains(T.Id) || T.Group.IsNone() || !Unique(Labels,T.Label))
            Errors.Add(T.Id.ToString()+TEXT("  要素 ID、显示名需唯一，类别和名称不能为空"));
        if (T.Limit<0) Errors.Add(T.Id.ToString()+TEXT("  人数上限不能为负，0 表示不限"));
        Index.Add(T.Id,&T);
    }
    auto CheckList=[&](FName Owner,const TCHAR* Field,const TArray<FName>& Ids)
    {
        TSet<FName> Seen;
        for (FName Id:Ids)
        {
            if (!Index.Contains(Id) || Seen.Contains(Id))
                Errors.Add(Owner.ToString()+TEXT("  ")+Field+TEXT(" 的要素不存在或重复  ")+Id.ToString());
            Seen.Add(Id);
        }
    };
    for (const auto& T:Rules.Traits)
    {
        CheckList(T.Id,TEXT("依赖"),T.Requires);
        CheckList(T.Id,TEXT("排斥"),T.Excludes);
        if (T.Excludes.Contains(T.Id)) Errors.Add(T.Id.ToString()+TEXT("  要素不能排斥自身"));
        for (FName Id:T.Requires)
            if (const auto* Other=Index.FindRef(Id); Other && (T.Group==Other->Group ||
                T.Excludes.Contains(Id) || Other->Excludes.Contains(T.Id)))
                Errors.Add(T.Id.ToString()+TEXT("  依赖的要素与其同组或互斥  ")+Id.ToString());
    }
    if (Rules.Scenes.IsEmpty()) Errors.Add(TEXT("至少需要一处案件地点"));
    int64 Total=0;
    for (const auto& S:Rules.Scenes)
    {
        const FString Prefix=S.Id.ToString()+TEXT("  ");
        if (FCasePlan::PersonId(S.Id,1).IsNone())
            Errors.Add(Prefix+TEXT("场景 ID 须为 1–64 个字符，不含英文句点或首尾空格"));
        if (Scenes.Contains(S.Id) || !Unique(SceneLabels,S.Label))
            Errors.Add(Prefix+TEXT("场景 ID 和名称均需唯一，名称不能为空"));
        Scenes.Add(S.Id);
        Total+=S.People;
        if (!FMath::IsWithinInclusive(S.People,1,12) || S.Spies<1 || S.Spies>S.People)
            Errors.Add(Prefix+TEXT("人数须为 1–12，间谍数须为 1 至场景人数"));
        if (!FMath::IsWithinInclusive(S.TraitCount,1,12) || S.Allowed.Num()<S.TraitCount || S.Allowed.Num()>64)
            Errors.Add(Prefix+TEXT("每人需 1–12 个要素，可用要素须足量且最多 64 个"));
        if (S.RandomCount<0 || S.RandomCount>S.Pool.Num() ||
            int64(S.Fixed.Num())+S.RandomCount<1 || int64(S.Fixed.Num())+S.RandomCount>S.TraitCount)
            Errors.Add(Prefix+TEXT("检查抽取数量，固定与随机特征之和须为 1 至每人要素数"));
        if (!FMath::IsWithinInclusive(S.LeadInterval,0,23))
            Errors.Add(Prefix+TEXT("线索投放间隔须为 0–23 小时，0 表示同时发放"));
        CheckActivities(S,Errors);
        CheckList(S.Id,TEXT("可用池"),S.Allowed);
        CheckList(S.Id,TEXT("固定特征"),S.Fixed);
        CheckList(S.Id,TEXT("随机池"),S.Pool);
        for (FName Id:S.Fixed)
            if (!S.Allowed.Contains(Id) || S.Pool.Contains(Id))
                Errors.Add(Prefix+TEXT("固定特征须在可用池且不能与随机池重叠  ")+Id.ToString());
        for (FName Id:S.Pool)
            if (!S.Allowed.Contains(Id)) Errors.Add(Prefix+TEXT("随机特征未列入场景可用池  ")+Id.ToString());
        TSet<FName> Groups;
        for (FName Id:S.Allowed)
            if (const auto* Trait=Index.FindRef(Id))
            {
                Groups.Add(Trait->Group);
                for (FName Other:Trait->Requires)
                    if (!S.Allowed.Contains(Other)) Errors.Add(Prefix+Id.ToString()+TEXT(" 的依赖未列入场景  ")+Other.ToString());
            }
        if (Groups.Num()<S.TraitCount) Errors.Add(Prefix+TEXT("可用要素的类别数少于每人要素数"));
        TSet<int32> Slots;
        for (const auto& A:S.Appearances)
        {
            if (A.Slot<1 || A.Slot>S.People || Slots.Contains(A.Slot))
                Errors.Add(Prefix+FString::Printf(TEXT("公开条件的人物序号越界或重复  %d"),A.Slot));
            Slots.Add(A.Slot);
        }
    }
    if (Total>64) Errors.Add(TEXT("本轮案件的人物总数不能超过 64 人"));
    if (Total>Names.Num()) Errors.Add(TEXT("姓名池数量不足，所有场景共用且不重名"));
}

template<typename T>
void ShuffleCaseList(TArray<T>& List,FRandomStream& Random)
{
    for (int32 I=List.Num()-1; I>0; --I) List.Swap(I,Random.RandRange(0,I));
}

void GenerateLeads(const FCaseSceneRule& Rule,FCaseScene& Scene,int32 Seed)
{
    // The case cast, other scenes and schedule must not change when a writer adds a behavior.
    FRandomStream Random(int32(HashCombine(uint32(Seed)^0x4C454144u,FCrc::StrCrc32(*Scene.Id.ToString().ToLower()))));
    struct FCandidate
    {
        const FCaseActivity* Action;
        FName Actor;
    };
    TArray<FCandidate> Spies,Civilians;
    TArray<const FCaseActivity*> Actions;
    for (const auto& A:Rule.Activities) Actions.Add(&A);
    Actions.Sort([](const FCaseActivity& A,const FCaseActivity& B){return A.Id.LexicalLess(B.Id);});
    for (const auto* Action:Actions)
        for (const auto& P:Scene.People)
        {
            if (!P.Traits.Contains(Action->Trait)) continue;
            // Only shared spy traits can establish a deduction about every spy in this scene.
            if (P.bSpy && !Scene.Signature.Contains(Action->Trait)) continue;
            (P.bSpy ? Spies : Civilians).Add({Action,P.Id});
        }

    const int32 Required=Scene.Signature.Num();
    const int32 CivilianSlot=!Civilians.IsEmpty() && Rule.LeadCount>Required ?
        Random.RandRange(Required,Rule.LeadCount-1) : INDEX_NONE;
    TSet<int32> Minutes;
    TMap<FName,int32> Uses;
    for (int32 I=0; I<Rule.LeadCount; ++I)
    {
        // Guarantee coverage after verification. The reported role can still be wrong.
        const bool bCore=I<Required;
        const bool bSpy=bCore || Civilians.IsEmpty() || (I!=CivilianSlot && Random.RandRange(0,1)==1);
        const auto& Candidates=bSpy ? Spies : Civilians;
        // Favor varied actions. Select among all equally fresh, eligible actor/action pairs.
        const FCandidate* Pick=nullptr;
        int32 Fewest=MAX_int32, Choices=0;
        for (const auto& Candidate:Candidates)
        {
            if (bCore && Candidate.Action->Trait!=Scene.Signature[I]) continue;
            const int32 Count=Uses.FindRef(Candidate.Action->Id);
            if (Count>Fewest) continue;
            if (Count<Fewest) {Fewest=Count; Choices=0;}
            if (Random.RandRange(1,++Choices)==1) Pick=&Candidate;
        }
        // The scene validator requires coverage for the whole signature pool and at least one spy.
        check(Pick);
        ++Uses.FindOrAdd(Pick->Action->Id);
        auto& Lead=Scene.Leads.AddDefaulted_GetRef();
        Lead.Activity=Pick->Action->Id;
        Lead.Trait=Pick->Action->Trait;
        Lead.Person=Pick->Actor;
        Lead.Minute=Random.RandRange(0,1439);
        while (Minutes.Contains(Lead.Minute)) Lead.Minute=(Lead.Minute+1)%1440;
        Minutes.Add(Lead.Minute);
        Lead.bSuspected=Random.RandRange(1,100)<=Rule.SuspectPercent;
        const bool bFalseRoll=Random.RandRange(1,100)<=Rule.FalsePercent;
        Lead.bTrue=!Lead.bSuspected || !bFalseRoll;
        Lead.bReportedSpy=Lead.bTrue ? bSpy : !bSpy;
    }
}

// Bits are local to a scene's Allowed list. The saved plan only stores stable IDs.
struct FCaseSceneSolver
{
    const FCaseSceneRule& Rule;
    FRandomStream Random;
    int32 Budget=250000;
    TArray<TArray<int32>> Groups;
    uint64 Needs[64]={}, Conflicts[64]={};
    int32 Limits[64]={}, Used[64]={};
    uint64 Limited=0, Full=0;
    TArray<uint64> Profiles,Assignment,Selected;
    uint64 Signature=0;
    int32 Feasible=0;

    static uint64 Bit(int32 Index) { return uint64(1)<<Index; }

    FCaseSceneSolver(const FCaseSceneRule& Scene,const FCaseTraitIndex& Traits,int32 Seed)
        : Rule(Scene), Random(int32(HashCombine(uint32(Seed)^0x43415345u,FCrc::StrCrc32(*Scene.Id.ToString().ToLower()))))
    {
        TArray<FName> Categories;
        for (int32 I=0; I<Rule.Allowed.Num(); ++I)
        {
            const auto& T=*Traits.FindChecked(Rule.Allowed[I]);
            const int32 Group=Categories.AddUnique(T.Group);
            if (Group==Groups.Num()) Groups.AddDefaulted();
            Groups[Group].Add(I);
            Limits[I]=T.Limit;
            if (T.Limit>0 && T.Limit<Rule.People) Limited|=Bit(I);
            for (FName Id:T.Requires) Needs[I]|=Bit(Rule.Allowed.IndexOfByKey(Id));
            for (FName Id:T.Excludes)
            {
                const int32 J=Rule.Allowed.IndexOfByKey(Id);
                if (J==INDEX_NONE) continue;
                Conflicts[I]|=Bit(J);
                Conflicts[J]|=Bit(I);
            }
        }
    }

    // Select at most one entry per category. Dependencies may point to later groups.
    void EnumerateProfiles(int32 Start,int32 Remaining,uint64 Mask,uint64 Blocked,uint64 Required)
    {
        if (!Remaining)
        {
            if ((Required&Mask)==Required) Profiles.Add(Mask);
            return;
        }
        for (int32 G=Start; G<=Groups.Num()-Remaining; ++G)
            for (int32 I:Groups[G])
            {
                if (--Budget<0) return;
                if (!(Bit(I)&Blocked))
                    EnumerateProfiles(G+1,Remaining-1,Mask|Bit(I),Blocked|Conflicts[I],Required|Needs[I]);
            }
    }

    void Count(uint64 Mask,int32 Delta)
    {
        for (uint64 Caps=Mask&Limited; Caps; Caps&=Caps-1)
        {
            const int32 I=int32(FMath::CountTrailingZeros64(Caps));
            Used[I]+=Delta;
            if (Used[I]==Limits[I]) Full|=Bit(I);
            else Full&=~Bit(I);
        }
    }

    // The order of people within a role is irrelevant here. Repeated profiles are legal.
    bool Assign(const TArray<uint64>* Options,int32 Start)
    {
        if (Assignment.Num()==Rule.People) return true;
        const auto& List=Options[Assignment.Num()<Rule.Spies];
        for (int32 I=Start; I<List.Num(); ++I)
        {
            if (--Budget<0) return false;
            const uint64 Mask=List[I];
            if (Mask&Full) continue;
            Count(Mask,1);
            Assignment.Add(Mask);
            const bool bSuccess=Assign(Options,Assignment.Num()==Rule.Spies ? 0 : I);
            Count(Mask,-1);
            if (bSuccess) return true;
            Assignment.Pop();
        }
        return false;
    }

    void EnumerateSignatures(int32 Start,int32 Remaining,uint64 Mask)
    {
        if (Remaining)
        {
            for (int32 I=Start; I<=Rule.Pool.Num()-Remaining; ++I)
            {
                if (--Budget<0) return;
                const int32 J=Rule.Allowed.IndexOfByKey(Rule.Pool[I]);
                EnumerateSignatures(I+1,Remaining-1,Mask|Bit(J));
            }
            return;
        }
        TArray<uint64> Options[2];
        TSet<uint64> Costs[2];
        for (uint64 Profile:Profiles)
        {
            if (--Budget<0) return;
            const bool bSpy=(Profile&Mask)==Mask;
            // Equal usage of limited traits is interchangeable during feasibility search.
            if (Costs[bSpy].Contains(Profile&Limited)) continue;
            Costs[bSpy].Add(Profile&Limited);
            Options[bSpy].Add(Profile);
        }
        Assignment.Reset();
        if (Options[1].IsEmpty() || (Rule.Spies<Rule.People && Options[0].IsEmpty()) || !Assign(Options,0)) return;
        // Reservoir sampling never changes the deterministic search path or its budget.
        if (Random.RandRange(1,++Feasible)==1)
        {
            Signature=Mask;
            Selected=Assignment;
        }
    }

    bool Generate(FCaseScene& Out,TArray<FString>& Errors)
    {
        EnumerateProfiles(0,Rule.TraitCount,0,0,0);
        uint64 Fixed=0;
        for (FName Id:Rule.Fixed) Fixed|=Bit(Rule.Allowed.IndexOfByKey(Id));
        if (!Profiles.IsEmpty()) EnumerateSignatures(0,Rule.RandomCount,Fixed);
        if (Budget<0 || !Feasible)
        {
            Errors.Add(Rule.Id.ToString()+(Budget<0 ?
                TEXT("  要素组合过多，请缩小场景可用池或随机池") :
                TEXT("  无法按间谍数量生成可区分的人物，请检查特征、要素依赖、互斥和人数上限")));
            return false;
        }
        // Vary each slot without invalidating the solution for the other slots.
        ShuffleCaseList(Selected,Random);
        for (uint64 Mask:Selected) Count(Mask,1);
        Out.Id=Rule.Id;
        Out.Label=Rule.Label;
        Out.Signature=Rule.Fixed;
        for (FName Id:Rule.Pool)
            if (Signature&Bit(Rule.Allowed.IndexOfByKey(Id))) Out.Signature.Add(Id);
        for (uint64 Mask:Selected)
        {
            Count(Mask,-1);
            const bool bSpy=(Mask&Signature)==Signature;
            int32 Choices=0;
            for (uint64 Profile:Profiles)
                if (!(Profile&Full) && ((Profile&Signature)==Signature)==bSpy && Random.RandRange(1,++Choices)==1)
                    Mask=Profile;
            Count(Mask,1);
            auto& P=Out.People.AddDefaulted_GetRef();
            P.Id=FCasePlan::PersonId(Rule.Id,Out.People.Num());
            P.bSpy=bSpy;
            for (int32 I=0; I<Rule.Allowed.Num(); ++I)
                if (Mask&Bit(I)) P.Traits.Add(Rule.Allowed[I]);
        }
        return true;
    }
};
}

FName FCasePlan::PersonId(FName Scene,int32 Slot)
{
    if (Scene.IsNone() || Slot<1 || Slot>12) return NAME_None;
    const FString Id=Scene.ToString();
    // Keep Case.<scene>.<slot> disjoint from Case.<scene>.Trace.<index>.
    if (Id.IsEmpty() || Id.Len()>64 || Id.Contains(TEXT(".")) || Id.TrimStartAndEnd()!=Id) return NAME_None;
    return FName(*FString::Printf(TEXT("Case.%s.%d"),*Id,Slot));
}

bool FCasePlan::Build(const FCaseRules& Rules,int32 Seed,FCasePlan& Out,TArray<FString>& Errors)
{
    Out.Scenes.Reset();
    FCaseTraitIndex Index;
    const int32 Before=Errors.Num();
    CheckCaseRules(Rules,Index,Errors);
    if (Errors.Num()!=Before) return false;

    FRandomStream NameStream(int32(uint32(Seed)^0x4E414D45u));
    auto Names=Rules.Names;
    Names.Sort();
    ShuffleCaseList(Names,NameStream);
    TArray<int32> Order;
    for (int32 I=0; I<Rules.Scenes.Num(); ++I) Order.Add(I);
    Order.Sort([&](int32 A,int32 B){return Rules.Scenes[A].Id.LexicalLess(Rules.Scenes[B].Id);});
    Out.Scenes.SetNum(Order.Num());
    for (int32 I:Order)
    {
        FCaseSceneSolver Solver(Rules.Scenes[I],Index,Seed);
        if (!Solver.Generate(Out.Scenes[I],Errors))
        {
            Out.Scenes.Reset();
            return false;
        }
        for (auto& P:Out.Scenes[I].People) P.Label=Names.Pop().TrimStartAndEnd();
        GenerateLeads(Rules.Scenes[I],Out.Scenes[I],Seed);
    }
    return true;
}

bool FCasePlan::Compatible(const FCaseRules& Rules,int32 Seed) const
{
    FCasePlan Expected;
    TArray<FString> Errors;
    return Build(Rules,Seed,Expected,Errors) && StaticStruct()->CompareScriptStruct(this,&Expected,0);
}
