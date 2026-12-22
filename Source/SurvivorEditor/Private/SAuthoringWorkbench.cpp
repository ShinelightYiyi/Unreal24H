#include "SAuthoringWorkbench.h"
#include "AuthoringSnapshot.h"
#include "Editor.h"
#include "Misc/MessageDialog.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Framework/Application/SlateApplication.h"

namespace
{
    FText Txt(const FString& Text) { return FText::FromString(Text); }
    const FLinearColor Mint(0.32f,0.90f,0.75f);
    const FLinearColor Ink(0.029f,0.042f,0.057f);

    bool Confirm(const FString& Question)
    {
        return FMessageDialog::Open(EAppMsgType::YesNo,Txt(Question)) == EAppReturnType::Yes;
    }

    FString TimeLabel(int32 Hour)
    {
        return Hour < 0 ? TEXT("回访") : FString::Printf(TEXT("%02d:00"),Hour);
    }

    FString EventTime(const FDeskEventRow& Row)
    {
        if (!Row.IsRandom()) return TimeLabel(Row.Hour);
        FString Result=TEXT("随机 · 段");
        for (int32 I=1;I<=4;++I)
            if (Row.Plan.Periods.Contains(I)) Result+=TEXT(" ")+FString::FromInt(I);
        return Result;
    }
}

void SAuthoringWorkbench::Construct(const FArguments& Args)
{
    if (!C.Open(LoadObject<UShiftSettings>(nullptr,FAuthoringController::DefaultPath())))
    {
        ChildSlot[Label(C.Notice)];
        return;
    }
    Panels = SNew(SSplitter).PhysicalSplitterHandleSize(5);
    for (int32 I=0; I<3; ++I)
    {
        Panels->AddSlot().Value(I==0 ? .21f : I==1 ? .43f : .36f).MinSize(160)
        [
            SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
            .BorderBackgroundColor(I==1 ? Ink : FLinearColor(.047f,.060f,.075f)).Padding(12)
            [ SAssignNew(Columns[I],SScrollBox) ]
        ];
    }
    ChildSlot
    [
        SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight().Padding(8,6)[ SAssignNew(Header,SBox) ]
        +SVerticalBox::Slot().FillHeight(1)[ Panels.ToSharedRef() ]
        +SVerticalBox::Slot().AutoHeight().Padding(12,6)
        [
            SNew(STextBlock).AutoWrapText(true)
            .Text_Lambda([this]{return Txt(C.Page==EWorkbenchPage::Case && C.Case.bPlayer ?
                TEXT("玩家所见   /   只读 · 跟随本次试跑已公开的信息。编辑请返回作者视图。") : C.Notice);})
            .ColorAndOpacity_Lambda([this]{return FSlateColor(C.bError ? FLinearColor(1,.45f,.28f) : Mint);})
        ]
    ];
    Refresh();
}

bool SAuthoringWorkbench::CanClose() const
{
    return !C.Data() || !C.Draft.IsDirty() || Confirm(TEXT("关闭会丢弃尚未应用的草稿。确定关闭？"));
}

void SAuthoringWorkbench::Tick(const FGeometry& Geometry, double Time, float Delta)
{
    SCompoundWidget::Tick(Geometry,Time,Delta);
    // Finish pointer clicks and text commits before replacing the visible tree.
    if (!bRefresh || !FSlateApplication::Get().GetPressedMouseButtons().IsEmpty()) return;
    const auto Focus=FSlateApplication::Get().GetKeyboardFocusedWidget();
    if (bTextCommit && Focus && (Focus->GetType()=="SEditableText" || Focus->GetType()=="SMultiLineEditableText")) return;
    Refresh();
}

SAuthoringWorkbench::FWidget SAuthoringWorkbench::Label(const FString& Text, int32 Size, bool bEmphasis)
{
    return SNew(STextBlock).Text(Txt(Text)).AutoWrapText(true)
        .Font(FCoreStyle::GetDefaultFontStyle(bEmphasis ? "Bold" : "Regular",Size))
        .ColorAndOpacity(bEmphasis ? Mint : FLinearColor(.81f,.86f,.92f));
}

