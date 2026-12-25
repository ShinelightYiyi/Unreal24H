#include "View/ClueBoard.h"
#include "Controller/OfficeController.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Input/DragAndDrop.h"
#include "Rendering/DrawElements.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace ClueBoardUI
{
using FWidget = TSharedRef<SWidget>;
const FLinearColor Ink(.029f,.022f,.016f), Frame(.014f,.010f,.008f), Cork(.034f,.025f,.019f);
const FLinearColor Paper(.807f,.738f,.571f), Cream(.941f,.871f,.708f), Muted(.615f,.525f,.413f);
const FLinearColor Rust(.28f,.035f,.021f), Amber(.863f,.521f,.188f), Shadow(.005f,.003f,.002f,.6f);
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
        .SetNormal(FSlateColorBrush(FLinearColor(.071f,.054f,.041f))).SetHovered(FSlateColorBrush(FLinearColor(.155f,.116f,.088f)))
        .SetPressed(FSlateColorBrush(Ink));
    static const FButtonStyle Primary = FButtonStyle()
        .SetNormal(FSlateColorBrush(Paper)).SetHovered(FSlateColorBrush(Cream)).SetPressed(FSlateColorBrush(Amber));
    return SNew(SButton).ButtonStyle(bPrimary ? &Primary : &Style).ContentPadding(FMargin(14,7))
        .IsFocusable(false).Cursor(EMouseCursor::Hand)
        .OnClicked_Lambda([Action=MoveTemp(Action)] { Action(); return FReply::Handled(); })
        [Label(Caption,14,bPrimary ? Ink : Cream,true)];
}

// These marks are decorative. The paper underneath remains the hit target.
enum class EBoardMark : uint8 { Grain, Portrait, Pin, Thread };
class SBoardMark final : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SBoardMark) {}
    SLATE_END_ARGS()

    void Construct(const FArguments&, EBoardMark InMark)
    {
        Mark = InMark;
        SetVisibility(EVisibility::HitTestInvisible);
    }
    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

    virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out,
        int32 Layer, const FWidgetStyle&, bool) const override
    {
        // Half-height radii adapt to both the portrait and the much smaller pin heads.
        static const FSlateRoundedBoxBrush Round(FLinearColor::White);
        const FVector2f Size(G.GetLocalSize());
        auto Paint = [&](FVector2f At, FVector2f Extent, FLinearColor Color, const FSlateBrush& Brush)
        {
            FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(Extent, FSlateLayoutTransform(At)),
                &Brush, ESlateDrawEffect::None, Color);
        };
        auto Pin = [&](FVector2f Point)
        {
            Paint(Point - FVector2f(5,4), {14,14}, Shadow, Round);
            ++Layer;
            Paint(Point - FVector2f(6,6), {12,12}, FLinearColor(.47f,.043f,.031f), Round);
            ++Layer;
            Paint(Point - FVector2f(3,4), {4,3}, FLinearColor(.9f,.27f,.16f), Round);
        };
        if (Mark == EBoardMark::Grain)
        {
            // A light pegboard pattern only behind the notes.
            for (float Y=24; Y<Size.Y; Y+=44)
                for (float X=24; X<Size.X; X+=44)
                    Paint({X,Y}, {2,2}, Shadow, Solid);
        }
        else if (Mark == EBoardMark::Portrait)
        {
            Paint({0,0}, Size, Ink, Solid);
            ++Layer;
            Paint({19,12}, {32,32}, Muted, Round);
            Paint({9,48}, {52,30}, Muted, Round);
            ++Layer;
            Paint({0,69}, {70,15}, Ink, Solid);
        }
        else if (Mark == EBoardMark::Thread)
        {
            const FVector2f A(Size.X*.34f,-8), B(Size.X*.62f,Size.Y+6);
            FSlateDrawElement::MakeLines(Out, Layer, G.ToPaintGeometry(), TArray<FVector2f>{A,B},
                ESlateDrawEffect::None, FLinearColor(.43f,.037f,.024f), true, 2.5f);
            ++Layer;
            Pin(A);
            Pin(B);
        }
        else Pin({Size.X*.5f,8});
        return Layer;
    }
private:
    EBoardMark Mark = EBoardMark::Pin;
};

FWidget Note(FWidget Content)
{
    return SNew(SOverlay)
        + SOverlay::Slot().Padding(3,5,0,0)[Block(SNullWidget::NullWidget,Shadow,FMargin(0))]
        + SOverlay::Slot().Padding(0,0,3,5)[Content]
        + SOverlay::Slot()[SNew(SBoardMark,EBoardMark::Pin)];
}

