#include "View/ClueBoard.h"
#include "Controller/OfficeController.h"
#include "Brushes/SlateColorBrush.h"
#include "Input/DragAndDrop.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Text/STextBlock.h"

namespace ClueBoardUI
{
using FWidget = TSharedRef<SWidget>;
const FLinearColor Ink(.013f,.029f,.029f), Green(.022f,.12f,.11f), Mint(.33f,.90f,.76f);
const FLinearColor Cork(.069f,.047f,.036f), Paper(.84f,.75f,.57f), Cream(.97f,.9f,.72f);
const FLinearColor Rust(.32f,.062f,.018f), Amber(1.f,.52f,.13f), Shadow(.021f,.015f,.012f);
const FSlateColorBrush Solid(FLinearColor::White);

FWidget Label(const FString& Value, int32 Size, FLinearColor Color, bool bBold = false)
{
    return SNew(STextBlock).Text(FText::FromString(Value)).AutoWrapText(true).ColorAndOpacity(Color)
        .Font(FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size));
}

FWidget Block(FWidget Content, FLinearColor Color, FMargin Padding)
{
    return SNew(SBorder).BorderImage(&Solid).BorderBackgroundColor(Color).Padding(Padding)[Content];
}

FWidget Button(const FString& Caption, TFunction<void()> Action, bool bPrimary = false)
{
    static const FButtonStyle Style = FButtonStyle()
        .SetNormal(FSlateColorBrush(Green)).SetHovered(FSlateColorBrush(FLinearColor(.046f,.23f,.21f)))
        .SetPressed(FSlateColorBrush(Ink));
    static const FButtonStyle Primary = FButtonStyle()
        .SetNormal(FSlateColorBrush(Amber)).SetHovered(FSlateColorBrush(Cream)).SetPressed(FSlateColorBrush(Mint));
    return SNew(SButton).ButtonStyle(bPrimary ? &Primary : &Style).ContentPadding(FMargin(14,7))
        .IsFocusable(false).Cursor(EMouseCursor::Hand)
        .OnClicked_Lambda([Action=MoveTemp(Action)] { Action(); return FReply::Handled(); })
        [Label(Caption,14,bPrimary ? Ink : Cream,true)];
}

// A redraw replaces this object. A drag from an old panel cannot land on the new one.
struct FBoardSelection
{
    TWeakObjectPtr<AOfficeController> Owner;
    FDeskRequest Choice;
    FText Hint = FText::FromString(TEXT("对照标签，把线索拖到人物卡上，或依次点击线索和人物。"));
    FText SelectionHint;

    void Match(FDeskRequest Request, FName Person)
    {
        if (AOfficeController* PC = Owner.Get(); PC && PC->Screen == EDeskStation::Board)
        {
            Choice = {};
            Request.Subject = Person;
            PC->Submit(Request);
        }
    }
};

class FClueDrag final : public FGameDragDropOperation
{
public:
    DRAG_DROP_OPERATOR_TYPE(FClueDrag, FGameDragDropOperation)

    FClueDrag(TSharedPtr<FBoardSelection> InBoard, const FDeskRequest& InRequest,
        const FString& Title, const FPointerEvent& Event)
        : Board(InBoard), Request(InRequest)
    {
        MouseCursor = EMouseCursor::GrabHandClosed;
        Slip = Block(Label(Title,15,Ink,true),Amber,FMargin(16,9));
        Follow(Event);
    }
    virtual TSharedPtr<SWidget> GetDefaultDecorator() const override { return Slip; }
    virtual void OnDragged(const FDragDropEvent& Event) override { Follow(Event); }

    TWeakPtr<FBoardSelection> Board;
    FDeskRequest Request;
private:
    TSharedPtr<SWidget> Slip;
    void Follow(const FPointerEvent& Event)
    {
        const FVector2f Point = Event.GetScreenSpacePosition();
        DecoratorPosition = FVector2D(Point.X + 15, Point.Y + 12);
    }
};

