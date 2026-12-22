#include "SAuthoringWorkbench.h"
#include "Model/CasePlan.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
    FString GateSummary(const FCaseGate& Gate,const TCHAR* Fallback)
    {
        TArray<FString> Parts;
        if (Gate.Hour) Parts.Add(FString::Printf(TEXT("%02d:00 起"),Gate.Hour));
        if (!Gate.RequireClue.IsNone()) Parts.Add(TEXT("持有 ")+Gate.RequireClue.ToString());
        if (!Gate.RequireEvent.IsNone()) Parts.Add(TEXT("经历 ")+Gate.RequireEvent.ToString());
        if (!Gate.RequireSolved.IsNone()) Parts.Add(TEXT("侦破 ")+Gate.RequireSolved.ToString());
        if (Gate.Conditions.Num()) Parts.Add(FString::Printf(TEXT("%d 项数据满足%s"),Gate.Conditions.Num(),
            Gate.bAnyCondition?TEXT("任一"):TEXT("全部")));
        return Parts.IsEmpty()?FString(Fallback):FString::Join(Parts,TEXT("  +  "));
    }

    // New rows get a temporary unique ID. The author can change it before linking other rules.
    template<class T>
    void AssignCaseId(T& Item,const TArray<T>& All,const TCHAR* Prefix,const TCHAR* Label)
    {
        int32 N=All.Num()+1;
        do
        {
            Item.Id=FName(*FString::Printf(TEXT("%s_%d"),Prefix,N));
            Item.Label=FString::Printf(TEXT("%s %d"),Label,N++);
        }
        while (All.ContainsByPredicate([&](const T& Other){return Item.Id==Other.Id || Item.Label==Other.Label;}));
    }
}