// A redraw replaces this object. A drag from an old panel cannot land on the new one.
struct FBoardSelection
{
    TWeakObjectPtr<AOfficeController> Owner;
    FDeskRequest Choice;
    FText Hint;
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
        SLATE_ARGUMENT(TSharedPtr<SWidget>, Attachments)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args, TSharedRef<FBoardSelection> InBoard, FName InId, bool bIsClue, FString InTitle)
    {
        Board = InBoard;
        Id = InId;
        bClue = bIsClue;
        Title = MoveTemp(InTitle);
        SetVisibility(EVisibility::Visible);
        SetCursor(bClue ? EMouseCursor::GrabHand : EMouseCursor::Hand);
        auto Stack = SNew(SVerticalBox);
        Stack->AddSlot().AutoHeight()
        [
            Note(SNew(SBorder).BorderImage(&Solid).Padding(3)
            .BorderBackgroundColor_Lambda([this]() -> FSlateColor
            {
                if (bDragOver) return Amber;
                if (bClue && Board->Choice.Evidence == Id) return Amber;
                if (!bClue && Board->Owner.IsValid() && Board->Owner->SelectedPerson == Id) return Amber;
                return IsHovered() ? Cream : Shadow;
            })
            [Args._Content.Widget])
        ];
        if (Args._Attachments) Stack->AddSlot().FillHeight(1)[Args._Attachments.ToSharedRef()];
        ChildSlot[Stack];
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
        Board->SelectionHint = FText::FromString(Title + TEXT("  ·  选择人物"));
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

FWidget Dossier(TSharedRef<FBoardSelection> Board, FName Id, const FPersonRow& Person)
{
    const auto* PC = Board->Owner.Get();
    const auto& S = PC->Session->Read();
    auto Pins = SNew(SScrollBox).AllowOverscroll(EAllowOverscroll::No);
    bool bHasPins = false;
    for (const FDeskPin& Pin : S.Pins)
    {
        if (Pin.Person != Id) continue;
        const auto* Row = PC->Session->Clue(Pin.Clue);
        if (!Row) continue;
        bHasPins = true;
        const auto Request = PC->Session->MakeRequest("Pin", Id, Pin.Clue);
        static const FButtonStyle Strip = FButtonStyle()
            .SetNormal(FSlateColorBrush(Cream)).SetHovered(FSlateColorBrush(Paper)).SetPressed(FSlateColorBrush(Amber));
        auto Remove = SNew(SButton).ButtonStyle(&Strip).ContentPadding(FMargin(13,10))
            .IsFocusable(false).Cursor(EMouseCursor::Hand).ToolTipText(FText::FromString(Row->Body))
            .OnClicked_Lambda([Board,Request,Id]{ Board->Match(Request,Id); return FReply::Handled(); })
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().FillWidth(1).Padding(0,0,8,0)[Label(Row->Label,14,Ink)]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(TEXT("撤下"),13,Rust,true)]
            ];
        // A selected clue must be assigned to this person even when dropped on an existing slip.
        Remove->SetVisibility(TAttribute<EVisibility>::CreateLambda([Board]
        {
            return Board->Choice.Evidence.IsNone() ? EVisibility::Visible : EVisibility::HitTestInvisible;
        }));
        Pins->AddSlot().Padding(10,0,10,6)[Remove];
    }
    TSharedPtr<SWidget> Attachments;
    if (bHasPins)
    {
        Attachments = SNew(SOverlay)
            + SOverlay::Slot().Padding(0,23,0,0)[Pins]
            + SOverlay::Slot().VAlign(VAlign_Top)
                [SNew(SBox).HeightOverride(23)[SNew(SBoardMark,EBoardMark::Thread)]];
    }

    FString Tags;
    for (int32 I = 0; I < Person.Tags.Num(); ++I)
    {
        if (I) Tags += I % 2 ? TEXT(" · ") : TEXT("\n");
        Tags += Person.Tags[I];
    }
    if (Tags.IsEmpty()) Tags = TEXT("特征待查");
    auto Details = SNew(SScrollBox).AllowOverscroll(EAllowOverscroll::No);
    Details->AddSlot().Padding(0,2,0,7)
    [
        SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1)[Label(Person.Label,20,Ink,true)]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
            [Label(S.Reports.Contains(Id) ? TEXT("已举报") : TEXT(""),12,Rust,true)]
    ];
    Details->AddSlot()[Label(Tags,14,Ink)];
    return SNew(SBoardCard,Board,Id,false,Person.Label).Attachments(Attachments)
    [
        SNew(SBox).HeightOverride(114).ToolTipText(FText::FromString(Person.Profile))
        [
            Block(SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,15,0)
                    [SNew(SBox).WidthOverride(70).HeightOverride(84)[SNew(SBoardMark,EBoardMark::Portrait)]]
                + SHorizontalBox::Slot().FillWidth(1)[Details], Paper,FMargin(15,15,10,12))
        ]
    ];
}

