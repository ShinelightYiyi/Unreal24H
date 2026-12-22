#include "SAuthoringWorkbench.h"
#include "CaseCanvas.h"
#include "Misc/MessageDialog.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
using FLink=AuthoringCase::FEdge;
using AuthoringCase::EKind;

FString TimeCaption(int32 Hour)
{
    return Hour<0 ? TEXT("未排期") : FString::Printf(TEXT("%02d:00"),Hour);
}

FString PortTitle(const UShiftSettings& D,const FLink& Edge,bool bHeld)
{
    const auto* P=D.Person(Edge.Person);
    const auto* E=D.Event(Edge.Event);
    const auto* O=D.Choice(Edge.Option);
    const auto* A=O ? D.Action(O->Action) : nullptr;
    const FString Person=P ? P->Label : Edge.Person.ToString();
    switch (Edge.Kind)
    {
    case EKind::Bag: return TEXT("打开物资袋");
    case EKind::Hourly: return TimeCaption(Edge.Hour)+(bHeld ? TEXT("  暂扣补件") : TEXT("  例行材料"));
    case EKind::Verify: return Person+TEXT("  /  核验");
    case EKind::Search: return Person+TEXT("  /  搜查");
    case EKind::Locker: return Person+TEXT("  /  柜中原件");
    case EKind::Require: return TEXT("前置  /  ")+(E ? E->Title : Edge.Event.ToString());
    case EKind::Grant: return E ? E->Title : Edge.Event.ToString();
    case EKind::Choice: return A ? A->Label : Edge.Option.ToString();
    case EKind::Callback: return E ? E->Title : Edge.Event.ToString();
    default: return FString();
    }
}

FString PortDetail(const UShiftSettings& D,const FLink& Edge,bool bHeld)
{
    FString Info;
    const auto* Event=D.Event(Edge.Event);
    const auto Timing=Event && Event->IsRandom() ? FString(TEXT("随机时段")) : TimeCaption(Edge.Hour);
    switch (Edge.Kind)
    {
    case EKind::Verify: Info=TEXT("次时回执 · 开班表"); break;
    case EKind::Search: Info=TEXT("搜查 · 1 小时"); break;
    case EKind::Locker: Info=TEXT("共鸣原件 / 申请调阅"); break;
    case EKind::Bag: Info=TEXT("开袋即得"); break;
    case EKind::Hourly: Info=bHeld ? TimeCaption(Edge.Hour+1)+TEXT(" 补发") : TEXT("例行 · 可能延迟"); break;
    case EKind::Require: Info=TEXT("抽取前需持有"); break;
    case EKind::Grant: Info=Timing+TEXT(" 触发发放"); break;
    case EKind::Choice: Info=Timing+TEXT(" 成功发放"); break;
    case EKind::Callback: Info=TimeCaption(Edge.Hour)+TEXT(" 回访发放"); break;
    default: break;
    }
    return Edge.Clue.IsNone() ? Info+TEXT("  ·  空") : Info;
}

FString NameOf(const UShiftSettings& D,FName Table,FName Id)
{
    if (Table=="Events") return D.Event(Id)->Title;
    if (Table=="Characters") return D.Person(Id)->Label;
    return D.Clue(Id)->Label;
}

TSharedRef<SWidget> Legend(const FString& Text,const FLinearColor& Tint)
{
    return SNew(STextBlock).Text(FText::FromString(Text)).ColorAndOpacity(Tint)
        .Font(FCoreStyle::GetDefaultFontStyle("Bold",10));
}
}

void SAuthoringWorkbench::OpenCase(FName Table,FName Id,FName Option)
{
    C.FocusCase(Table,Id,Option);
    CaseCategory=Table;
    bResetScroll=true;
}

void SAuthoringWorkbench::Wire(const FLink& Slot,FName Material)
{
    if (Slot.Clue==Material) return;
    if (!Slot.Clue.IsNone() && !Material.IsNone())
    {
        const FString Text=FString::Printf(TEXT("将「%s」关联的线索从 %s 替换为 %s？\n共享选项和回访的全部引用都会受影响。"),
            *PortTitle(*C.Data(),Slot,false),*Slot.Clue.ToString(),*Material.ToString());
        if (FMessageDialog::Open(EAppMsgType::YesNo,FText::FromString(Text))!=EAppReturnType::Yes) return;
    }
    if (C.SetPort(Slot,Material))
    {
        C.Case.Port=Slot;
        C.Case.Port.Clue=Material;
        if (!Material.IsNone()) C.Case.Clue=Material;
    }
}

