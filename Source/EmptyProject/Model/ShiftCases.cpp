#include "Model/ShiftModel.h"

namespace
{
bool Solved(const FShiftRun& Run,FName SceneId)
{
    if (SceneId.IsNone()) return true;
    const auto* Scene=Run.CasePlan.Scenes.FindByPredicate([SceneId](const auto& C){return C.Id==SceneId;});
    if (!Scene || !Run.State.CaseScenes.Contains(SceneId)) return false;
    for (const auto& P:Scene->People) if (P.bSpy && !Run.State.Reports.FindRef(P.Id)) return false;
    return true;
}

// Time, materials, past occurrences and solved scenes remain true after disclosure.
// A resource or story condition can change after it has opened a gate.
bool Reached(const FShiftRun& Run,const FCaseGate& Gate,int32 Hour)
{
    return Hour>=Gate.Hour && (Gate.RequireClue.IsNone() || Run.State.Evidence.Contains(Gate.RequireClue)) &&
        (Gate.RequireEvent.IsNone() || Run.Seen.Contains(Gate.RequireEvent)) && Solved(Run,Gate.RequireSolved);
}

const FCaseGate* Appearance(const FCaseSceneRule& Scene,int32 Index)
{
    const auto* Rule=Scene.Appearances.FindByPredicate([Index](const auto& A){return A.Slot==Index+1;});
    return Rule ? &Rule->Gate : nullptr;
}

bool LeadDue(const FOfficeSnapshot& S,const FCaseSceneRule& Scene,int32 Opened,int32 Index)
{
    return S.bBagOpen && S.Hour>=Opened+Scene.LeadInterval*Index;
}
}

void UShiftSettings::CheckCaseRules(TArray<FString>& Errors) const
{
    FCasePlan Trial;
    if (!FCasePlan::Build(CaseRules,EventRules.FixedSeed,Trial,Errors)) return;
    const auto ValidIds=CaseClueIds();
    TMap<FName,TArray<FName>> Depends;
    for (const auto& Scene:CaseRules.Scenes)
    {
        auto& Deps=Depends.Add(Scene.Id);
        const FString Context=Scene.Id.ToString()+TEXT("  ");
        auto CheckGate=[&](const FCaseGate& G,const FString& Where){
            if (G.Hour<0 || G.Hour>23) Errors.Add(Where+TEXT("公开时刻应为 0–23"));
            if (!G.RequireClue.IsNone() && !ValidIds.Contains(G.RequireClue)) Errors.Add(Where+TEXT("前置材料不存在  ")+G.RequireClue.ToString());
            if (&G==&Scene.Gate && G.RequireClue.ToString().StartsWith(TEXT("Case.")+Scene.Id.ToString()+TEXT(".")))
                Errors.Add(Where+TEXT("场景不能依赖本场景尚未公开的线索"));
            if (!G.RequireEvent.IsNone() && !Event(G.RequireEvent)) Errors.Add(Where+TEXT("前置事件不存在  ")+G.RequireEvent.ToString());
            if (!G.RequireSolved.IsNone()) Deps.AddUnique(G.RequireSolved);
            for (const auto& C:G.Conditions)
                if (!FStoryVariables::ValidConditionFor(*this,C)) Errors.Add(Where+TEXT("公开条件无效  ")+C.Key.ToString());
        };
        CheckGate(Scene.Gate,Context);
        if (int64(Scene.Gate.Hour)+Scene.LeadInterval*(Scene.Fixed.Num()+Scene.RandomCount-1)>23)
            Errors.Add(Context+TEXT("即使按最早公开时刻计算，也无法在交班前发完特征"));
        for (const auto& A:Scene.Appearances)
            CheckGate(A.Gate,Context+FString::Printf(TEXT("人物 %d  "),A.Slot));
    }
    // A scene cannot require its own conclusion, even indirectly via an unrevealed slot.
    TSet<FName> Done,Path;
    auto Visit=[&](auto&& Self,FName Id)->void {
        if (Done.Contains(Id)) return;
        if (Path.Contains(Id)) {Errors.Add(TEXT("案件公开条件循环依赖  ")+Id.ToString()); return;}
        Path.Add(Id);
        if (const auto* Edges=Depends.Find(Id))
        {
            for (FName Other:*Edges) Self(Self,Other);
        }
        else Errors.Add(TEXT("要求先结案的场景不存在  ")+Id.ToString());
        Path.Remove(Id);
        Done.Add(Id);
    };
    for (const auto& Pair:Depends) Visit(Visit,Pair.Key);
}