SAuthoringWorkbench::FWidget SAuthoringWorkbench::Button(const FString& Text, TFunction<void()> Click, bool bActive, bool bEnabled)
{
    return SNew(SButton).IsEnabled(bEnabled).ContentPadding(FMargin(Text.Len()<=2 ? 3 : 9,6))
        .ButtonColorAndOpacity(bActive ? FLinearColor(.04f,.52f,.43f) : FLinearColor(.35f,.46f,.57f))
        .OnClicked_Lambda([this,Click]{Click(); bTextCommit=false; bRefresh=true; return FReply::Handled();})
        [ SNew(STextBlock).Text(Txt(Text)).AutoWrapText(true).ColorAndOpacity(FLinearColor::White) ];
}

SAuthoringWorkbench::FWidget SAuthoringWorkbench::TextInput(const FString& Value, TFunction<void(FString)> OnCommit, bool bMultiline)
{
    auto Commit = [this,Value,OnCommit](const FText& Text, ETextCommit::Type Reason){
        if (Reason != ETextCommit::OnCleared && Value != Text.ToString())
        {
            OnCommit(Text.ToString());
            bTextCommit=true;
            bRefresh = true;
        }
    };
    if (bMultiline)
        return SNew(SMultiLineEditableTextBox).Text(Txt(Value)).AutoWrapText(true)
            .ModiferKeyForNewLine(EModifierKey::Shift).OnTextCommitted_Lambda(Commit);
    return SNew(SEditableTextBox).Text(Txt(Value)).SelectAllTextWhenFocused(true).OnTextCommitted_Lambda(Commit);
}

FString SAuthoringWorkbench::ReferenceLabel(FName Table,FName Id) const
{
    if (Id.IsNone()) return TEXT("无  /  None");
    const auto& D=*C.Data();
    FString LabelText;
    if (Table=="Items") {if (const auto* Row=D.Item(Id)) LabelText=Row->Label;}
    else if (Table=="Clues") {if (const auto* Row=D.Clue(Id)) LabelText=Row->Label;}
    else if (Table=="Events") {if (const auto* Row=D.Event(Id)) LabelText=Row->Title;}
    else if (Table=="Actions" || Table=="Options")
    {
        const auto* Choice=Table=="Options" ? D.Choice(Id) : nullptr;
        const auto* Action=Table=="Options" ? (Choice ? D.Action(Choice->Action) : nullptr) : D.Action(Id);
        if (Action) LabelText=Action->Label;
    }
    return LabelText.IsEmpty() ? Id.ToString() : LabelText+TEXT("  /  ")+Id.ToString();
}

SAuthoringWorkbench::FWidget SAuthoringWorkbench::Pick(const FString& Value, TArray<FName> Items, TFunction<void(FName)> OnPick, FName Table)
{
    return SNew(SComboButton).ButtonContent()[Label(Value)]
        .OnGetMenuContent_Lambda([this,Items,OnPick,Table]()->FWidget{
            auto Menu = SNew(SScrollBox);
            for (FName Id : Items)
                Menu->AddSlot()[Button(ReferenceLabel(Table,Id),[Id,OnPick]{
                    FSlateApplication::Get().DismissAllMenus();
                    OnPick(Id);
                })];
            return SNew(SBox).MinDesiredWidth(190).MaxDesiredWidth(460).MaxDesiredHeight(260)[ Menu ];
        });
}

void SAuthoringWorkbench::Add(int32 Column,FWidget Widget)
{
    Columns[Column]->AddSlot().Padding(2,3,6,3)[Widget];
}

void SAuthoringWorkbench::Title(int32 Column,const FString& Text)
{
    Add(Column,SNew(SBox).Padding(FMargin(0,6,0,3))[Label(Text,12,true)]);
}