class SBoardCard final : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SBoardCard) {}
        SLATE_DEFAULT_SLOT(FArguments, Content)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args, TSharedRef<FBoardSelection> InBoard, FName InId, bool bIsClue, FString InTitle)
    {
        Board = InBoard;
        Id = InId;
        bClue = bIsClue;
        Title = MoveTemp(InTitle);
        SetVisibility(EVisibility::Visible);
        SetCursor(bClue ? EMouseCursor::GrabHand : EMouseCursor::Hand);
        ChildSlot
        [
            SNew(SBorder).BorderImage(&Solid).Padding(4)
            .BorderBackgroundColor_Lambda([this]() -> FSlateColor
            {
                if (bDragOver) return Mint;
                if (bClue && Board->Choice.Evidence == Id) return Amber;
                return IsHovered() ? (bClue ? Paper : Mint) : Shadow;
            })
            [Args._Content.Widget]
        ];
    }

    virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent& Event) override
    {
        AOfficeController* PC = Board->Owner.Get();
        if (Event.GetEffectingButton() != EKeys::LeftMouseButton || !PC || PC->Screen != EDeskStation::Board)
            return FReply::Unhandled();
        if (!bClue)
        {
            if (!Board->Choice.Evidence.IsNone()) Board->Match(Board->Choice, Id);
            else PC->SelectPerson(Id);
            return FReply::Handled();
        }
        // Keep this run and revision even when the player holds the mouse across a refresh.
        Press = PC->Session->MakeRequest("Pin", NAME_None, Id);
        Board->Choice = Board->Choice.Evidence == Id ? FDeskRequest{} : Press;
        Board->SelectionHint = FText::FromString(TEXT("已选《") + Title + TEXT("》   点击人物匹配，再次点击线索取消。"));
        return FReply::Handled().DetectDrag(SharedThis(this), EKeys::LeftMouseButton);
    }

    virtual FReply OnDragDetected(const FGeometry&, const FPointerEvent& Event) override
    {
        if (!bClue || Press.Evidence.IsNone()) return FReply::Unhandled();
        Board->Choice = {};
        return FReply::Handled().BeginDragDrop(MakeShared<FClueDrag>(Board, Press, Title, Event));
    }

    virtual void OnDragEnter(const FGeometry&, const FDragDropEvent& Event) override
    {
        const auto Drag = Event.GetOperationAs<FClueDrag>();
        bDragOver = !bClue && Drag && Drag->Board.Pin() == Board;
    }
    virtual void OnDragLeave(const FDragDropEvent&) override { bDragOver = false; }
    virtual FReply OnDragOver(const FGeometry&, const FDragDropEvent&) override
    {
        return bDragOver ? FReply::Handled() : FReply::Unhandled();
    }
    virtual FReply OnDrop(const FGeometry&, const FDragDropEvent& Event) override
    {
        bDragOver = false;
        const auto Drag = Event.GetOperationAs<FClueDrag>();
        if (bClue || !Drag || Drag->Board.Pin() != Board) return FReply::Unhandled();
        Board->Match(Drag->Request, Id);
        return FReply::Handled();
    }

private:
    TSharedPtr<FBoardSelection> Board;
    FDeskRequest Press;
    FName Id;
    FString Title;
    bool bClue = false;
    bool bDragOver = false;
};