FWidget Evidence(TSharedRef<FBoardSelection> Board, FName Id, const FCaseClueRow& Row, int32 Source, bool bMatched)
{
    auto Heading = SNew(SHorizontalBox);
    // The four-column shelf is inside a scroll box. Measure wrapping during prepass so
    // its uniform grid allocates full rows even before the first paint.
    Heading->AddSlot().FillWidth(1).VAlign(VAlign_Center)
        [SNew(STextBlock).Text(FText::FromString(Row.Label)).ColorAndOpacity(Ink)
            .Font(FCoreStyle::GetDefaultFontStyle("Bold",15)).WrapTextAt(bMatched ? 208.f : 284.f)];
    if (!Row.bNeedsVerification && (bMatched || !Row.bCanPin))
        Heading->AddSlot().AutoWidth().VAlign(VAlign_Center)
            [Label(Row.bCanPin ? TEXT("已匹配过") : TEXT("只读"),12,Rust)];

    auto Content = SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight()[Heading]
        + SVerticalBox::Slot().AutoHeight().Padding(0,9,0,0)
        [SNew(STextBlock).Text(FText::FromString(Row.Body)).ColorAndOpacity(Ink)
            .Font(FCoreStyle::GetDefaultFontStyle("Regular",14)).WrapTextAt(284.f)];
    if (Row.bNeedsVerification)
        Content->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(0,9,0,0)
            [Button(TEXT("去终端核验"),[Board,Id]{ if (auto* PC=Board->Owner.Get()) PC->SelectLead(Id); })];
    auto Slip = Block(Content, Row.bCanPin ? Cream : Paper, FMargin(15,16,15,13));
    Slip->SetToolTipText(FText::FromString(FString::Printf(TEXT("来源 %02d  ·  %s"), Source, *Row.Body)));
    if (!Row.bCanPin) return Note(Block(Slip,Shadow,FMargin(3)));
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
    auto Board = MakeShared<FBoardSelection>();
    Board->Owner = PC;
    const auto Roster = PC->CasePeople();
    auto People = SNew(SHorizontalBox);
    auto Rail = SNew(SScrollBox).Orientation(Orient_Horizontal).AllowOverscroll(EAllowOverscroll::No);
    const bool bScrollable = Roster.Num()>4;
    for (FName Id : Roster)
    {
        const auto* Person = PC->Session->Person(Id);
        if (!Person) continue;
        auto Card = SNew(SBox).WidthOverride(336)[Dossier(Board,Id,*Person)];
        if (!bScrollable) People->AddSlot().AutoWidth().Padding(9,0)[Card];
        else
        {
            Rail->AddSlot().Padding(9,0)[Card];
            if (PC->SelectedPerson==Id) Rail->ScrollDescendantIntoView(Card,false);
        }
    }
    if (bScrollable) People->AddSlot()[Rail];
    if (Roster.IsEmpty())
        People->AddSlot().VAlign(VAlign_Center)[Label(S.CaseScenes.IsEmpty() ?
            TEXT("等待案件通报") : TEXT("暂无人物档案"),18,Paper)];

    auto Shelf = SNew(SScrollBox).AllowOverscroll(EAllowOverscroll::No);
    auto Grid = SNew(SUniformGridPanel).MinDesiredSlotHeight(170).SlotPadding(FMargin(8,0,8,12));
    TArray<FName> Sources;
    int32 Count = 0, Total = 0;
    for (FName Id : S.Evidence)
    {
        if (S.CaseById.FindRef(Id)!=PC->SelectedCase) continue;
        ++Total;
        const auto* Row = PC->Session->Clue(Id);
        if (!Row) continue;
        // Source numbers are secondary details. Keep them stable as notes are pinned and removed.
        const int32 Source = Sources.AddUnique(Row->SourceId)+1;
        if (S.Pins.ContainsByPredicate([Id](const FDeskPin& Pin) { return Pin.Clue == Id; })) continue;
        Grid->AddSlot(Count % 4, Count / 4).VAlign(VAlign_Top)
            [Evidence(Board,Id,*Row,Source,S.MatchedClues.Contains(Id))];
        ++Count;
        if (Row->bCanPin) Board->Hint = FText::FromString(TEXT("拖到人物卡，或依次点选"));
    }
    if (Count)
    {
        if (Count < 4) Grid->AddSlot(3,0)[SNew(SBox)];
        Shelf->AddSlot()[Grid];
    }
    else
    {
        const TCHAR* Missing = PC->IsRoom() ? TEXT("到门口拆开纸袋") : TEXT("到补给架拆开纸袋");
        if (S.bBagOpen) Missing = TEXT("等待新材料");
        Shelf->AddSlot().HAlign(HAlign_Center).Padding(8,30)
            [Label(Total ? TEXT("全部线索已归档") : Missing,16,Muted)];
    }

    auto Footer = SNew(SHorizontalBox);
    Footer->AddSlot().FillWidth(1).VAlign(VAlign_Center).Padding(0,0,16,0)
        [SNew(STextBlock).Text(FText::FromString(PC->Feedback)).ToolTipText(FText::FromString(PC->Feedback))
            .Font(FCoreStyle::GetDefaultFontStyle("Regular",14)).ColorAndOpacity(Muted)
            .OverflowPolicy(ETextOverflowPolicy::Ellipsis)];
    if (!S.ActiveEvent.IsNone())
        Footer->AddSlot().AutoWidth().Padding(0,0,12,0)[Button(TEXT("处理待办"),[PC]{PC->OpenStation(PC->EventStation());})];
    if (!S.bBagOpen)
        Footer->AddSlot().AutoWidth().Padding(0,0,12,0)
            [Button(PC->IsRoom() ? TEXT("门口") : TEXT("补给架"),[PC]{PC->OpenStation(PC->IsRoom() ? EDeskStation::Door : EDeskStation::Supplies);})];
    else if (S.Power.bBlackout)
        Footer->AddSlot().AutoWidth().Padding(0,0,12,0)[Button(TEXT("配电箱"),[PC]{PC->OpenStation(EDeskStation::Power);})];
    else
        Footer->AddSlot().AutoWidth().Padding(0,0,12,0)[Button(TEXT("终端"),[PC]{PC->OpenStation(EDeskStation::Terminal);})];
    Footer->AddSlot().AutoWidth()[Button(TEXT("电话"),[PC]{PC->OpenStation(EDeskStation::Phone);},true)];

    const auto Brief = FText::FromString(S.CaseBriefs.FindRef(PC->SelectedCase));
    return SNew(SBox).WidthOverride(1460).HeightOverride(680)
    [
        Block(SNew(SOverlay)
            + SOverlay::Slot()[SNew(SBoardMark,EBoardMark::Grain)]
            + SOverlay::Slot()
            [
                SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight()
                [
                    SNew(SBox).HeightOverride(64)
                    [
                        Block(SNew(SHorizontalBox)
                            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,24,0)
                                [Label(TEXT("案件板"),21,Cream,true)]
                            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                                [SNew(SBox).WidthOverride(FMath::Min(2,S.CaseScenes.Num())*174.f)[BuildCaseTabs(PC)]]
                            + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(10,0,16,0)
                            [
                                SNew(STextBlock).Text(Brief).ToolTipText(Brief).ColorAndOpacity(Muted)
                                    .Font(FCoreStyle::GetDefaultFontStyle("Regular",13)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
                            ]
                            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                                [Button(TEXT("关闭 ×"),[PC]{PC->Back();})],Frame,FMargin(22,0))
                    ]
                ]
                + SVerticalBox::Slot().AutoHeight().Padding(15,24,15,0).HAlign(bScrollable ? HAlign_Fill : HAlign_Center)
                    [SNew(SBox).HeightOverride(268)[People]]
                + SVerticalBox::Slot().AutoHeight().Padding(25,0)
                [
                    SNew(SBox).HeightOverride(48).VAlign(VAlign_Center)
                    [
                        SNew(SHorizontalBox)
                        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                            [SNew(SBox).WidthOverride(68)[Label(TEXT("线索"),17,Cream,true)]]
                        + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
                        [
                            SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular",14)).ColorAndOpacity(Muted)
                                .OverflowPolicy(ETextOverflowPolicy::Ellipsis)
                                .Text_Lambda([Board]{return Board->Choice.Evidence.IsNone() ? Board->Hint : Board->SelectionHint;})
                        ]
                    ]
                ]
                + SVerticalBox::Slot().FillHeight(1).Padding(15,0,15,8)[Shelf]
                + SVerticalBox::Slot().AutoHeight()
                    [SNew(SBox).HeightOverride(62)[Block(Footer,Frame,FMargin(22,12))]]
            ],Cork,FMargin(0))
    ];
}
