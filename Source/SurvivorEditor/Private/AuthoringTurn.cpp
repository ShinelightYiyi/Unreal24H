#include "SAuthoringWorkbench.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"

namespace
{
bool SameCurve(const FRoomTurnCurve& A,const FRoomTurnCurve& B)
{
    return A.X1==B.X1 && A.Y1==B.Y1 && A.X2==B.X2 && A.Y2==B.Y2;
}

// Both the chart and the direction indicator sample the game's curve. Only release writes to the draft.
class STurnCurve final : public SLeafWidget
{
    struct FPlot
    {
        FVector2f Size,Origin,Span;
        float Side;
        explicit FPlot(const FGeometry& G) : Size(G.GetLocalSize())
        {
            Side=Size.X>=550 ? FMath::Clamp(Size.X*.29f,174.f,228.f) : 0.f;
            Origin={48,Size.Y-38};
            Span={FMath::Max(Size.X-74-Side,1.f),FMath::Max(Size.Y-68,1.f)};
        }
        FVector2f Point(float X,float Y) const {return Origin+FVector2f(X*Span.X,-Y*Span.Y);}
        FVector2f Fraction(const FVector2f& P) const {return (P-Origin)/FVector2f(Span.X,-Span.Y);}
    };
public:
    SLATE_BEGIN_ARGS(STurnCurve) {}
    SLATE_END_ARGS()
    void Construct(const FArguments&,const FRoomTransition& View,float InAngle,TFunction<void(FRoomTurnCurve)> Apply)
    {
        Curve=Original=View.Curve.IsValid() ? View.Curve : FRoomTurnCurve{};
        Seconds=View.BlendSeconds;
        Angle=InAngle;
        Commit=MoveTemp(Apply);
        SetTag("RoomTurnCurve");
        SetCursor(EMouseCursor::Crosshairs);
        SetClipping(EWidgetClipping::ClipToBounds);
        SetCanTick(true);
    }

    FVector2D ComputeDesiredSize(float) const override {return {440,307};}

    void Play(float Rate)
    {
        Time=Seconds>0 ? 0.f : 1.f;
        Speed=Seconds>0 ? Rate/Seconds : 0.f;
        Invalidate(EInvalidateWidgetReason::Paint);
    }

    void Tick(const FGeometry& G,double Now,float Dt) override
    {
        SLeafWidget::Tick(G,Now,Dt);
        if (Speed<=0) return;
        Time=FMath::Min(Time+Dt*Speed,1.f);
        if (Time>=1) Speed=0;
        Invalidate(EInvalidateWidgetReason::Paint);
    }

    FReply OnMouseButtonDown(const FGeometry& G,const FPointerEvent& E) override
    {
        if (E.GetEffectingButton()!=EKeys::LeftMouseButton) return FReply::Unhandled();
        const FPlot Plot(G);
        const FVector2f P(G.AbsoluteToLocal(E.GetScreenSpacePosition()));
        const float A=(P-Plot.Point(Curve.X1,Curve.Y1)).Size();
        const float B=(P-Plot.Point(Curve.X2,Curve.Y2)).Size();
        const auto F=Plot.Fraction(P);
        if (FMath::Min(A,B)<=13)
            Drag=A<=B ? 1 : 2;
        else if (F.X>=0 && F.X<=1 && F.Y>=0 && F.Y<=1)
        {
            Drag=3;
            Time=F.X;
        }
        else return FReply::Unhandled();
        Speed=0;
        Invalidate(EInvalidateWidgetReason::Paint);
        return FReply::Handled().CaptureMouse(AsShared());
    }

    FReply OnMouseMove(const FGeometry& G,const FPointerEvent& E) override
    {
        if (!Drag) return FReply::Unhandled();
        const auto P=FPlot(G).Fraction(FVector2f(G.AbsoluteToLocal(E.GetScreenSpacePosition())));
        if (Drag==1)
        {
            Curve.X1=FMath::Clamp(P.X,0.f,Curve.X2);
            Curve.Y1=FMath::Clamp(P.Y,0.f,Curve.Y2);
        }
        if (Drag==2)
        {
            Curve.X2=FMath::Clamp(P.X,Curve.X1,1.f);
            Curve.Y2=FMath::Clamp(P.Y,Curve.Y1,1.f);
        }
        if (Drag==3) Time=FMath::Clamp(P.X,0.f,1.f);
        Invalidate(EInvalidateWidgetReason::Paint);
        return FReply::Handled();
    }