FName FCaseFiles::LeadId(FName Scene,int32 Index)
{
    return FName(*FString::Printf(TEXT("Case.%s.Trace.%d"),*Scene.ToString(),Index+1));
}

TArray<FName> UShiftSettings::CaseClueIds() const
{
    TArray<FName> Ids;
    for (const auto& Scene:CaseRules.Scenes)
    {
        for (int32 I=0;I<FMath::Min(24,Scene.LeadCount);++I) Ids.Add(FCaseFiles::LeadId(Scene.Id,I));
        for (int32 Slot=1;Slot<=FMath::Min(12,Scene.People);++Slot)
        {
            const auto Prefix=FCasePlan::PersonId(Scene.Id,Slot).ToString();
            for (auto Suffix:{TEXT(".Verify"),TEXT(".Search"),TEXT(".Locker")}) Ids.Add(FName(*(Prefix+Suffix)));
        }
    }
    return Ids;
}

void FCaseFiles::Build(const FCasePlan& Plan,const FCaseRules& Rules)
{
    *this=FCaseFiles();
    for (const auto& T:Rules.Traits) Traits.Add(T.Id,T.Label);
    for (const auto& Scene:Plan.Scenes)
    {
        auto Paper=[&](FName Key,const FString& Label,const FString& Body)->FCaseClueRow&{
            Locations.Add(Key,Scene.Id);
            auto& C=Clues.Add(Key);
            C.SourceId=Key;
            C.Label=Label;
            C.Body=Body;
            return C;
        };
        auto& List=Leads.Add(Scene.Id);
        const auto* Rule=Rules.Scenes.FindByPredicate([&](const auto& R){return R.Id==Scene.Id;});
        if (!Rule) continue;
        for (const auto& Lead:Scene.Leads)
        {
            const auto* Activity=Rule->Activities.FindByPredicate([&](const auto& A){return A.Id==Lead.Activity;});
            if (!Activity) continue;
            const auto Id=LeadId(Scene.Id,List.Num());
            List.Add(Id);
            auto Describe=[&](bool Suspected,bool Spy){
                return FString::Printf(TEXT("%02d:%02d  /  %s · %s  /  %s%s  /  %s"),
                    Lead.Minute/60,Lead.Minute%60,*Scene.Label,*Activity->Place,
                    Suspected ? TEXT("疑似") : TEXT("确定"),Spy ? TEXT("间谍") : TEXT("非间谍"),*Activity->Action);
            };
            auto& C=Paper(Id,FString::Printf(TEXT("%s · %02d  %s"),*Scene.Label,List.Num(),*Activity->Keyword),
                Describe(Lead.bSuspected,Lead.bReportedSpy));
            C.bNeedsVerification=Lead.bSuspected;
            const bool ActualSpy=Lead.bTrue==Lead.bReportedSpy;
            if (Lead.bSuspected)
                Corrections.Add(Id,FString(Lead.bTrue ? TEXT("核验属实  /  ") : TEXT("核验更正  /  "))+Describe(false,ActualSpy));
            for (const auto& P:Scene.People)
                if (P.Traits.Contains(Lead.Trait)) C.MatchPersonIds.Add(P.Id);
            if (ActualSpy) C.Supports=C.MatchPersonIds;
        }
        for (const auto& P:Scene.People)
        {
            Locations.Add(P.Id,Scene.Id);
            auto& Card=People.Add(P.Id);
            Card.Label=P.Label;
            Card.Profile=Scene.Label+TEXT("  /  当日登记");
            Card.bTarget=P.bSpy;
            for (FName Id:P.Traits) Card.Tags.Add(Traits.FindRef(Id));
            const FString Tags=FString::Join(Card.Tags,TEXT("、"));
            Card.Voice=TEXT("值班记录里有一处批注……")+Card.Tags[0];
            Card.Memory=TEXT("门后的柜子里压着我的副本。上面写着……")+Card.Tags.Last();
            auto Personal=[&](const TCHAR* Suffix,const TCHAR* Label,const TCHAR* Intro){
                const FName Id(*(P.Id.ToString()+Suffix));
                auto& C=Paper(Id,P.Label+TEXT(" · ")+Label,Scene.Label+TEXT("，")+P.Label+Intro+Tags+TEXT("。"));
                C.MatchPersonIds.Add(P.Id);
                if (P.bSpy) C.Supports.Add(P.Id);
                return Id;
            };
            Card.VerifyClue=Personal(TEXT(".Verify"),TEXT("核验回函"),TEXT("的单位底册记录了"));
            Card.SearchClue=Personal(TEXT(".Search"),TEXT("搜查记录"),TEXT("的随身物品与这些登记相符，"));
            Card.LockerClue=Personal(TEXT(".Locker"),TEXT("储物柜副本"),TEXT("的工卡副本保留了"));
        }
    }
}

