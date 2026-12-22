#include "View/RoomTurnArrow.h"
#include "View/RoomProfile.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SConstraintCanvas.h"

namespace
{
// The button captures a complete press and release. Only its glyph animates.
class SRoomArrowButton final : public SButton
{
public:
    SLATE_BEGIN_ARGS(SRoomArrowButton) {}
        SLATE_EVENT(FSimpleDelegate, OnTurn)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args,const FRoomTurnArrow& InArrow,bool bInRight,bool bInPreview)
    {
        Arrow=InArrow;
        bRight=bInRight;
        bPreview=bInPreview;
        SButton::Construct(SButton::FArguments()
            .ButtonStyle(FCoreStyle::Get(),TEXT("NoBorder"))
            .ContentPadding(0)
            .IsFocusable(false)
            .ClickMethod(EButtonClickMethod::DownAndUp)
            .OnClicked_Lambda([Turn=Args._OnTurn]{
                Turn.ExecuteIfBound();
                return FReply::Handled();
            })
            [SNullWidget::NullWidget]);
        SetTag(TEXT("RoomTurnArrow"));
        SetCursor(EMouseCursor::Hand);
        SetCanTick(true);
    }

    virtual FReply OnMouseMove(const FGeometry& Geometry,const FPointerEvent& Event) override
    {
        // Slate remembers the captor on release. A fast return after dragging out can skip OnMouseEnter.
        if (!IsHovered() && !HasMouseCapture() && !Event.IsTouchEvent() &&
            Geometry.IsUnderLocation(Event.GetScreenSpacePosition()))
            SButton::OnMouseEnter(Geometry,Event);
        return SButton::OnMouseMove(Geometry,Event);
    }

    virtual void Tick(const FGeometry& Geometry,double Now,float Dt) override
    {
        SButton::Tick(Geometry,Now,Dt);
        const float Target=IsHovered() ? 1.f : 0.f;
        if (Hover==Target) return;
        Hover=Arrow.HoverSeconds>0 ? FMath::FInterpConstantTo(Hover,Target,Dt,1.f/Arrow.HoverSeconds) : Target;
        Invalidate(EInvalidateWidgetReason::Paint);
    }

    virtual int32 OnPaint(const FPaintArgs& Args,const FGeometry& G,const FSlateRect& Clip,
        FSlateWindowElementList& Out,int32 Layer,const FWidgetStyle& InWidgetStyle,bool bEnabled) const override
    {
        Layer=SButton::OnPaint(Args,G,Clip,Out,Layer,InWidgetStyle,bEnabled);
        const FVector2f Size(G.GetLocalSize());
        const auto Paint=G.ToPaintGeometry();
        const float T=FMath::SmoothStep(0.f,1.f,Hover);
        FLinearColor Color=FMath::Lerp(Arrow.Tint,Arrow.HoverTint,T);
        Color.A=FMath::Lerp(Arrow.Opacity,Arrow.HoverOpacity,T);
        Color*=InWidgetStyle.GetColorAndOpacityTint();
        if (bPreview)
        {
            const TArray<FVector2f> Border={{0,0},{Size.X,0},Size,{0,Size.Y},{0,0}};
            FSlateDrawElement::MakeLines(Out,++Layer,Paint,Border,ESlateDrawEffect::None,
                FLinearColor(.25f,.86f,.78f,.8f),true,1.f);
        }
        // Draw a narrow chevron with a dark outline so it reads against both the wall and a blackout.
        const float Scale=FMath::Lerp(1.f,Arrow.HoverScale,T)*(IsPressed() ? .93f : 1.f);
        const float Height=FMath::Min3(Size.Y*Arrow.IconHeight/Arrow.HitHeight*Scale,Size.Y*.87f,Size.X*2.65f);
        const float HalfWidth=Height*.135f*(bRight ? 1.f : -1.f);
        const float Stroke=FMath::Max(1.5f,Height*.052f);
        const FVector2f Mid=Size*.5f;
        const TArray<FVector2f> Points={{Mid.X-HalfWidth,Mid.Y-Height*.5f},
            {Mid.X+HalfWidth,Mid.Y},{Mid.X-HalfWidth,Mid.Y+Height*.5f}};
        FSlateDrawElement::MakeLines(Out,++Layer,Paint,Points,ESlateDrawEffect::None,
            FLinearColor(.004f,.013f,.015f,Color.A*.84f),true,Stroke*1.85f);
        FSlateDrawElement::MakeLines(Out,++Layer,Paint,Points,ESlateDrawEffect::None,Color,true,Stroke);
        return Layer;
    }
private:
    FRoomTurnArrow Arrow;
    float Hover=0;
    bool bRight=false;
    bool bPreview=false;
};
}

TSharedRef<SWidget> MakeRoomTurnArrow(const FRoomTurnArrow& Style,FName ViewId,FSimpleDelegate OnTurn,bool bPreview)
{
    const FRoomTurnArrow A=Style.IsValid() ? Style : FRoomTurnArrow{};
    const bool bRight=A.IsRight(ViewId);
    const float X=(bRight ? 100.f-A.EdgeInset-A.HitWidth : A.EdgeInset)*.01f;
    const float H=A.HitHeight*.01f;
    const float Y=FMath::Clamp(A.CenterY*.01f-H*.5f,.12f,.88f-H);
    return SNew(SConstraintCanvas).Visibility(EVisibility::SelfHitTestInvisible)
        +SConstraintCanvas::Slot().Anchors(FAnchors(X,Y,X+A.HitWidth*.01f,Y+H)).Offset(FMargin(0))
            [SNew(SRoomArrowButton,A,bRight,bPreview).OnTurn(OnTurn)];
}