void SAuthoringWorkbench::RenderCase()
{
    using namespace CaseCanvas;
    const auto& D=*C.Data();
    auto& S=C.Case;
    auto Graph=AuthoringCase::Build(D);
    const auto Slice=C.CaseSlice(Graph);
    const auto* Paper=D.Clue(S.Clue);
    const auto* Person=D.Person(S.Person);
    const auto* Port=Slice.Ports.IsValidIndex(Slice.Selected) ? &Slice.Ports[Slice.Selected] : nullptr;
    const auto* Pivot=S.Table=="Events" ? D.Event(S.Row) : nullptr;
    const auto People=D.Characters->GetRowNames();

    Title(0,TEXT("案件目录"));
    Add(0,Label(TEXT("选择展开起点。切换分类可保留当前关系图。"),9));
    auto Filters=SNew(SHorizontalBox);
    for (auto Key : TArray<FName>{"Events","Characters","Clues"})
    {
        const auto Caption=Key=="Events" ? TEXT("事件") : Key=="Characters" ? TEXT("人物") : TEXT("线索");
        Filters->AddSlot().Padding(1)[Button(Caption,[this,Key]{
            CaseCategory=Key; Columns[0]->SetScrollOffset(0);
        },CaseCategory==Key)];
    }
    Add(0,Filters);
    const auto* Table=C.Table(D,CaseCategory);
    for (FName Id : Table->GetRowNames())
    {
        auto Name=NameOf(D,CaseCategory,Id);
        if (CaseCategory=="Events" && D.Event(Id)->IsCallback()) Name=TEXT("回访   ")+Name;
        if (CaseCategory=="Events" && D.Event(Id)->IsRandom()) Name=TEXT("随机   ")+Name;
        if (CaseCategory=="Clues") Name+=TEXT("  /  ")+D.Clue(Id)->SourceId.ToString();
        Add(0,Button(Name,[this,Id]{
            C.FocusCase(CaseCategory,Id); Columns[1]->SetScrollOffset(0); Columns[2]->SetScrollOffset(0);
        },CaseCategory==S.Table && Id==S.Row));
    }
    Title(0,TEXT("添加到画布"));
    Add(0,Label(TEXT("选择材料，再拖向入口或人物。"),9));
    Add(0,Pick(S.Clue.ToString(),D.Clues->GetRowNames(),[this](FName Id){ C.Case.Clue=Id; }));
    if (Paper)
    {
        CopyControls(0,TEXT("复制当前材料"),[this](FName Id){
            C.SelectTable("Clues",C.Case.Clue);
            if(C.CopyContent(Id)) C.Case.Clue=Id;
        });
    }
    Add(0,Button(TEXT("查看检查结果"),[this]{Show(EWorkbenchPage::Review);}));

    FString PivotLabel=S.Table=="Events" ? TEXT("事件") : S.Table=="Characters" ? TEXT("人物") : TEXT("线索");
    if (S.Row.IsNone()) {Title(1,TEXT("请选择有效起点"));return;}
    Title(1,PivotLabel+TEXT("   /   ")+NameOf(D,S.Table,S.Row)+TEXT("     ·     ")+S.Row.ToString());
    Add(1,SNew(SHorizontalBox)
        +SHorizontalBox::Slot().AutoWidth().Padding(0,0,18,0)[Legend(TEXT("━  发放"),Blue)]
        +SHorizontalBox::Slot().AutoWidth().Padding(0,0,18,0)[Legend(TEXT("━  前置"),Rose)]
        +SHorizontalBox::Slot().AutoWidth().Padding(0,0,18,0)[Legend(TEXT("━  归属"),Mint)]
        +SHorizontalBox::Slot().AutoWidth()[Legend(TEXT("━  印证"),Gold)]);
    Add(1,Label(TEXT("点击节点选中。将材料拖到左侧设置入口，拖到右侧添加归属。印证需单独设置。"),9));
    Add(1,SNew(SHorizontalBox)
        +SHorizontalBox::Slot()[Legend(TEXT("01   事件与调查"),Blue)]
        +SHorizontalBox::Slot().HAlign(HAlign_Center)[Legend(TEXT("02   线索与来源"),Gold)]
        +SHorizontalBox::Slot().HAlign(HAlign_Right)[Legend(TEXT("03   嫌疑人"),Mint)]);

    FLayout Layout;
    for (int32 I=0;I<Slice.Ports.Num();++I)
    {
        const auto Edge=Slice.Ports[I];
        const bool bHeld=Pivot && Pivot->bHoldBrief && Edge.Kind==EKind::Hourly;
        const auto Caption=PortTitle(D,Edge,bHeld);
        const auto Detail=PortDetail(D,Edge,bHeld);
        Layout.Cards[0].Add({Caption,Detail,Caption+TEXT("\n")+Detail+TEXT("\n")+Edge.Clue.ToString(),
            Edge.Kind==EKind::Require ? Rose : Blue,I==Slice.Selected,NAME_None,
            [this,Edge]{
                C.Case.Port=Edge;
                if (C.Data()->Clue(Edge.Clue)) C.Case.Clue=Edge.Clue;
                bRefresh=true;
            },
            [this,Edge](FName Id){ Wire(Edge,Id); bRefresh=true; }});
        const int32 At=Slice.Clues.IndexOfByKey(Edge.Clue);
        if (At>=0) Layout.Wires.Add({Edge.Kind==EKind::Require ? ELine::Requires : ELine::Gives,I,At,Edge.Clue==S.Clue});
    }
    for (int32 I=0;I<Slice.Clues.Num();++I)
    {
        const FName Id=Slice.Clues[I];
        const auto& Row=*D.Clue(Id);
        const auto Detail=Row.SourceId.ToString()+(Row.bCanPin ? TEXT("   /   可挂板") : TEXT("   /   阅读"));
        Layout.Cards[1].Add({Row.Label,Detail,Id.ToString()+TEXT("\n")+Row.Body,Gold,Id==S.Clue,Id,
            [this,Id]{ C.Case.Clue=Id; bRefresh=true; },{}});
    }
    for (FName Id : People)
    {
        const auto& Row=*D.Person(Id);
        const auto Detail=FString::Join(Row.Tags,TEXT(" · "))+(Row.bTarget ? TEXT("   /   目标") : FString());
        Layout.Cards[2].Add({Row.Label,Detail,Id.ToString()+TEXT("\n")+Row.Profile,Mint,Id==S.Person,NAME_None,
            [this,Id]{ C.Case.Person=Id; bRefresh=true; },
            [this,Id](FName Clue){
                C.Case.Person=Id; C.Case.Clue=Clue;
                C.SetRelation(Clue,Id,EKind::Match,true); bRefresh=true;
            }});
    }
    for (const auto& Edge : Graph.Edges)
    {
        if (Edge.Kind!=EKind::Match && Edge.Kind!=EKind::Support) continue;
        const int32 Left=Slice.Clues.IndexOfByKey(Edge.Clue), Right=People.IndexOfByKey(Edge.Person);
        if (Left<0 || Right<0) continue;
        Layout.Wires.Add({Edge.Kind==EKind::Match ? ELine::Match : ELine::Support,Left,Right,Edge.Clue==S.Clue});
    }
    Add(1,Draw(MoveTemp(Layout)));
    if (Slice.Ports.IsEmpty()) Add(1,Label(TEXT("未找到获取路径。可先从事件或人物展开，再把材料拖到左侧入口。")));
    if (Paper)
    {
        Title(1,Paper->Label+TEXT("   /   ")+S.Clue.ToString());
        Add(1,Label(Paper->Body,11));
        const auto Group=Graph.SourceGroups.FindRef(Paper->SourceId);
        Add(1,Label(TEXT("同源  ")+Paper->SourceId.ToString()+TEXT("   ·   ")+
            FString::JoinBy(Group,TEXT("、"),[&](FName Id){return D.Clue(Id)->Label;})+TEXT("。对同一人最多计一份。"),9));
    }

    Title(2,TEXT("作者视图   /   关系编辑"));
    Add(2,Button(TEXT("查看玩家所见   →"),[this]{if(C.PlayerPreview()) bResetScroll=true;},true));
    Add(2,Label(TEXT("使用隔离试跑所选路线   ")+C.EventId.ToString()+TEXT(" / ")+C.OptionId.ToString(),9));
    if (Paper && Person)
    {
        const bool bMatch=Paper->MatchPersonIds.Contains(S.Person);
        const bool bSupport=Paper->Supports.Contains(S.Person);
        Title(2,Paper->Label+TEXT("   →   ")+Person->Label);
        Add(2,SNew(SHorizontalBox)
            +SHorizontalBox::Slot().Padding(1)[Button(bMatch?TEXT("解除归属"):TEXT("添加归属"),[this,bMatch]{
                C.SetRelation(C.Case.Clue,C.Case.Person,EKind::Match,!bMatch);
            },bMatch,bMatch||Paper->bCanPin)]
            +SHorizontalBox::Slot().Padding(1)[Button(bSupport?TEXT("解除印证"):TEXT("添加印证"),[this,bSupport]{
                C.SetRelation(C.Case.Clue,C.Case.Person,EKind::Support,!bSupport);
            },bSupport,bSupport||Paper->bCanPin)]);
        if (!Paper->bCanPin) Add(2,Label(TEXT("仅供阅读。可在材料字段开启允许匹配。")));
        else if (bSupport && !bMatch) Add(2,Label(TEXT("缺少归属，当前印证无法计入假设。")));
        else Add(2,Label((bMatch ? FString::Printf(TEXT("首次匹配恢复至多 %d 理智。"),D.MatchSanity) : FString(TEXT("尚未归属。")))+
            (bSupport ? TEXT("可支持指控。") : TEXT("不支持指控。")),9));
        Add(2,Button(TEXT("编辑材料与来源  /  ")+S.Clue.ToString(),[this]{C.SelectTable("Clues",C.Case.Clue); Show(EWorkbenchPage::Library);}));
    }
    if (Port)
    {
        Title(2,TEXT("入口   /   ")+PortTitle(D,*Port,Pivot && Pivot->bHoldBrief));
        const bool bOptional=Port->Kind==EKind::Choice || Port->Kind==EKind::Grant || Port->Kind==EKind::Require ||
            Port->Kind==EKind::Callback || Port->Kind==EKind::Hourly;
        const bool bSame=S.Clue==Port->Clue;
        Add(2,Label(TEXT("当前材料   ")+(D.Clue(Port->Clue)?D.Clue(Port->Clue)->Label:Port->Clue.ToString())+
            TEXT("    /    ")+PortDetail(D,*Port,Pivot && Pivot->bHoldBrief)));
        if (Port->Kind==EKind::Hourly) Add(2,Label(TEXT("这是全局整点材料。修改后也会影响没有触发此事件的路线。"),9));
        if (Port->Kind==EKind::Choice || Port->Kind==EKind::Callback)
            Add(2,Label(TEXT("共享引用   ")+Port->Option.ToString()+TEXT("。修改会影响所有使用者。"),9));
        Add(2,SNew(SHorizontalBox)
            +SHorizontalBox::Slot().Padding(1)[Button(bSame?TEXT("已连接"):TEXT("接入所选材料"),[this,Edge=*Port]{Wire(Edge,C.Case.Clue);},false,!bSame && Paper)]
            +SHorizontalBox::Slot().Padding(1)[Button(TEXT("断开入口"),[this,Edge=*Port]{Wire(Edge,NAME_None);},false,bOptional && !Port->Clue.IsNone())]);
        if (D.Event(Port->Event))
        {
            Add(2,Button(TEXT("打开事件流程  /  ")+Port->Event.ToString(),[this,Edge=*Port]{
                C.SelectEvent(Edge.Event,Edge.Option); bRoot=Edge.Kind!=EKind::Choice; Show(EWorkbenchPage::Flow);
            }));
            if (const auto* E=D.Event(Port->Event); !E->IsCallback())
                Add(2,Button(TEXT("用此事件设置试跑"),[this,Edge=*Port]{
                    C.SelectEvent(Edge.Event,Edge.Option); Show(EWorkbenchPage::Simulate);
                }));
        }
    }
    if (Person)
    {
        Title(2,Person->Label+TEXT("   /   ")+S.Person.ToString());
        Add(2,Label(Person->Profile));
        Add(2,SNew(SHorizontalBox)
            +SHorizontalBox::Slot().Padding(1)[Button(Person->bTarget?TEXT("身份 · 间谍"):TEXT("身份 · 非间谍"),[this]{C.TogglePersonFlag(true);},Person->bTarget)]
            +SHorizontalBox::Slot().Padding(1)[Button(Person->bOnFirstCard?TEXT("首批工卡"):TEXT("完整班表"),[this]{C.TogglePersonFlag(false);},Person->bOnFirstCard)]);
        Add(2,Button(TEXT("编辑人物与标签"),[this]{C.SelectTable("Characters",C.Case.Person); Show(EWorkbenchPage::Library);}));
        const auto Stats=C.Coverage(S.Person);
        Add(2,Label(FString::Printf(TEXT("全表独立来源 %d 份，可印证 %d 份。"),Stats.Sources,Stats.Supporting),9));
        if (!C.Playback.Frames.IsEmpty())
        {
            auto At=[](int32 Hour)->FString{return Hour<0 ? TEXT("未达到") : TimeCaption(Hour);};
            Add(2,Label(FString::Printf(TEXT("本路线结束前可归属 %d 份，可印证 %d 份。\n两份独立来源  %s    两份印证  %s"),
                Stats.Observed,Stats.ObservedSupporting,*At(Stats.PairHour),*At(Stats.CorroboratedHour)),9,true));
            Add(2,Label(TEXT("按已解锁人物与已获得材料统计，不代替实际挂板或举报。"),9));
        }
        else Add(2,Label(TEXT("查看玩家所见后返回，可核对这条路线何时凑齐两份独立材料。"),9));
        Add(2,Label(FString::Printf(TEXT("举报按身份判定。信任低于 %d 需两份独立材料，其他情况需一份。"),D.LowTrust),9));
    }
    Title(2,FString::Printf(TEXT("案件检查   /   %d 项错误"),Graph.Errors.Num()));
    for (const auto& Error : Graph.Errors) Add(2,Label(Error));
    for (const auto& Warning : Graph.Warnings) Add(2,Label(Warning,9));
}