void FShiftModel::RestoreCases()
{
    Cases.Build(Run.CasePlan,Data->CaseRules);
    ProjectCases();
}

void FShiftModel::ProjectCases()
{
    auto& S=Run.State;
    S.CaseLabels.Reset();
    S.CaseBriefs.Reset();
    S.CaseById.Reset();
    S.CasePeople.Reset();
    S.CaseEvidence.Reset();
    for (const auto& Scene:Run.CasePlan.Scenes)
    {
        if (!S.CaseScenes.Contains(Scene.Id)) continue;
        S.CaseLabels.Add(Scene.Id,Scene.Label);
        TArray<FString> Known;
        const auto& Leads=Cases.Leads.FindChecked(Scene.Id);
        int32 Received=0,Pending=0;
        for (int32 I=0;I<Leads.Num();++I)
        {
            const auto Id=Leads[I];
            if (!S.Evidence.Contains(Id)) continue;
            ++Received;
            const auto& Row=Cases.Clues.FindChecked(Id);
            if (Row.bNeedsVerification && !Run.CheckedLeads.Contains(Id)) {++Pending; continue;}
            if (!Row.Supports.IsEmpty()) Known.AddUnique(Cases.Traits.FindRef(Scene.Leads[I].Trait));
        }
        int32 Spies=0,Caught=0,Count=0;
        for (const auto& P:Scene.People)
        {
            Spies+=P.bSpy;
            Caught+=S.Reports.FindRef(P.Id);
            if (!S.People.Contains(P.Id)) continue;
            ++Count;
            S.CaseById.Add(P.Id,Scene.Id);
            const auto& Row=Cases.People.FindChecked(P.Id);
            auto& Card=S.CasePeople.Add(P.Id);
            Card.Label=Row.Label;
            Card.Profile=Row.Profile;
            Card.Tags=Row.Tags;
            if (S.Depth.FindRef(P.Id)>0) Card.Voice=Row.Voice;
            if (S.Depth.FindRef(P.Id)>1) Card.Memory=Row.Memory;
        }
        const FString Details=!S.bBagOpen ? TEXT("请先拆袋") :
            FString::Printf(TEXT("待核验 %d"),Pending)+(Known.IsEmpty() ? FString() : TEXT(" · 已证实特征 ")+FString::Join(Known,TEXT("、")));
        S.CaseBriefs.Add(Scene.Id,FString::Printf(TEXT("已知 %d/%d 人 · 查获 %d/%d · 情报 %d/%d  %s"),
            Count,Scene.People.Num(),Caught,Spies,Received,Leads.Num(),*Details));
    }
    for (FName Id:S.Evidence)
        if (const auto* Row=Cases.Clues.Find(Id))
        {
            S.CaseById.Add(Id,Cases.Locations.FindChecked(Id));
            auto& Card=S.CaseEvidence.Add(Id);
            Card.Label=Row->Label;
            const bool Checked=Run.CheckedLeads.Contains(Id);
            Card.bNeedsVerification=Row->bNeedsVerification && !Checked;
            Card.bCanPin=Row->bCanPin && !Card.bNeedsVerification;
            Card.Body=Checked ? Cases.Corrections.FindChecked(Id) : Row->Body;
            Card.SourceId=Row->SourceId;
        }
}