FWidget Dossier(TSharedRef<FBoardSelection> Board, FName Id, const FPersonRow& Person, int32 Number)
{
    const auto* PC = Board->Owner.Get();
    const auto& S = PC->Session->Read();
    auto Tags = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6,4));
    for (const FString& Tag : Person.Tags)
        Tags->AddSlot()[Block(Label(Tag,13,Cream,true), Green, FMargin(10,4))];
    if (Person.Tags.IsEmpty()) Tags->AddSlot()[Label(TEXT("身份特征待查"),13,Rust)];

    auto Details = SNew(SScrollBox).AllowOverscroll(EAllowOverscroll::No);
    Details->AddSlot().Padding(0,7)[Tags];
    Details->AddSlot()[Label(Person.Profile,14,Ink)];
    auto Pins = SNew(SVerticalBox);
    int32 Count = 0;
    for (const FDeskPin& Pin : S.Pins)
    {
        if (Pin.Person != Id) continue;
        const auto* Row = PC->Session->Clue(Pin.Clue);
        if (!Row) continue;
        ++Count;
        const auto Request = PC->Session->MakeRequest("Pin", Id, Pin.Clue);
        auto Remove = Button(TEXT("撤下     /     ") + Row->Label, [Board, Request, Id]{ Board->Match(Request,Id); });
        Remove->SetToolTipText(FText::FromString(Row->Body));
        // A click anywhere on the card should match a selected clue, never remove an existing one.
        Remove->SetVisibility(TAttribute<EVisibility>::CreateLambda([Board]
        {
            return Board->Choice.Evidence.IsNone() ? EVisibility::Visible : EVisibility::HitTestInvisible;
        }));
        Pins->AddSlot().AutoHeight().Padding(0,0,0,4)[Remove];
    }
    if (!Count) Pins->AddSlot().AutoHeight().Padding(0,8)[Label(TEXT("将相关线索拖到这张人物卡"),14,Green)];
    Details->AddSlot().Padding(0,9,0,5)[Label(FString::Printf(TEXT("已挂线索    %02d"),Count),12,Rust,true)];
    Details->AddSlot()[Pins];
    const FString Stamp = S.Reports.Contains(Id) ? TEXT("已举报") : PC->SelectedPerson == Id ? TEXT("已选中") : TEXT("");
    return SNew(SBoardCard,Board,Id,false,Person.Label)
    [
        Block(SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight()
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,12,0)
                [Label(FString::Printf(TEXT("%02d"), Number),18,Rust,true)]
                + SHorizontalBox::Slot().FillWidth(1)[Label(Person.Label,22,Ink,true)]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(Stamp,13,Rust,true)]
            ]
            + SVerticalBox::Slot().FillHeight(1)[Details],
            Paper,FMargin(16,12))
    ];
}

FWidget Evidence(TSharedRef<FBoardSelection> Board, FName Id, const FCaseClueRow& Row, const FString& Source, bool bMatched)
{
    const FString State = !Row.bCanPin ? TEXT("只读") : bMatched ? TEXT("已匹配过") : TEXT("待比对");
    auto Status=Row.bNeedsVerification ?
        Button(TEXT("去终端核验"),[Board,Id]{if(auto* PC=Board->Owner.Get()) PC->SelectLead(Id);},true) :
        Label(State,12,Rust,true);
    auto Slip = Block(SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight()
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Label(TEXT("来源   /   ") + Source,12,Green,true)]
            + SHorizontalBox::Slot().AutoWidth()[Status]
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(0,6)[Label(Row.Label,17,Ink,true)]
        + SVerticalBox::Slot().AutoHeight()[Label(Row.Body,14,Ink)],
        Row.bCanPin ? Cream : Paper, FMargin(15,12));
    if (!Row.bCanPin) return Block(Slip,Shadow,FMargin(4));
    return SNew(SBoardCard,Board,Id,true,Row.Label)[Slip];
}
}

TSharedRef<SWidget> BuildCaseTabs(AOfficeController* PC)
{
    using namespace ClueBoardUI;
    const auto& S = PC->Session->Read();
    if (S.CaseScenes.IsEmpty()) return SNullWidget::NullWidget;
    auto Tabs = SNew(SScrollBox).Orientation(Orient_Horizontal).AllowOverscroll(EAllowOverscroll::No);
    auto Add = [&](FName Id, const FString& Caption)
    {
        const bool bSelected = PC->SelectedCase==Id;
        auto Tab = Button(Caption,[PC,Id]{ PC->SelectCase(Id); },bSelected);
        Tabs->AddSlot().Padding(0,0,6,0).VAlign(VAlign_Center)[Tab];
        if (bSelected) Tabs->ScrollDescendantIntoView(Tab,false);
    };
    for (FName Id : S.CaseScenes) Add(Id,S.CaseLabels.FindRef(Id));
    return SNew(SBox).HeightOverride(50)[Tabs];
}