void SAuthoringWorkbench::RenderCaseSeeds()
{
    SeedControls();
    const auto& Rules=C.Data()->CaseRules;
    const auto& Scenes=Rules.Scenes;
    SceneIndex=FMath::Clamp(SceneIndex,0,FMath::Max(0,Scenes.Num()-1));
    Title(0,FString::Printf(TEXT("潜在案件    /    %d 个场景"),Scenes.Num()));
    int32 Total=0;
    for (int32 I=0;I<Scenes.Num();++I)
    {
        const auto& Row=Scenes[I];
        Total+=FMath::Clamp(Row.People,0,12);
        Add(0,Button(FString::Printf(TEXT("%s    /    %d 人   %d 间谍"),*Row.Label,Row.People,Row.Spies),[this,I]{
            SceneIndex=I;
            ActivityIndex=0;
            if (CaseTab==ECaseTab::Names || CaseTab==ECaseTab::Traits) CaseTab=ECaseTab::Matrix;
            Columns[1]->SetScrollOffset(0);
            Columns[2]->SetScrollOffset(0);
        },I==SceneIndex));
    }
    auto Create=[this](bool bCopy){
        C.Edit([&](UShiftSettings& Data){
            auto& Entries=Data.CaseRules.Scenes;
            FCaseSceneRule Entry=bCopy && Entries.IsValidIndex(SceneIndex)?Entries[SceneIndex]:FCaseSceneRule{};
            AssignCaseId(Entry,Entries,TEXT("Scene"),TEXT("新场景"));
            SceneIndex=Entries.Add(MoveTemp(Entry));
        });
        CaseTab=ECaseTab::Rules;
        ActivityIndex=0;
        bResetScroll=true;
    };
    Add(0,SNew(SHorizontalBox)
        +SHorizontalBox::Slot()[Button(TEXT("+ 新建场景"),[Create]{Create(false);})]
        +SHorizontalBox::Slot()[Button(TEXT("复制场景"),[Create]{Create(true);},false,!Scenes.IsEmpty())]);
    Title(0,TEXT("跨场景共用"));
    Add(0,Button(FString::Printf(TEXT("姓名池    /    %d 个名字，需 %d 个"),Rules.Names.Num(),Total),
        [this]{CaseTab=ECaseTab::Names; Columns[2]->SetScrollOffset(0);},CaseTab==ECaseTab::Names));
    Add(0,Button(FString::Printf(TEXT("要素库    /    %d 项"),Rules.Traits.Num()),
        [this]{CaseTab=ECaseTab::Traits; Columns[2]->SetScrollOffset(0);},CaseTab==ECaseTab::Traits));
    Add(0,Label(TEXT("开局一次生成所有场景。点「全天试跑」检查玩家实际获知的顺序。"),9));
    Add(0,Button(TEXT("预览案件关系  →"),[this]{OpenCase();},false,!Scenes.IsEmpty()));

    const auto* Rule=Scenes.IsValidIndex(SceneIndex)?&Scenes[SceneIndex]:nullptr;
    TArray<FString> Errors=C.Data()->CheckRules();
    const auto Graph=AuthoringCase::Build(*C.Data(),C.Seed);
    if (!Graph.Errors.IsEmpty()) Errors=Graph.Errors;
    if (!Errors.IsEmpty())
    {
        Title(1,TEXT("请先修复草稿"));
        for (const auto& Error:Errors) Add(1,Label(Error));
        Add(1,Button(TEXT("检查全部配置  →"),[this]{Show(EWorkbenchPage::Review);}));
    }
    else if (const auto* Scene=Rule && Graph.Plan.Scenes.IsValidIndex(SceneIndex) ? &Graph.Plan.Scenes[SceneIndex] : nullptr)
    {
        Title(1,FString::Printf(TEXT("%s    /    作者预览    %d"),*Scene->Label,C.Seed));
        Add(1,Label(TEXT("场景公开     ")+GateSummary(Rule->Gate,TEXT("开局公开"))));
        TMap<FName,FString> Labels;
        for (const auto& Trait:Rules.Traits) Labels.Add(Trait.Id,Trait.Label);
        auto List=[&](const TArray<FName>& Keys){
            TArray<FString> Names;
            for (FName Id:Keys) Names.Add(Labels.FindRef(Id));
            return Names.IsEmpty()?FString(TEXT("无")):FString::Join(Names,TEXT("  ·  "));
        };
        TArray<FName> Drawn=Scene->Signature;
        for (FName Key:Rule->Fixed) Drawn.Remove(Key);
        Add(1,SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
            .BorderBackgroundColor(FLinearColor(.014f,.095f,.085f)).Padding(FMargin(12,9))
            [Label(TEXT("固定特征     ")+List(Rule->Fixed)+TEXT("      /      本轮抽中     ")+List(Drawn),11,true)]);
        const auto& Check=Graph.Reviews[SceneIndex];
        Add(1,Label(FString::Printf(TEXT("本轮 %d 条线索    /    疑似 %d    /    其中误报 %d    /    特征覆盖 %d / %d"),
            Scene->Leads.Num(),Check.Pending,Check.Incorrect,Check.Covered.Num(),Scene->Signature.Num()),10,true));
        if (CaseTab==ECaseTab::Activities)
        {
            Add(1,Label(TEXT("按投放顺序预览。时间为案发时刻。下方核验结论仅供作者查看。点击记录可定位右侧的地点行为。"),9));
            const auto& Ids=Graph.Files.Leads.FindChecked(Scene->Id);
            for (int32 I=0;I<Scene->Leads.Num();++I)
            {
                const auto& Lead=Scene->Leads[I];
                const auto& Row=Graph.Files.Clues.FindChecked(Ids[I]);
                const int32 At=Rule->Activities.IndexOfByPredicate([&](const auto& A){return A.Id==Lead.Activity;});
                const auto& Actor=Graph.Files.People.FindChecked(Lead.Person);
                Add(1,Button(FString::Printf(TEXT("%02d    %s"),I+1,*Row.Body),[this,At]{
                    ActivityIndex=At;
                    Columns[2]->SetScrollOffset(0);
                },At==ActivityIndex,At!=INDEX_NONE));
                Add(1,Label(FString::Printf(TEXT("%s    /    %s    /    %s    /    %s"),
                    Lead.bSuspected ? (Lead.bTrue ? TEXT("核验属实") : TEXT("核验误报")) : TEXT("确定"),
                    *Actor.Label,Actor.bTarget ? TEXT("间谍") : TEXT("非间谍"),*Labels.FindRef(Lead.Trait)),9,!Lead.bTrue));
            }
        }
        else
        {
            Add(1,Label(Rule->LeadInterval==0 ? TEXT("地点公开且已拆袋时发放全部线索。") :
                FString::Printf(TEXT("从地点公开起每隔 %d 小时发放一条线索，拆袋时补齐。"),Rule->LeadInterval),9));
            Add(1,Label(TEXT("下表含未公开人物及真实身份。命中数按本轮全部间谍特征计算。"),9));
            for (int32 I=0;I<Scene->People.Num();++I)
            {
                const auto& Person=Scene->People[I];
                const auto* Extra=Rule->Appearances.FindByPredicate([I](const auto& Entry){return Entry.Slot==I+1;});
                const FString When=Extra ? GateSummary(Extra->Gate,TEXT("随场景公开")) : TEXT("随场景公开");
                int32 Matches=0;
                for (FName Trait:Scene->Signature) if (Person.Traits.Contains(Trait)) ++Matches;
                const FLinearColor Tint=Person.bSpy ? FLinearColor(1.f,.68f,.28f) : FLinearColor(.67f,.79f,.89f);
                auto Card=SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
                    .BorderBackgroundColor(Person.bSpy?FLinearColor(.15f,.076f,.031f):FLinearColor(.045f,.062f,.080f))
                    .Padding(FMargin(12,8))[
                        SNew(SVerticalBox)
                        +SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
                            +SHorizontalBox::Slot().FillWidth(1.0f)[Label(FString::Printf(TEXT("%02d    %s"),I+1,*Person.Label),11,true)]
                            +SHorizontalBox::Slot().AutoWidth()[SNew(STextBlock).ColorAndOpacity(Tint)
                                .Text(FText::FromString(FString::Printf(TEXT("%s     /     命中 %d / %d"),
                                    Person.bSpy?TEXT("间谍"):TEXT("普通人"),Matches,Scene->Signature.Num())))]]
                        +SVerticalBox::Slot().AutoHeight().Padding(0,5,0,0)[SNew(SHorizontalBox)
                            +SHorizontalBox::Slot().FillWidth(2)[Label(List(Person.Traits))]
                            +SHorizontalBox::Slot().FillWidth(1).HAlign(HAlign_Right)[Label(When,9,Extra!=nullptr)]]
                    ];
                Card->SetTag(Person.Id);
                Add(1,Card);
            }
        }
    }
    else Add(1,Label(TEXT("新建案件场景，配置人物和间谍特征。")));

    auto Tabs=SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(2,2));
    const TCHAR* Titles[]={TEXT("场景规则"),TEXT("要素分配"),TEXT("公开条件"),TEXT("地点行为"),TEXT("姓名池"),TEXT("要素库")};
    for (int32 I=0;I<UE_ARRAY_COUNT(Titles);++I)
    {
        const auto Tab=ECaseTab(I);
        Tabs->AddSlot()[Button(Titles[I],[this,Tab]{
            CaseTab=Tab;
            Columns[1]->SetScrollOffset(0);
            Columns[2]->SetScrollOffset(0);
        },Tab==CaseTab)];
    }
    Add(2,Tabs);
    if (CaseTab==ECaseTab::Names || CaseTab==ECaseTab::Traits) {CasePools(); return;}
    if (!Rule) {Add(2,Label(TEXT("请先在左侧创建场景。"))); return;}
    Title(2,Rule->Label+TEXT("    /    ")+Rule->Id.ToString());
    if (CaseTab==ECaseTab::Matrix) {CaseMatrix(); return;}
    if (CaseTab==ECaseTab::Activities) {CaseActivities(); return;}
    const bool bGate=CaseTab==ECaseTab::Reveal;
    Add(2,Label(bGate ? TEXT("先公开场景，再检查人物的额外条件。用中栏编号指定人物，编号从 1 起。未指定的人物随场景公开。") :
        TEXT("每个场景最多 12 人。固定与随机特征之和不能超过人均要素数。在「要素分配」选择可用范围。")));
    RenderFields(2,FCaseSceneRule::StaticStruct(),[Index=SceneIndex](UShiftSettings& Data)->void*{
        auto& Rows=Data.CaseRules.Scenes;
        return Rows.IsValidIndex(Index) ? &Rows[Index] : nullptr;
    },bGate?FName("Reveal"):FName("Rules"));
    if (!bGate) Add(2,Button(TEXT("移除此场景"),[this,Index=SceneIndex]{
        C.Edit([Index](UShiftSettings& Data){
            if (Data.CaseRules.Scenes.IsValidIndex(Index)) Data.CaseRules.Scenes.RemoveAt(Index);
        });
        bResetScroll=true;
    }));
}

