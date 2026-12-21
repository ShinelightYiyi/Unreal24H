#include "CaseCanvas.h"
#include "DragAndDrop/DecoratedDragDropOp.h"
#include "Rendering/DrawElements.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SLeafWidget.h"

namespace CaseCanvas
{
namespace
{
    constexpr float Width=.268f;
    constexpr float Spacing=(1.f-Width)*.5f;
    constexpr float Pitch=73.f;
    constexpr float Height=58.f;

    class FPaperDrag final : public FDecoratedDragDropOp
    {
    public:
        DRAG_DROP_OPERATOR_TYPE(FPaperDrag,FDecoratedDragDropOp)
        FName Id;
    };

    class SCard final : public SCompoundWidget
    {
    public:
        SLATE_BEGIN_ARGS(SCard) {}
        SLATE_END_ARGS()
        void Construct(const FArguments&,FCard Input)
        {
            Card=MoveTemp(Input);
            SetCursor(EMouseCursor::Hand);
            SetToolTipText(FText::FromString(Card.Hint));
            const auto* White=FCoreStyle::Get().GetBrush("WhiteBrush");
            ChildSlot
            [
                SNew(SBorder).BorderImage(White).Padding(FMargin(3,1,1,1))
                .BorderBackgroundColor_Lambda([this]{
                    FLinearColor Tint=Card.Color;
                    Tint.A=Card.bSelected || IsHovered() ? 1.f : .42f;
                    return Tint;
                })
                [
                    SNew(SBorder).BorderImage(White).Padding(FMargin(9,4)).VAlign(VAlign_Center)
                    .BorderBackgroundColor_Lambda([this]{
                        const float Amount=IsHovered() ? .23f : Card.bSelected ? .14f : .015f;
                        return FMath::Lerp(FLinearColor(.047f,.066f,.092f),Card.Color,Amount);
                    })
                    [
                        SNew(SVerticalBox)
                        +SVerticalBox::Slot().AutoHeight()[
                            SNew(STextBlock).Text(FText::FromString(Card.Title)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
                            .Font(FCoreStyle::GetDefaultFontStyle("Bold",10)).ColorAndOpacity(FLinearColor::White)]
                        +SVerticalBox::Slot().AutoHeight().Padding(0,4,0,0)[
                            SNew(STextBlock).Text(FText::FromString(Card.Detail)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
                            .Font(FCoreStyle::GetDefaultFontStyle("Regular",9)).ColorAndOpacity(Card.Color)]
                    ]
                ]
            ];
        }

        FReply OnMouseButtonDown(const FGeometry&,const FPointerEvent& Mouse) override
        {
            if (Mouse.GetEffectingButton()!=EKeys::LeftMouseButton) return FReply::Unhandled();
            auto Reply=FReply::Handled().CaptureMouse(AsShared());
            if (!Card.DragId.IsNone()) Reply.DetectDrag(AsShared(),EKeys::LeftMouseButton);
            return Reply;
        }
        FReply OnMouseButtonUp(const FGeometry& Geo,const FPointerEvent& Mouse) override
        {
            if (!HasMouseCapture() || Mouse.GetEffectingButton()!=EKeys::LeftMouseButton) return FReply::Unhandled();
            if (Geo.IsUnderLocation(Mouse.GetScreenSpacePosition())) Card.Select();
            return FReply::Handled().ReleaseMouseCapture();
        }
        FReply OnDragDetected(const FGeometry&,const FPointerEvent&) override
        {
            if (Card.DragId.IsNone()) return FReply::Unhandled();
            auto Drag=MakeShared<FPaperDrag>();
            Drag->Id=Card.DragId;
            Drag->CurrentHoverText=FText::FromString(Card.Title+TEXT("   →   入口或人物"));
            Drag->Construct();
            return FReply::Handled().BeginDragDrop(Drag);
        }
        FReply OnDrop(const FGeometry&,const FDragDropEvent& Event) override
        {
            const auto Drag=Event.GetOperationAs<FPaperDrag>();
            if (!Card.Drop || !Drag) return FReply::Unhandled();
            Card.Drop(Drag->Id);
            return FReply::Handled();
        }

    private:
        FCard Card;
    };

    float Center(int32 Index,int32 Count,int32 Rows)
    {
        return .5f*Pitch*(Rows-Count+1)+Pitch*Index;
    }

    class SWires final : public SLeafWidget
    {
    public:
        SLATE_BEGIN_ARGS(SWires) {}
        SLATE_END_ARGS()
        void Construct(const FArguments&,const FLayout& Layout,int32 MaxRows)
        {
            SetVisibility(EVisibility::HitTestInvisible);
            for (int32 I=0;I<3;++I) Counts[I]=Layout.Cards[I].Num();
            Wires=Layout.Wires;
            Rows=MaxRows;
        }
        FVector2D ComputeDesiredSize(float) const override {return FVector2D(1,Rows*Pitch);}
        int32 OnPaint(const FPaintArgs&,const FGeometry& Geo,const FSlateRect&,FSlateWindowElementList& Out,
            int32 Layer,const FWidgetStyle&,bool) const override
        {
            const float Size=Geo.GetLocalSize().X;
            for (const auto& Wire : Wires)
            {
                const auto Type=Wire.Line;
                const int32 Column=Type==ELine::Match || Type==ELine::Support ? 1 : 0;
                const float Gap=Type==ELine::Match ? -6.f : Type==ELine::Support ? 6.f : 0.f;
                const FVector2f Start(Size*(Column*Spacing+Width)-1,Center(Wire.From,Counts[Column],Rows)+Gap);
                const FVector2f End(Size*((Column+1)*Spacing)+1,Center(Wire.To,Counts[Column+1],Rows)+Gap);
                const FVector2f Tangent((End.X-Start.X)*.58f,0);
                FLinearColor Tint=Type==ELine::Match ? Mint : Type==ELine::Support ? Gold : Type==ELine::Requires ? Rose : Blue;
                Tint.A=Wire.bHighlight ? 1.f : .55f;
                FSlateDrawElement::MakeCubicBezierSpline(Out,Layer,Geo.ToPaintGeometry(),Start,Start+Tangent,End-Tangent,End,
                    Wire.bHighlight ? 2.8f : 1.6f,ESlateDrawEffect::None,Tint);
            }
            return Layer;
        }
    private:
        TArray<FWire> Wires;
        int32 Rows=0;
        int32 Counts[3]={};
    };
}

TSharedRef<SWidget> Draw(FLayout Layout)
{
    const int32 Rows=FMath::Max3(Layout.Cards[0].Num(),Layout.Cards[1].Num(),Layout.Cards[2].Num());
    const auto Board=SNew(SConstraintCanvas);
    const auto Lines=SNew(SWires,Layout,Rows);
    for (int32 Column=0;Column<3;++Column)
    {
        const float X=Column*Spacing;
        auto& List=Layout.Cards[Column];
        for (int32 I=0;I<List.Num();++I)
        {
            const float Y=Center(I,List.Num(),Rows)-Height*.5f;
            Board->AddSlot().Anchors(FAnchors(X,0,X+Width,0)).Alignment(FVector2D::ZeroVector)
                .Offset(FMargin(0,Y,0,Height))
                [SNew(SCard,MoveTemp(List[I])).Tag(FName(*FString::Printf(TEXT("Case.%d.%d"),Column,I)))];
        }
    }
    return SNew(SBox).HeightOverride(Rows*Pitch)
        [SNew(SOverlay)+SOverlay::Slot()[Lines]+SOverlay::Slot()[Board]];
}
}