TSharedRef<SWidget> BuildClueBoard(AOfficeController* PC)
{
    using namespace ClueBoardUI;
    const auto& S = PC->Session->Read();
    const auto* Data = PC->Session->Settings();
    auto Board = MakeShared<FBoardSelection>();
    Board->Owner = PC;
    const auto Roster = PC->CasePeople();
    auto People = SNew(SHorizontalBox);
    auto Rail = SNew(SScrollBox).Orientation(Orient_Horizontal).AllowOverscroll(EAllowOverscroll::No);
    const bool bScrollable = Roster.Num()>4;
    for (int32 I = 0; I < Roster.Num(); ++I)
    {
        const FName Id = Roster[I];
        const auto* Person = PC->Session->Person(Id);
        if (!Person) continue;
        auto Card = Dossier(Board,Id,*Person,I+1);
        if (!bScrollable) People->AddSlot().FillWidth(1).Padding(6,0)[Card];
        else
        {
            Rail->AddSlot().Padding(6,0)[SNew(SBox).WidthOverride(336)[Card]];
            if (PC->SelectedPerson==Id) Rail->ScrollDescendantIntoView(Card,false);
        }
    }
    if (bScrollable) People->AddSlot()[Rail];
    if (Roster.IsEmpty())
        People->AddSlot().VAlign(VAlign_Center).HAlign(HAlign_Center)[Label(S.CaseScenes.IsEmpty() ?
            TEXT("等待新的案件通报。") : TEXT("暂未收到此案的人物档案。"),18,Paper)];
    auto Brief = SNew(SVerticalBox);
    if (const auto* Message = S.CaseBriefs.Find(PC->SelectedCase); Message && !Message->IsEmpty())
        Brief->AddSlot().AutoHeight().Padding(20,0,20,10)
            [Block(SNew(STextBlock).Text(FText::FromString(*Message)).ToolTipText(FText::FromString(*Message))
                .Font(FCoreStyle::GetDefaultFontStyle("Regular",15)).ColorAndOpacity(Mint)
                .OverflowPolicy(ETextOverflowPolicy::Ellipsis),Ink,FMargin(15,8))];

    auto Shelf = SNew(SScrollBox).AllowOverscroll(EAllowOverscroll::No);
    auto Grid = SNew(SUniformGridPanel).MinDesiredSlotHeight(180).SlotPadding(FMargin(6,0,6,10));
    TArray<FName> Sources;
    int32 Count = 0, Total = 0;
    for (FName Id : S.Evidence)
    {
        if (S.CaseById.FindRef(Id)!=PC->SelectedCase) continue;
        ++Total;
        const auto* Row = PC->Session->Clue(Id);
        if (!Row) continue;
        // Number generated sources in receipt order, including pinned slips. Never print internal keys.
        const auto Source = FString::Printf(TEXT("%02d"),Sources.AddUnique(Row->SourceId)+1);
        if (S.Pins.ContainsByPredicate([Id](const FDeskPin& Pin) { return Pin.Clue == Id; })) continue;
        Grid->AddSlot(Count % 4, Count / 4)[Evidence(Board,Id,*Row,Source,S.MatchedClues.Contains(Id))];
        ++Count;
    }
    if (Count)
    {
        if (Count < 4) Grid->AddSlot(3,0)[SNew(SBox)];
        Shelf->AddSlot()[Grid];
    }
    else
    {
        const TCHAR* FirstClue = PC->IsRoom() ? TEXT("还没有收到线索。先去门口拆开纸袋。") : TEXT("还没有收到线索。先去 6 补给架拆开纸袋。");
        if (S.bBagOpen) FirstClue = S.CaseScenes.IsEmpty() ? TEXT("尚无公开的案件。") : TEXT("尚未收到此案的材料。可去终端核验或搜查。");
        Shelf->AddSlot().Padding(8,30)[Label(!Total ? FirstClue
            : TEXT("线索都已挂上。点击人物卡上的「撤下」可重新整理。"),16,Paper)];
    }

    auto Footer = SNew(SHorizontalBox);
    Footer->AddSlot().FillWidth(1).VAlign(VAlign_Center).Padding(0,0,16,0)
        [SNew(STextBlock).Text(FText::FromString(PC->Feedback)).ToolTipText(FText::FromString(PC->Feedback))
            .Font(FCoreStyle::GetDefaultFontStyle("Regular",15)).ColorAndOpacity(Cream)
            .OverflowPolicy(ETextOverflowPolicy::Ellipsis)];
    if (!S.ActiveEvent.IsNone())
        Footer->AddSlot().AutoWidth().Padding(0,0,12,0)[Button(TEXT("处理待办"),[PC]{PC->OpenStation(PC->EventStation());})];
    if (!S.bBagOpen)
        Footer->AddSlot().AutoWidth().Padding(0,0,12,0)
            [Button(PC->IsRoom() ? TEXT("去门口") : TEXT("去补给架"),[PC]{PC->OpenStation(PC->IsRoom() ? EDeskStation::Door : EDeskStation::Supplies);})];
    else if (S.Power.bBlackout)
        Footer->AddSlot().AutoWidth().Padding(0,0,12,0)[Button(TEXT("去配电箱"),[PC]{PC->OpenStation(EDeskStation::Power);})];
    else
        Footer->AddSlot().AutoWidth().Padding(0,0,12,0)[Button(TEXT("前往终端"),[PC]{PC->OpenStation(EDeskStation::Terminal);})];
    Footer->AddSlot().AutoWidth()[Button(TEXT("电话复核举报   >"),[PC]{PC->OpenStation(EDeskStation::Phone);},true)];

    return SNew(SBox).WidthOverride(1460).HeightOverride(680)
    [
        Block(SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight().Padding(20,0)
            [
                SNew(SBox).HeightOverride(70).VAlign(VAlign_Center)
                [
                    SNew(SHorizontalBox)
                    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,28,0)[Label(TEXT("线索板"),24,Amber,true)]
                    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                        [SNew(SBox).WidthOverride(S.CaseScenes.IsEmpty() ? 0.f : 490.f)[BuildCaseTabs(PC)]]
                    + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
                    [
                        SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular",16)).ColorAndOpacity(Cream)
                        .AutoWrapText(true).Text_Lambda([Board]{return Board->Choice.Evidence.IsNone() ? Board->Hint : Board->SelectionHint;})
                    ]
                    + SHorizontalBox::Slot().AutoWidth()[Button(PC->IsRoom() ? TEXT("返回工作桌") : TEXT("返回房间"),[PC]{PC->Back();})]
                ]
            ]
            + SVerticalBox::Slot().AutoHeight()[Brief]
            + SVerticalBox::Slot().AutoHeight().Padding(14,0)
                [SNew(SBox).HeightOverride(244)[People]]
            + SVerticalBox::Slot().AutoHeight().Padding(20,0)
            [
                SNew(SBox).HeightOverride(60).VAlign(VAlign_Center)
                [
                    SNew(SHorizontalBox)
                    + SHorizontalBox::Slot().AutoWidth().Padding(0,0,25,0)
                    [Label(FString::Printf(TEXT("线索   /   %02d"),Count),17,Amber,true)]
                    + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
                    [Label(S.bShowSanity ?
                        FString::Printf(TEXT("每份线索首次匹配正确，理智 +%d。疑似情报须先核验，滚动查看其余线索。"),Data->MatchSanity) :
                        FString(TEXT("首次匹配正确能帮你冷静下来。疑似情报须先核验，滚动查看其余线索。")),14,Cream)]
                ]
            ]
            + SVerticalBox::Slot().FillHeight(1).Padding(14,0,14,8)[Shelf]
            + SVerticalBox::Slot().AutoHeight()
            [SNew(SBox).HeightOverride(68)[Block(Footer,Ink,FMargin(20,12))]],
            Cork,FMargin(0))
    ];
}