    FReply OnMouseButtonUp(const FGeometry&,const FPointerEvent& E) override
    {
        if (!Drag || E.GetEffectingButton()!=EKeys::LeftMouseButton) return FReply::Unhandled();
        Drag=0;
        if (!SameCurve(Original,Curve))
        {
            Original=Curve;
            Commit(Curve);
        }
        Invalidate(EInvalidateWidgetReason::Paint);
        return FReply::Handled().ReleaseMouseCapture();
    }

    void OnMouseCaptureLost(const FCaptureLostEvent& E) override
    {
        SLeafWidget::OnMouseCaptureLost(E);
        Curve=Original;
        Drag=0;
        Invalidate(EInvalidateWidgetReason::Paint);
    }

    int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& Out,
        int32 Layer,const FWidgetStyle&,bool) const override
    {
        const FPlot Plot(G);
        const FLinearColor Ink(.009f,.025f,.039f),Grid(.052f,.107f,.14f),Pale(.57f,.72f,.78f);
        const FLinearColor Jade(.16f,.92f,.72f),Gold(1,.56f,.13f),Steel(.15f,.42f,.51f);
        const auto Paint=G.ToPaintGeometry();
        constexpr auto Effects=ESlateDrawEffect::None;
        auto Line=[&](TArray<FVector2f> Points,FLinearColor Color,float W=1.f){
            FSlateDrawElement::MakeLines(Out,Layer,Paint,MoveTemp(Points),Effects,Color,true,W);
        };
        auto Box=[&](FVector2f At,FVector2f Size,FLinearColor Color){
            FSlateDrawElement::MakeBox(Out,Layer,G.ToPaintGeometry(Size,FSlateLayoutTransform(At)),
                FCoreStyle::Get().GetBrush("WhiteBrush"),Effects,Color);
        };
        auto Text=[&](FVector2f At,const FString& Caption,FLinearColor Color){
            FSlateDrawElement::MakeText(Out,Layer,G.ToPaintGeometry(FVector2f(190,20),FSlateLayoutTransform(At)),
                Caption,FCoreStyle::GetDefaultFontStyle("Regular",10),Effects,Color);
        };
        Box({0,0},Plot.Size,Ink);
        ++Layer;
        for (int32 I=0;I<=4;++I)
        {
            const float T=I*.25f;
            Line({Plot.Point(0,T),Plot.Point(1,T)},Grid);
            Line({Plot.Point(T,0),Plot.Point(T,1)},Grid);
            const auto Label=FString::Printf(TEXT("%d%%"),I*25);
            Text(Plot.Point(0,T)+FVector2f(-39,-8),Label,Pale);
            Text(Plot.Point(T,0)+FVector2f(-12,10),Label,Pale);
        }
        TArray<FVector2f> Path;
        for (int32 I=0;I<=100;++I) Path.Add(Plot.Point(I*.01f,Curve.Evaluate(I*.01f)));
        Line(MoveTemp(Path),Jade,2.5f);
        const FVector2f A=Plot.Point(Curve.X1,Curve.Y1),B=Plot.Point(Curve.X2,Curve.Y2);
        Line({Plot.Point(0,0),A},Steel,2.f);
        Line({Plot.Point(1,1),B},Steel,2.f);
        ++Layer;
        auto Handle=[&](FVector2f At,int32 Index){
            Box(At-FVector2f(7,7),{14,14},Drag==Index ? Gold : Jade);
            Box(At-FVector2f(4,4),{8,8},Ink);
        };
        Handle(A,1);
        Handle(B,2);
        const float Progress=Seconds>0 ? Curve.Evaluate(Time) : 1.f;
        const FVector2f Dot=Plot.Point(Time,Progress);
        Line({Plot.Point(0,Progress),Dot,Plot.Point(Time,0)},Gold,1.5f);
        Box(Dot-FVector2f(4,4),{8,8},Gold);
        if (Plot.Side>0)
        {
            const FVector2f Center(Plot.Size.X-.5f*Plot.Side,Plot.Size.Y*.5f-9);
            const float Radius=Plot.Side*.35f;
            auto Tip=[&](float Degrees,float RadiusScale){
                const float R=FMath::DegreesToRadians(Degrees);
                return Center+FVector2f(FMath::Sin(R),-FMath::Cos(R))*Radius*RadiusScale;
            };
            TArray<FVector2f> Ring,Arc;
            for (int32 I=0;I<=72;++I)
            {
                Ring.Add(Tip(5.f*I,1));
                Arc.Add(Tip(Angle*I/72.f,1));
            }
            Line(MoveTemp(Ring),Grid,2.f);
            Line(MoveTemp(Arc),Steel,3.f);
            Line({Tip(0,.12f),Tip(0,1)},Pale);
            Line({Tip(Angle,.12f),Tip(Angle,1)},Jade,2);
            const float Now=Angle*Progress;
            Line({Tip(Now-13,.61f),Tip(Now,.9f),Tip(Now+13,.61f)},Gold,3.f);
            Line({Center,Tip(Now,.9f)},Gold,3.f);
            Text(Center-FVector2f(13,Radius+28),TEXT("起点"),Pale);
            Text(Center+FVector2f(-14,Radius+10),TEXT("终点"),Jade);
            Text({Center.X-54,Plot.Size.Y-32},FString::Printf(TEXT("%.3f s    /    %.0f°"),Time*Seconds,FMath::Abs(Now)),Gold);
        }
        return Layer;
    }
private:
    FRoomTurnCurve Original,Curve;
    TFunction<void(FRoomTurnCurve)> Commit;
    float Seconds=0,Angle=0,Time=.5f,Speed=0;
    int32 Drag=0;
};
}

