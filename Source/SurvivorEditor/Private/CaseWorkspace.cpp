#include "SAuthoringWorkbench.h"
#include "CaseCanvas.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
TSharedRef<SWidget> Legend(const FString& Text,const FLinearColor& Tint)
{
    return SNew(STextBlock).Text(FText::FromString(Text)).ColorAndOpacity(Tint)
        .Font(FCoreStyle::GetDefaultFontStyle("Bold",10));
}

FString RoleName(bool bSpy)
{
    return bSpy ? TEXT("间谍") : TEXT("非间谍");
}
}

void SAuthoringWorkbench::OpenCase()
{
    C.Case.bPlayer=false;
    Show(EWorkbenchPage::Case);
}

void SAuthoringWorkbench::RenderCase()
{
    using namespace CaseCanvas;
    const auto& D=*C.Data();
    const auto& Rules=D.CaseRules.Scenes;
    SceneIndex=FMath::Clamp(SceneIndex,0,FMath::Max(0,Rules.Num()-1));
    SeedControls();
    Title(0,TEXT("案件地点    /    只读预览"));
    for (int32 I=0;I<Rules.Num();++I)
    {
        const auto& Rule=Rules[I];
        Add(0,Button(FString::Printf(TEXT("%s    /    %d 条线索"),*Rule.Label,Rule.LeadCount),[this,I]{
            SceneIndex=I;
            C.FocusCase(NAME_None);
            bResetScroll=true;
        },I==SceneIndex));
    }
    Add(0,Button(TEXT("编辑案件种子  →"),[this]{
        CaseTab=ECaseTab::Matrix;
        Show(EWorkbenchPage::CaseSeeds);
    }));
    Title(0,TEXT("玩家路线"));
    Add(0,Label(C.EventId.ToString()+TEXT("  /  ")+C.OptionId.ToString(),9));
    Add(0,Button(TEXT("查看玩家所见   →"),[this]{if(C.PlayerPreview()) bResetScroll=true;},true));
    Add(0,Button(TEXT("设置试跑路线  →"),[this]{Show(EWorkbenchPage::Simulate);}));
    Add(0,Label(TEXT("作者图包含未公开地点、行为人和核验结果。玩家视图仅显示该路线当时收到的内容。"),9));

    const auto Graph=AuthoringCase::Build(D,C.Seed);
    const auto Slice=C.CaseSlice(Graph,SceneIndex);
    if (Slice.Selected==INDEX_NONE)
    {
        Title(1,TEXT("暂时无法预览"));
        if (Graph.Errors.IsEmpty()) Add(1,Label(TEXT("请先创建地点和行为。")));
        for (const auto& Issue:Graph.Errors) Add(1,Label(Issue));
        Add(1,Button(TEXT("检查全部配置  →"),[this]{Show(EWorkbenchPage::Review);}));
        return;
    }

    const auto& Scene=Graph.Plan.Scenes[SceneIndex];
    const auto& Rule=Rules[SceneIndex];
    const auto& Files=Graph.Files;
    const auto& Ids=Files.Leads.FindChecked(Scene.Id);
    const auto& Lead=Scene.Leads[Slice.Selected];
    const FName Selected=Ids[Slice.Selected];
    const auto& Paper=Files.Clues.FindChecked(Selected);
    const auto& Review=Graph.Reviews[SceneIndex];

    // Slate callbacks can outlive the local graph. Keep only stable IDs.
    auto Select=[this](FName Clue,FName Person){
        C.FocusCase(Clue,Person);
        Columns[2]->SetScrollOffset(0);
        bRefresh=true;
    };
    Title(1,FString::Printf(TEXT("%s    /    种子 %d    /    线索 %02d–%02d  共 %d 条"),
        *Scene.Label,C.Seed,Slice.First+1,Slice.End,Ids.Num()));
    Add(1,SNew(SHorizontalBox)
        +SHorizontalBox::Slot()[Legend(TEXT("01   地点行为"),Blue)]
        +SHorizontalBox::Slot().HAlign(HAlign_Center)[Legend(TEXT("02   线索与核验"),Gold)]
        +SHorizontalBox::Slot().HAlign(HAlign_Right)[Legend(TEXT("03   人物与要素"),Mint)]);
    Add(1,SNew(SHorizontalBox)
        +SHorizontalBox::Slot().AutoWidth().Padding(0,0,18,0)[Legend(TEXT("━  行为来源"),Blue)]
        +SHorizontalBox::Slot().AutoWidth().Padding(0,0,18,0)[Legend(TEXT("━  对应人物"),Mint)]
        +SHorizontalBox::Slot().AutoWidth().Padding(0,0,18,0)[Legend(TEXT("━  实际行为人"),Gold)]
        +SHorizontalBox::Slot().AutoWidth()[Legend(TEXT("■  误报"),Rose)]);
    if (Ids.Num()>FCaseSlice::PageSize)
    {
        const int32 Before=FMath::Max(0,Slice.First-FCaseSlice::PageSize);
        const int32 After=FMath::Min(Ids.Num()-1,Slice.End);
        Add(1,SNew(SHorizontalBox)
            +SHorizontalBox::Slot().Padding(1)[Button(TEXT("← 上一组"),[Select,Key=Ids[Before]]{Select(Key,NAME_None);},false,Slice.First>0)]
            +SHorizontalBox::Slot().Padding(1)[Button(TEXT("下一组 →"),[Select,Key=Ids[After]]{Select(Key,NAME_None);},false,Slice.End<Ids.Num())]);
    }

    FLayout Layout;
    for (FName Key:Slice.Activities)
    {
        const auto* Row=Rule.Activities.FindByPredicate([Key](const auto& A){return A.Id==Key;});
        if (!Row) continue;
        int32 At=Slice.First;
        while (Scene.Leads[At].Activity!=Key) ++At;
        Layout.Cards[0].Add({Row->Place+TEXT("  ·  ")+Row->Keyword,Row->Action,
            Key.ToString()+TEXT("    /    ")+Files.Traits.FindRef(Row->Trait),Blue,Key==Lead.Activity,
            [Select,Id=Ids[At]]{Select(Id,NAME_None);}});
    }
    for (int32 I=Slice.First;I<Slice.End;++I)
    {
        const auto& Entry=Scene.Leads[I];
        const auto& Row=Files.Clues.FindChecked(Ids[I]);
        const bool bActive=I==Slice.Selected;
        FString Detail=Entry.bSuspected ? TEXT("疑似") : TEXT("确定");
        Detail+=RoleName(Entry.bReportedSpy);
        if (Entry.bSuspected) Detail+=Entry.bTrue ? TEXT("   /   属实") : TEXT("   /   误报");
        const auto Caption=FString::Printf(TEXT("%02d    %02d:%02d   ·   %s"),I+1,Entry.Minute/60,Entry.Minute%60,*Files.Traits.FindRef(Entry.Trait));
        Layout.Cards[1].Add({Caption,Detail,Row.Body,Entry.bTrue ? Gold : Rose,bActive,
            [Select,Id=Ids[I]]{Select(Id,NAME_None);}});
        Layout.Wires.Add({ELine::Activity,Slice.Activities.IndexOfByKey(Entry.Activity),I-Slice.First,bActive});
        for (int32 J=0;J<Scene.People.Num();++J)
        {
            const FName Person=Scene.People[J].Id;
            if (Person!=Entry.Person && !Row.MatchPersonIds.Contains(Person)) continue;
            Layout.Wires.Add({Person==Entry.Person ? ELine::Actor : ELine::Match,I-Slice.First,J,
                C.Case.Person.IsNone() ? bActive : Person==C.Case.Person});
        }
    }
    for (const auto& Person:Scene.People)
    {
        const auto& Card=Files.People.FindChecked(Person.Id);
        const auto Tags=FString::Join(Card.Tags,TEXT(" · "));
        Layout.Cards[2].Add({Card.Label+TEXT("   /   ")+RoleName(Person.bSpy),Tags,Tags,
            Person.Id==Lead.Person ? Gold : Mint,C.Case.Person.IsNone() ? Paper.MatchPersonIds.Contains(Person.Id) : C.Case.Person==Person.Id,
            [Select,Selected,Id=Person.Id]{Select(Selected,Id);}});
    }
    Add(1,Draw(MoveTemp(Layout)));

    Title(2,FString::Printf(TEXT("线索 %02d    /    %s"),Slice.Selected+1,*Selected.ToString()));
    Add(2,Label(Paper.Body,11));
    if (Lead.bSuspected)
    {
        Title(2,Lead.bTrue ? TEXT("核验后    /    属实") : TEXT("核验后    /    误报"));
        Add(2,Label(Files.Corrections.FindRef(Selected)));
        Add(2,Label(TEXT("玩家在终端申请核验，下一整点收到结果后才可挂板。"),9));
    }
    else Add(2,Label(TEXT("确定线索可直接挂板。"),9,true));
    const int32 Offset=Rule.LeadInterval*Slice.Selected;
    Add(2,Label(FString::Printf(TEXT("常规投放    地点公开后 +%d 小时。需拆袋，可由事件提前发放。"),Offset),9));
    const auto& Actor=Files.People.FindChecked(Lead.Person);
    Add(2,Label(TEXT("真实行为人    ")+Actor.Label+TEXT("    /    ")+RoleName(Actor.bTarget),10,true));
    auto Names=[&](const TArray<FName>& People){
        return FString::JoinBy(People,TEXT("、"),[&](FName Id){return Files.People.FindChecked(Id).Label;});
    };
    Add(2,Label(TEXT("对应「")+Files.Traits.FindRef(Lead.Trait)+TEXT("」    ")+Names(Paper.MatchPersonIds)));
    const int32 At=Rule.Activities.IndexOfByPredicate([&](const auto& A){return A.Id==Lead.Activity;});
    Add(2,Button(TEXT("编辑地点行为  →"),[this,At]{
        CaseTab=ECaseTab::Activities;
        ActivityIndex=At;
        Show(EWorkbenchPage::CaseSeeds);
    }));
    if (const auto* Focus=Files.People.Find(C.Case.Person))
    {
        Title(2,Focus->Label+TEXT("    /    全部对应线索"));
        if (Slice.Related.IsEmpty()) Add(2,Label(TEXT("没有匹配此人标签的行为线索。")));
        for (int32 I:Slice.Related)
            Add(2,Button(FString::Printf(TEXT("%02d    %s"),I+1,*Files.Clues.FindChecked(Ids[I]).Body),
                [Select,Key=Ids[I]]{Select(Key,NAME_None);},I==Slice.Selected));
    }
    Title(2,Review.bDistinguishable ? TEXT("推理检查    /    可区分") : TEXT("推理检查    /    仍有歧义"));
    Add(2,Label(FString::Printf(TEXT("共 %d 条，疑似 %d 条，其中误报 %d 条。\n核验后间谍特征覆盖 %d / %d。"),
        Ids.Num(),Review.Pending,Review.Incorrect,Review.Covered.Num(),Scene.Signature.Num())));
    Add(2,Label(TEXT("符合全部间谍行为    ")+Names(Review.Candidates),10,true));
    Add(2,Label(TEXT("按完整线索与全员档案检查。实际公开条件、领取和核验时间请在隔离试跑中确认。"),9));
    for (const auto& Warning:Graph.Warnings) Add(2,Label(Warning,9));
}