// Events advance one undisclosed record, without changing the ordinary clock or the disclosure gate.
void FShiftModel::GrantLead(FName Scene,FName Source,FString& Receipt,FShiftResult& Out)
{
    if (Scene.IsNone()) return;
    const auto* List=Cases.Leads.Find(Scene);
    const auto* Rule=Data->CaseRules.Scenes.FindByPredicate([Scene](const auto& R){return R.Id==Scene;});
    const auto* Opened=Run.CaseHours.Find(Scene);
    if (!List || !Rule || !Opened || !View().bBagOpen)
    {
        Receipt+=TEXT("  案件尚未公开或纸袋未拆，情报未接收。");
        return;
    }
    for (int32 I=0;I<List->Num();++I)
    {
        const auto Id=(*List)[I];
        if (LeadDue(View(),*Rule,*Opened,I) || View().Evidence.Contains(Id)) continue;
        Run.EarlyLeads.Add(Id,Source);
        Give(Id,Out);
        Receipt+=TEXT("  提前收到 ")+Cases.Clues.FindChecked(Id).Label;
        return;
    }
    Receipt+=TEXT("  该地点没有待发情报。");
}

void FShiftModel::RevealCases(FShiftResult& Out)
{
    auto& S=Run.State;
    auto Open=[&](const FCaseGate& G){
        return Reached(Run,G,S.Hour) && FStoryVariables::Matches(*Data,Run,G.Conditions,G.bAnyCondition);
    };
    const FString Previous=Out.Feedback;
    for (int32 I=0;!S.bEnded && I<Run.CasePlan.Scenes.Num();++I)
    {
        const auto& Scene=Run.CasePlan.Scenes[I];
        const auto& Rule=Data->CaseRules.Scenes[I];
        if (!S.CaseScenes.Contains(Scene.Id))
        {
            if (!Open(Rule.Gate)) continue;
            S.CaseScenes.Add(Scene.Id);
            Run.CaseHours.Add(Scene.Id,S.Hour);
            Out.Add(EShiftFact::CaseRevealed,S.Hour,Scene.Id);
            Note(TEXT("新案  /  ")+Scene.Label+TEXT("。去线索板查看档案。"),Out);
        }
        for (int32 J=0;J<Scene.People.Num();++J)
        {
            const auto& P=Scene.People[J];
            if (S.People.Contains(P.Id)) continue;
            if (const auto* Gate=Appearance(Rule,J); Gate && !Open(*Gate)) continue;
            S.People.Add(P.Id);
            Out.Add(EShiftFact::PersonRevealed,S.Hour,P.Id,Scene.Id);
            Note(Scene.Label+TEXT("  /  新登记  ")+P.Label,Out);
        }
        const auto& Leads=Cases.Leads.FindChecked(Scene.Id);
        for (int32 J=0;J<Leads.Num();++J)
            if (LeadDue(S,Rule,Run.CaseHours.FindChecked(Scene.Id),J)) Give(Leads[J],Out);
    }
    if (!Previous.IsEmpty()) Out.Feedback=Previous;
    ProjectCases();
}