void SAuthoringWorkbench::Show(EWorkbenchPage Page)
{
    const bool bLeavingRoom=C.Page>=EWorkbenchPage::Space && C.Page<=EWorkbenchPage::Cues;
    C.Page = Page;
    CaseInspector=NAME_None;
    // The engine can restore the tab before level editor startup. Read the world on demand.
    if (Page==EWorkbenchPage::Space || Page==EWorkbenchPage::Camera) C.RoomMap.Read();
    if (Page>=EWorkbenchPage::Space && Page<=EWorkbenchPage::Cues)
        C.Message(TEXT("房间排练使用当前房间草稿与已保存的玩法。独立窗口与正式存档隔离。"));
    else if (bLeavingRoom && !C.bError)
        C.Message(TEXT("修改会写入当前草稿，前往「检查与应用」查看差异或保存。"));
    bResetScroll = true;
}

void SAuthoringWorkbench::OpenAsset(FName Kind)
{
    if (GEditor && C.Asset(Kind))
        GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->OpenEditorForAsset(C.Asset(Kind));
}

void SAuthoringWorkbench::Refresh()
{
    bRefresh=false;
    bTextCommit=false;
    for (auto& Column : Columns)
    {
        Column->ClearChildren();
        if (bResetScroll) Column->SetScrollOffset(0);
    }
    bResetScroll=false;
    auto Bar = SNew(SHorizontalBox);
    const bool bDirty = C.Draft.IsDirty();
    Bar->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(4,0,14,0)
        [ SNew(STextBlock).Text(Txt(bDirty ? TEXT("24H   /   草稿 *") : TEXT("24H   /   同步"))).ColorAndOpacity(Mint) ];
    const bool bCasePage=C.Page==EWorkbenchPage::Case;
    const bool bRoomPage=C.Page>=EWorkbenchPage::Space && C.Page<=EWorkbenchPage::Cues;
    if ((bCasePage || bRoomPage)!=bWide)
    {
        bWide=bCasePage || bRoomPage;
        Panels->SlotAt(0).SetSizeValue(bWide?.17f:.21f);
        Panels->SlotAt(1).SetSizeValue(bWide?.57f:.43f);
        Panels->SlotAt(2).SetSizeValue(bWide?.26f:.36f);
    }
    using PageId=EWorkbenchPage;
    const TPair<PageId,const TCHAR*> Pages[] = {
        {PageId::Flow,TEXT("事件流程")},{PageId::Seeds,TEXT("种子调度")},{PageId::CaseSeeds,TEXT("案件种子")},{PageId::Library,TEXT("内容库")},
        {PageId::Case,TEXT("案件关系")},{PageId::Space,TEXT("空间交互")},{PageId::Camera,TEXT("镜头与灯光")},
        {PageId::Cues,TEXT("演绎")},{PageId::Simulate,TEXT("隔离试跑")},{PageId::Review,TEXT("检查与应用")}
    };
    auto Navigation=SNew(SWrapBox).UseAllottedSize(true).PreferredSize(1100).InnerSlotPadding(FVector2D(4,3));
    for (const auto& Entry: Pages)
        Navigation->AddSlot()[Button(Entry.Value,[this,Page=Entry.Key]{Show(Page);},Entry.Key==C.Page)];
    Bar->AddSlot().FillWidth(1).Padding(2,0)[Navigation];
    if (bCasePage && C.Case.bPlayer)
    {
        Bar->AddSlot().AutoWidth()[Button(TEXT("返回作者视图"),[this]{C.Case.bPlayer=false; bResetScroll=true;},true)];
        Header->SetContent(Bar);
        RenderPlayerCase();
        return;
    }
    Bar->AddSlot().AutoWidth().Padding(2,0)[Button(TEXT("撤销"),[this]{C.History(false);},false,C.Draft.CanUndo())];
    Bar->AddSlot().AutoWidth().Padding(2,0)[Button(TEXT("重做"),[this]{C.History(true);},false,C.Draft.CanRedo())];
    if (C.Page==EWorkbenchPage::Seeds || C.Page==EWorkbenchPage::CaseSeeds)
    {
        const auto* Event=C.Data()->Event(C.EventId);
        Bar->AddSlot().AutoWidth()[Button(TEXT("全天试跑   →"),[this]{
            C.bFullDay=true;
            C.ResetTrace();
            Show(EWorkbenchPage::Simulate);
            C.Simulate();
        },false,Event && !Event->IsCallback())];
    }
    else if (bRoomPage)
        Bar->AddSlot().AutoWidth().Padding(2,0)[Button(TEXT("排练房间草稿"),[this]{C.PreviewRoom(false);})];
    else if (bCasePage)
        Bar->AddSlot().AutoWidth().Padding(2,0)[Button(TEXT("练习 · 纸边压痕"),[this]{
            if (C.ExampleEvidence()) { CaseInspector=NAME_None; CaseCategory="Events"; bResetScroll=true; }
        })];
    else if (C.Page==EWorkbenchPage::Flow) Bar->AddSlot().AutoWidth().Padding(2,0)[Button(TEXT("练习 · 改到 05:00"),[this]{C.Example(); bRoot=false; bResetScroll=true;})];
    Header->SetContent(Bar);
    switch(C.Page)
    {
    case EWorkbenchPage::Flow: RenderFlow(); break;
    case EWorkbenchPage::Seeds: RenderSeeds(); break;
    case EWorkbenchPage::CaseSeeds: RenderCaseSeeds(); break;
    case EWorkbenchPage::Library: RenderLibrary(); break;
    case EWorkbenchPage::Case: RenderCase(); break;
    case EWorkbenchPage::Space: RenderSpace(); break;
    case EWorkbenchPage::Camera: RenderCamera(); break;
    case EWorkbenchPage::Cues: RenderCues(); break;
    case EWorkbenchPage::Simulate: RenderSimulation(); break;
    case EWorkbenchPage::Review: RenderReview(); break;
    }
}