void SAuthoringWorkbench::RenderTurn(const FRoomTransition& View,const FRoomEntry& Entry)
{
    const auto* Start=C.Draft.Room()->FindView(View.ReturnView);
    const auto* From=C.RoomMap.Cameras.Find(View.ReturnView);
    if (!Start || !From || View.ReturnView==View.CameraId)
    {
        Add(1,Label(TEXT("缺少起始机位，请在「机位与转场」检查转向目标。")));
        return;
    }
    const bool bRight=Start->Arrow.IsRight(View.ReturnView);
    const float Angle=FRoomTransition::SignedTurnDegrees(float(From->Rotation.Yaw),float(Entry.Rotation.Yaw),bRight);
    auto Change=[this,Id=View.CameraId](TFunctionRef<void(FRoomTransition&)> Update){
        C.EditRoom([&](URoomProfile& Room){for (auto& T:Room.Transitions) if (T.CameraId==Id) Update(T);});
    };
    auto Slide=[&](int32 Column,const TCHAR* Caption,float FRoomTransition::* Field,float Max=3){
        Dial(Column,Caption,View.*Field,0,Max,[Change,Field](float Value){Change([&](auto& T){T.*Field=Value;});});
    };
    auto SetCurve=[this,Change](const FRoomTurnCurve& Curve){
        if (Curve.IsValid()) Change([&](auto& T){T.Curve=Curve;});
        else C.Message(TEXT("起步控制点的时间和进度均不能超过收尾控制点。"),true);
        bTextCommit=false;
        bRefresh=true;
    };

    Title(1,FRoomCatalog::ViewLabel(View.ReturnView)+TEXT("    →    ")+FRoomCatalog::ViewLabel(View.CameraId)+
        FString::Printf(TEXT("    /    %s  %.0f°"),bRight ? TEXT("向右转") : TEXT("向左转"),FMath::Abs(Angle)));
    Slide(1,TEXT("转头时长    秒"),&FRoomTransition::BlendSeconds);
    auto Graph=SNew(STurnCurve,View,Angle,SetCurve);
    auto Controls=SNew(SHorizontalBox);
    auto Play=[&](const TCHAR* Name,float Rate){
        Controls->AddSlot().AutoWidth().Padding(0,0,5,0)
            [SNew(SButton).ContentPadding(FMargin(12,6)).IsEnabled(View.BlendSeconds>0)
                .OnClicked_Lambda([Graph,Rate]{Graph->Play(Rate);return FReply::Handled();})[Label(Name)]];
    };
    Play(TEXT("播放预览"),1.f);
    Play(TEXT("慢放 × 0.25"),.25f);
    Controls->AddSlot().VAlign(VAlign_Center).Padding(8,0)[Label(View.BlendSeconds>0 ?
        FString::Printf(TEXT("平均角速度  %.1f°/秒"),FMath::Abs(Angle)/View.BlendSeconds) :
        FString(TEXT("即时切换，曲线暂不生效")),10,true)];
    Add(1,Controls);
    Add(1,Graph);
    Add(1,Label(TEXT("横轴为时间，纵轴为转头进度。拖动绿色方块改变曲线，点击或拖动背景查看对应朝向。")));

    using Preset=ERoomTurnPreset;
    auto Choices=SNew(SHorizontalBox);
    bool bCustom=true;
    auto AddCurve=[&](const TCHAR* Name,Preset Kind){
        const auto Curve=FRoomTurnCurve::Preset(Kind);
        const bool bSelected=SameCurve(View.Curve,Curve);
        if (bSelected) bCustom=false;
        Choices->AddSlot().Padding(1)[Button(Name,[SetCurve,Curve]{SetCurve(Curve);},bSelected)];
    };
    AddCurve(TEXT("匀速"),Preset::Linear);
    AddCurve(TEXT("平滑"),Preset::Smooth);
    AddCurve(TEXT("先快后慢"),Preset::EaseOut);
    AddCurve(TEXT("先慢后快"),Preset::EaseIn);
    Title(1,bCustom ? TEXT("转头曲线    /    自定义") : TEXT("转头曲线"));
    Add(1,Choices);
    auto Point=[&](const TCHAR* Caption,float FRoomTurnCurve::* Field){
        Dial(1,Caption,FMath::RoundToFloat(View.Curve.*Field*10000.f)/100.f,0.f,100.f,
            [SetCurve,Curve=View.Curve,Field](float Value) mutable{
                Curve.*Field=Value*.01f;
                SetCurve(Curve);
            });
    };
    Point(TEXT("起步    时间 X1    %"),&FRoomTurnCurve::X1);
    Point(TEXT("起步    进度 Y1    %"),&FRoomTurnCurve::Y1);
    Point(TEXT("收尾    时间 X2    %"),&FRoomTurnCurve::X2);
    Point(TEXT("收尾    进度 Y2    %"),&FRoomTurnCurve::Y2);

    Title(2,TEXT("切换预设"));
    auto Style=[&](const TCHAR* Name,float Seconds,float Fade,float Hold){
        return Button(Name,[Change,Seconds,Fade,Hold]{
            Change([=](auto& T){
                T.BlendSeconds=Seconds;
                T.Curve=FRoomTurnCurve{};
                T.FadeSeconds=Fade;
                T.FadeOpacity=Fade>0 ? .85f : 0.f;
                T.HoldSeconds=Hold;
            });
        });
    };
    Add(2,SNew(SHorizontalBox)
        +SHorizontalBox::Slot().Padding(1)[Style(TEXT("平滑转头"),FRoomTransition{}.BlendSeconds,0,0)]
        +SHorizontalBox::Slot().Padding(1)[Style(TEXT("硬切"),0,0,0)]);
    Add(2,SNew(SHorizontalBox)
        +SHorizontalBox::Slot().Padding(1)[Style(TEXT("淡入"),0,.16f,0)]
        +SHorizontalBox::Slot().Padding(1)[Style(TEXT("暗场切换"),.36f,.4f,.05f)]);
    Add(2,Label(TEXT("预设一起重置时长、曲线、黑场和停顿。改动只影响进入所选视角的转场。")));
    Title(2,TEXT("附加效果"));
    Slide(2,TEXT("黑场淡入    秒"),&FRoomTransition::FadeSeconds);
    Slide(2,TEXT("初始黑场强度"),&FRoomTransition::FadeOpacity,1);
    Slide(2,TEXT("额外停顿    秒"),&FRoomTransition::HoldSeconds);
    Title(2,TEXT("输入锁定时间"));
    Timeline(2,{{TEXT("转头与淡入并行"),FMath::Max(View.BlendSeconds,View.FadeOpacity>0 ? View.FadeSeconds : 0.f)},
        {TEXT("停顿"),View.HoldSeconds}});
    Add(2,Label(TEXT("转头时长越短，速度越快。0 秒为即时切换。黑场时长和强度都大于 0 时才会淡入。")));
    Title(2,TEXT("预览说明"));
    Add(2,Label(TEXT("橙色标记同步显示转头进度和朝向。转向由起始视角的箭头决定。实景、黑场和停顿请在排练中检查。")));
}