void SAuthoringWorkbench::CaseActivities()
{
    const auto& Rule=C.Data()->CaseRules.Scenes[SceneIndex];
    const auto& Rows=Rule.Activities;
    ActivityIndex=FMath::Clamp(ActivityIndex,0,FMath::Max(0,Rows.Num()-1));
    Add(2,Label(TEXT("每个地点生成 1–24 条。先用真实行为覆盖间谍特征，疑似记录可能误报身份。地点关键词可配多条行为。"),9));
    RenderFields(2,FCaseSceneRule::StaticStruct(),[Index=SceneIndex](UShiftSettings& Data)->void*{
        auto& Scenes=Data.CaseRules.Scenes;
        return Scenes.IsValidIndex(Index) ? &Scenes[Index] : nullptr;
    },"Activities");
    Title(2,FString::Printf(TEXT("地点关键词与行为    /    %d"),Rows.Num()));
    auto Create=[this](int32 Source){
        const int32 Added=C.AddActivity(SceneIndex,Source);
        if (Added!=INDEX_NONE) ActivityIndex=Added;
    };
    Add(2,SNew(SHorizontalBox)
        +SHorizontalBox::Slot().Padding(1)[Button(TEXT("+ 新建行为"),[Create]{Create(INDEX_NONE);})]
        +SHorizontalBox::Slot().Padding(1)[Button(TEXT("复制行为"),[Create,I=ActivityIndex]{Create(I);},false,!Rows.IsEmpty())]);
    if (Rows.IsEmpty())
    {
        Add(2,Label(TEXT("先在「要素分配」选择可用要素，给每个固定和参与抽取的间谍特征至少配置一条行为。")));
        return;
    }
    TArray<FName> Options;
    for (const auto& A:Rows)
        Options.Emplace(*FString::Printf(TEXT("%02d    %s    ·    %s    /    %s"),Options.Num()+1,
            *A.Place.Left(24),*A.Keyword.Left(24),*A.Id.ToString().Left(64)));
    Add(2,Pick(Options[ActivityIndex].ToString(),Options,[this,Options](FName Id){
        ActivityIndex=Options.IndexOfByKey(Id);
    }));
    Add(2,Label(TEXT("示例　西门 · 汽车 · 驾车进入厂区 · 有车。行为只写动作，时间、地点、状态词与身份会自动补齐。"),9));
    RenderFields(2,FCaseActivity::StaticStruct(),[Scene=SceneIndex,Index=ActivityIndex](UShiftSettings& Data)->void*{
        if (!Data.CaseRules.Scenes.IsValidIndex(Scene)) return nullptr;
        auto& List=Data.CaseRules.Scenes[Scene].Activities;
        return List.IsValidIndex(Index) ? &List[Index] : nullptr;
    });
    Add(2,Button(TEXT("移除此行为"),[this,Scene=SceneIndex,Index=ActivityIndex]{C.RemoveActivity(Scene,Index);}));
}