void SAuthoringWorkbench::CopyControls(int32 Column, const FString& Caption, TFunction<void(FName)> OnCreate)
{
    const FName Key=C.Page==EWorkbenchPage::Library ? C.LibrarySection :
        C.Page==EWorkbenchPage::Cues ? FName("Cues") :
        C.Page==EWorkbenchPage::Case ? FName(CaseInspector=="Characters" ? "CasePerson" : "CaseClue") : FName(Column==0 ? "Events" : "Options");
    Add(Column,SNew(SEditableTextBox).Text(Txt(PendingIds.FindRef(Key))).HintText(Txt(TEXT("输入新 ID")))
        .OnTextChanged_Lambda([this,Key](const FText& T){PendingIds.Add(Key,T.ToString());}));
    Add(Column,Button(Caption,[this,OnCreate,Key]{
        const auto Value=PendingIds.FindRef(Key);
        if (!C.ValidId(Value)) {C.Message(TEXT("请填写新 ID，最多 64 个字母、数字或下划线。"),true); return;}
        OnCreate(FName(*Value));
        if (!C.bError) PendingIds.Remove(Key);
    }));
}

void SAuthoringWorkbench::References(int32 Column,FName Table,FName Row)
{
    auto Lines = AuthoringSnapshot::References(*C.Data(),Table,Row);
    if (const auto* Room=C.Draft.Room(); Table=="Items" && Room)
    {
        if (Room->BreadItem==Row) Lines.Add(TEXT("空间交互 · 食物模型 / BreadItem"));
        if (Room->WaterItem==Row) Lines.Add(TEXT("空间交互 · 饮水模型 / WaterItem"));
    }
    Title(Column,FString::Printf(TEXT("被引用  /  %d"),Lines.Num()));
    if (Lines.IsEmpty()) Add(Column,Label(TEXT("暂无其他表或全局配置引用。")));
    for (const auto& L : Lines) Add(Column,Label(L));
}

void SAuthoringWorkbench::RenderEventList()
{
    Title(0,TEXT("班次  /  ")+TimeLabel(C.Data()->EndHour));
    auto Keys=C.Data()->Events->GetRowNames();
    Keys.Sort([this](FName A,FName B){
        const auto* L=C.Data()->Event(A);
        const auto* R=C.Data()->Event(B);
        auto Order=[](const FDeskEventRow& E){return E.IsRandom() ? 24 : E.IsCallback() ? 25 : E.Hour;};
        if (Order(*L)!=Order(*R)) return Order(*L)<Order(*R);
        if (L->Priority != R->Priority) return L->Priority > R->Priority;
        if ((L->Chance == 100) != (R->Chance == 100)) return L->Chance != 100;
        return A.LexicalLess(B);
    });
    for (FName Id : Keys)
    {
        const auto* E=C.Data()->Event(Id);
        Add(0,Button(EventTime(*E)+TEXT("   ")+E->Title,[this,Id]{
            C.SelectEvent(Id); bRoot=true;
            Columns[1]->SetScrollOffset(0); Columns[2]->SetScrollOffset(0);
        },C.EventId==Id));
    }
}