bool FCaseFiles::ValidDisclosure(const UShiftSettings& Data,const FShiftRun& R) const
{
    const auto& S=R.State;
    if (R.CaseHours.Num()!=S.CaseScenes.Num()) return false;
    TSet<FName> Disclosed,Listed,Received,AllowedPapers;
    for (FName Id:S.CaseScenes)
    {
        if (Disclosed.Contains(Id) || !R.CaseHours.Contains(Id) || !Leads.Contains(Id)) return false;
        Disclosed.Add(Id);
    }
    for (FName Id:S.People)
    {
        const auto* P=People.Find(Id);
        if (!P || Listed.Contains(Id)) return false;
        Listed.Add(Id);
        if (const bool* Report=S.Reports.Find(Id); Report && *Report!=P->bTarget) return false;
        if (People.Contains(Id))
        {
            if (!Disclosed.Contains(Locations.FindChecked(Id))) return false;
            if (!S.bBagOpen) continue;
            if (R.Verified.Contains(Id)) AllowedPapers.Add(P->VerifyClue);
            AllowedPapers.Add(P->SearchClue);
            AllowedPapers.Add(P->LockerClue);
        }
    }
    for (int32 I=0;I<R.CasePlan.Scenes.Num();++I)
    {
        const auto& Scene=R.CasePlan.Scenes[I];
        const auto& Rule=Data.CaseRules.Scenes[I];
        const auto* Hour=R.CaseHours.Find(Scene.Id);
        if (!Hour)
        {
            if (!S.bEnded && Reached(R,Rule.Gate,S.Hour) &&
                FStoryVariables::Matches(Data,R,Rule.Gate.Conditions,Rule.Gate.bAnyCondition)) return false;
            continue;
        }
        if (*Hour>S.Hour || !Reached(R,Rule.Gate,*Hour)) return false;
        for (int32 J=0;J<Scene.People.Num();++J)
        {
            const auto* G=Appearance(Rule,J);
            const bool bPublic=Listed.Contains(Scene.People[J].Id);
            if (!G ? !bPublic : bPublic && !Reached(R,*G,S.Hour)) return false;
            if (G && !bPublic && !S.bEnded && Reached(R,*G,S.Hour) &&
                FStoryVariables::Matches(Data,R,G->Conditions,G->bAnyCondition)) return false;
        }
        const auto& List=Leads.FindChecked(Scene.Id);
        for (int32 J=0;J<List.Num();++J)
            if (LeadDue(S,Rule,*Hour,J) || R.EarlyLeads.Contains(List[J]))
            {
                AllowedPapers.Add(List[J]);
                if (!S.bEnded && !S.Evidence.Contains(List[J])) return false;
            }
    }
    for (const auto& Pair:R.EarlyLeads)
    {
        if (!S.bBagOpen || !AllowedPapers.Contains(Pair.Key) || !S.Evidence.Contains(Pair.Key)) return false;
        const auto Scene=Locations.FindRef(Pair.Key);
        const auto* E=Data.Event(Pair.Value);
        const auto* O=Data.Choice(Pair.Value);
        bool Valid=E && E->LeadScene==Scene && R.Seen.Contains(Pair.Value);
        if (O && O->LeadScene==Scene)
            for (const auto& Choice:R.EventChoices)
                if (Choice.Value==Pair.Value && !R.FailedEvents.Contains(Choice.Key)) Valid=true;
        if (!Valid) return false;
    }
    TSet<FName> Checked;
    for (FName Id:R.CheckedLeads)
    {
        if (!Corrections.Contains(Id) || !S.Evidence.Contains(Id) || Checked.Contains(Id)) return false;
        Checked.Add(Id);
    }
    for (FName Id:S.Evidence)
    {
        if (Received.Contains(Id) || !AllowedPapers.Contains(Id)) return false;
        Received.Add(Id);
    }
    return true;
}