void SAuthoringWorkbench::CaseMatrix()
{
    const auto& Rules=C.Data()->CaseRules;
    const auto& Scene=Rules.Scenes[SceneIndex];
    Add(2,Label(FString::Printf(TEXT("人均 %d 项     /     间谍固定 %d 项，另从 %d 项中抽 %d 项"),
        Scene.TraitCount,Scene.Fixed.Num(),Scene.Pool.Num(),Scene.RandomCount),10,true));
    Add(2,Label(TEXT("点要素名编辑定义。选择固定或随机会自动启用该项，取消可用会同时清除两种标记。"),9));
    TArray<FName> Keys;
    for (const auto& Entry:Rules.Traits) Keys.AddUnique(Entry.Id);
    for (const auto* Set : {&Scene.Allowed,&Scene.Fixed,&Scene.Pool}) for (FName Id:*Set) Keys.AddUnique(Id);
    for (FName Id:Keys)
    {
        const int32 Index=Rules.Traits.IndexOfByPredicate([Id](const auto& Item){return Item.Id==Id;});
        const FString Name=Index!=INDEX_NONE ? Rules.Traits[Index].Label+TEXT("    /    ")+Id.ToString() :
            TEXT("缺失    /    ")+Id.ToString();
        auto Toggle=[this,Id,Position=SceneIndex](int32 Field){
            C.Edit([&](UShiftSettings& Data){
                if (!Data.CaseRules.Scenes.IsValidIndex(Position)) return;
                auto& Rule=Data.CaseRules.Scenes[Position];
                if (Field==0)
                {
                    if (!Rule.Allowed.Remove(Id)) {Rule.Allowed.Add(Id); return;}
                    Rule.Fixed.Remove(Id);
                    Rule.Pool.Remove(Id);
                    return;
                }
                auto& List=Field==1?Rule.Fixed:Rule.Pool;
                if (List.Remove(Id)) return;
                Rule.Allowed.AddUnique(Id);
                (Field==1 ? Rule.Pool : Rule.Fixed).Remove(Id);
                List.Add(Id);
            });
        };
        auto Cell=[this,Toggle](const TCHAR* Text,bool bSelected,int32 Field){
            return Button(FString(bSelected?TEXT("● "):TEXT("○ "))+Text,[Toggle,Field]{Toggle(Field);},bSelected);
        };
        Add(2,SNew(SHorizontalBox)
            +SHorizontalBox::Slot().FillWidth(2.8f)[Button(Name,[this,Index]{
                TraitIndex=Index; CaseTab=ECaseTab::Traits; Columns[2]->SetScrollOffset(0);
            },false,Index!=INDEX_NONE)]
            +SHorizontalBox::Slot()[Cell(TEXT("可用"),Scene.Allowed.Contains(Id),0)]
            +SHorizontalBox::Slot()[Cell(TEXT("固定"),Scene.Fixed.Contains(Id),1)]
            +SHorizontalBox::Slot()[Cell(TEXT("随机"),Scene.Pool.Contains(Id),2)]);
    }
    if (Keys.IsEmpty()) Add(2,Label(TEXT("尚无要素，请在「要素库」添加。")));
}