void SAuthoringWorkbench::RenderFlow()
{
    RenderEventList();
    Add(0,Button(TEXT("配置调度与任务线  →"),[this]{OpenSeedEvent(C.EventId,bRoot ? NAME_None : C.OptionId);}));
    Add(0,Button(TEXT("查看案件关系  →"),[this]{OpenCase("Events",C.EventId,C.OptionId);}));
    Title(0,TEXT("新增事件"));
    Add(0,Label(TEXT("复制后共享原选项。普通事件初始概率为 0%。")));
    CopyControls(0,TEXT("复制所选事件"),[this](FName Id){if(C.Duplicate(Id,true)) bRoot=true;});
    const auto* D=C.Data();
    const auto* E=D->Event(C.EventId);
    if (!E) return;
    Add(1,SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("NoBorder")).Padding(FMargin(0,6,0,3))
        .ToolTipText(Txt(TEXT("双击查看正式事件表。该窗口不包含当前草稿，请避免同时编辑。")))
        .OnMouseDoubleClick_Lambda([this](const FGeometry&,const FPointerEvent& Mouse){
            if (Mouse.GetEffectingButton()!=EKeys::LeftMouseButton) return FReply::Unhandled();
            OpenAsset("Events");
            return FReply::Handled();
        })[Label(C.EventId.ToString()+TEXT("    /    ")+C.Station(C.EventId),12,true)]);
    const FString Prefix=!E->IsCallback() && !E->Title.Contains(EventTime(*E)) ? EventTime(*E)+TEXT("    ") : FString();
    Add(1,Button(Prefix+E->Title+(E->IsCallback() ? FString() :
        FString::Printf(TEXT("     ·     %d%%"),E->Chance)),[this]{bRoot=true; Columns[2]->SetScrollOffset(0);},bRoot));
    Add(1,Label(E->Message,11));
    if (!E->RequireClue.IsNone()) Add(1,Label(TEXT("需要线索   ")+E->RequireClue.ToString()));
    if (!E->GrantClue.IsNone()) Add(1,Label(TEXT("发放线索   ")+E->GrantClue.ToString()));
    if (!E->TriggerCost.IsZero()) Add(1,Label(FString::Printf(TEXT("触发扣除    饱食 %.1f    水分 %.1f"),
        E->TriggerCost.Satiety,E->TriggerCost.Water),10,true));
    auto ItemLink=[this,D](FName Id,const TCHAR* When){
        if (Id.IsNone()) return;
        const auto* Item=D->Item(Id);
        Add(1,Button(FString::Printf(TEXT("%s   +  %s   /   %s   →"),When,
            Item ? *Item->Label : TEXT("缺失物资"),*Id.ToString()),[this,Id]{
            C.SelectLibrary("Items",Id);
            Show(EWorkbenchPage::Library);
        }));
    };
    ItemLink(E->GrantItem,TEXT("触发入库"));
    if (E->bHoldBrief && E->IsRandom()) Add(1,Label(TEXT("↓  暂扣触发整点的例行材料，下一小时补发"),10,true));
    if (E->bHoldBrief && !E->IsRandom() && E->Hour > 0 && E->Hour <= D->HourlyClues.Num())
    {
        const auto Brief = D->HourlyClues[E->Hour-1];
        if (!Brief.IsNone()) Add(1,Label(TEXT("↓  暂扣  ")+Brief.ToString()+TEXT("    /    补发    ")+TimeLabel(E->Hour+1),10,true));
    }
    if (!E->IsCallback()) Title(1,TEXT("选择分支  /  点击编辑"));
    for (FName Id : E->Choices)
    {
        const auto* O=D->Choice(Id);
        const auto* A=O ? D->Action(O->Action) : nullptr;
        const bool bSelected = !bRoot && Id==C.OptionId;
        FString Caption=Id.ToString();
        if (A) Caption=FString::Printf(TEXT("%s    ·    %d h    /    %s"),*A->Label,A->Hours,*Caption);
        Add(1,Button(Caption,[this,Id]{
            C.SelectEvent(C.EventId,Id); bRoot=false; Columns[2]->SetScrollOffset(0);
        },bSelected));
        if (!O || !A) {Add(1,Label(TEXT("引用缺失，请先检查配置。"))); continue;}
        FString Detail;
        if (A->Memory != EShiftMemory::None) Detail += A->Memory==EShiftMemory::Worker ? TEXT("工人记忆   ") : TEXT("终端熟练工   ");
        if (O->bNeedsPower) Detail+=TEXT("需要供电   ");
        if (A->MinTrust) Detail+=FString::Printf(TEXT("信任 ≥ %d   "),A->MinTrust);
        if (!A->Cost.IsZero()) Detail+=FString::Printf(TEXT("消耗  食 %.1f / 水 %.1f / 信 %d / 智 %d"),A->Cost.Satiety,A->Cost.Water,A->Cost.Trust,A->Cost.Sanity);
        if (!Detail.IsEmpty()) Add(1,Label(Detail,9,true));
        if (!O->Result.IsEmpty() || !O->GrantClue.IsNone())
            Add(1,Label(TEXT("→  ")+O->Result+(O->GrantClue.IsNone() ? FString() : TEXT("   + ")+O->GrantClue.ToString())));
        ItemLink(O->GrantItem,TEXT("成功入库"));
        if (O->bSanityRisk) Add(1,Label(TEXT("失败    ")+O->FailureText));
        if (auto* Follow=D->Event(O->FollowUp))
            Add(1,Button(TEXT("↳    ")+TimeLabel(O->FollowHour)+TEXT("    ")+Follow->Title+TEXT("  /  ")+O->FollowUp.ToString(),
                [this,Key=O->FollowUp]{C.SelectEvent(Key); bRoot=true; bResetScroll=true;}));
    }
    if (!E->IsCallback())
    {
        const int32 Pos=E->Choices.IndexOfByKey(C.OptionId);
        if (Pos>=0 && !bRoot)
            Add(1,SNew(SHorizontalBox)
                +SHorizontalBox::Slot().Padding(2)[Button(TEXT("上移"),[this]{C.Reorder(-1);},false,Pos>0)]
                +SHorizontalBox::Slot().Padding(2)[Button(TEXT("下移"),[this]{C.Reorder(1);},false,Pos+1<E->Choices.Num())]
                +SHorizontalBox::Slot().Padding(2)[Button(TEXT("解除关联"),[this]{C.Unlink();})]);
        TArray<FName> Available=D->Options->GetRowNames();
        Available.RemoveAll([E](FName Id){return E->Choices.Contains(Id);});
        if (!Available.IsEmpty()) Add(1,Pick(TEXT("关联已有选项"),Available,[this](FName Id){C.Link(Id); bRoot=false;},"Options"));
        if(!bRoot || Pos<0)
            CopyControls(1,Pos>=0?TEXT("复制所选分支及行动"):TEXT("添加分支及行动"),[this](FName Id){if (C.Duplicate(Id,false)) bRoot=false;});
    }
    if (bRoot || C.OptionId.IsNone())
    {
        Title(2,TEXT("事件   /   ")+C.EventId.ToString());
        RenderForm(2,"Events",C.EventId);
        References(2,"Events",C.EventId);
        return;
    }
    Title(2,TEXT("选项   /   ")+C.OptionId.ToString());
    Add(2,Label(TEXT("共享选项和行动会影响其他引用。独立修改前请先复制分支。"),9));
    RenderForm(2,"Options",C.OptionId);
    if (auto* O=D->Choice(C.OptionId))
    {
        Title(2,TEXT("关联行动   /   ")+O->Action.ToString());
        RenderForm(2,"Actions",O->Action);
        References(2,"Actions",O->Action);
    }
    References(2,"Options",C.OptionId);
}