void SAuthoringWorkbench::CasePools()
{
    const auto& Rules=C.Data()->CaseRules;
    if (CaseTab==ECaseTab::Names)
    {
        Title(2,TEXT("姓名池    /    本轮不重名"));
        Add(2,Label(TEXT("所有潜在场景共用。每行一个姓名，名字数量至少应等于各场景人数之和。")));
        Add(2,Button(TEXT("+ 新增姓名"),[this]{
            C.Edit([](UShiftSettings& Data){Data.CaseRules.Names.Emplace();});
            Columns[2]->ScrollToEnd();
        }));
        for (int32 I=0;I<Rules.Names.Num();++I)
        {
            auto Input=TextInput(Rules.Names[I],[this,I](FString Value){
                C.Edit([&](UShiftSettings& Data){
                    if (Data.CaseRules.Names.IsValidIndex(I)) Data.CaseRules.Names[I]=Value.TrimStartAndEnd();
                });
            });
            Add(2,SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(FString::Printf(TEXT("%02d    "),I+1))]
                +SHorizontalBox::Slot().Padding(0,0,5,0)[Input]
                +SHorizontalBox::Slot().AutoWidth()[Button(TEXT("移除"),[this,I]{
                    C.Edit([I](UShiftSettings& Data){
                        if (Data.CaseRules.Names.IsValidIndex(I)) Data.CaseRules.Names.RemoveAt(I);
                    });
                })]);
        }
        return;
    }

    Title(2,TEXT("要素库    /    所有场景共用"));
    Add(2,Button(TEXT("+ 新建要素"),[this]{
        C.Edit([this](UShiftSettings& Data){
            auto& Traits=Data.CaseRules.Traits;
            FCaseTrait Entry;
            AssignCaseId(Entry,Traits,TEXT("Trait"),TEXT("新要素"));
            Entry.Group=Entry.Id;
            TraitIndex=Traits.Add(MoveTemp(Entry));
        });
        Columns[2]->SetScrollOffset(0);
    }));
    if (Rules.Traits.IsEmpty()) return;
    TraitIndex=FMath::Clamp(TraitIndex,0,Rules.Traits.Num()-1);
    TArray<FName> Ids;
    for (const auto& Item:Rules.Traits)
        Ids.Emplace(*FString::Printf(TEXT("%02d   %s    /    %s"),Ids.Num()+1,*Item.Label.Left(40),*Item.Id.ToString().Left(64)));
    const auto& Trait=Rules.Traits[TraitIndex];
    Add(2,Pick(Ids[TraitIndex].ToString(),Ids,[this,Ids](FName Id){
        TraitIndex=Ids.IndexOfByKey(Id);
    }));
    Add(2,Label(TEXT("同一人物每组只取一项。人数上限按场景计算，0 表示不限。修改 ID 或移除前请检查引用。"),9));
    RenderFields(2,FCaseTrait::StaticStruct(),[Index=TraitIndex](UShiftSettings& Data)->void*{
        auto& Traits=Data.CaseRules.Traits;
        return Traits.IsValidIndex(Index) ? &Traits[Index] : nullptr;
    });
    for (const auto& Scene:Rules.Scenes)
    {
        if (Scene.Allowed.Contains(Trait.Id)) Add(2,Label(TEXT("场景引用    ")+Scene.Label,9));
        for (const auto& Activity:Scene.Activities)
            if (Activity.Trait==Trait.Id)
                Add(2,Label(TEXT("行为引用    ")+Scene.Label+TEXT("  /  ")+Activity.Id.ToString(),9));
    }
    for (const auto& Other:Rules.Traits)
        if (Other.Requires.Contains(Trait.Id) || Other.Excludes.Contains(Trait.Id))
            Add(2,Label(TEXT("要素引用    ")+Other.Label,9));
    Add(2,Button(TEXT("移除此要素"),[this,Index=TraitIndex]{
        C.Edit([Index](UShiftSettings& Data){
            auto& Traits=Data.CaseRules.Traits;
            if (Traits.IsValidIndex(Index)) Traits.RemoveAt(Index);
        });
        Columns[2]->SetScrollOffset(0);
    }));
}
