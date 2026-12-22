#include "View/PowerPanel.h"
#include "Controller/OfficeController.h"
#include "Brushes/SlateColorBrush.h"
#include "Rendering/DrawElements.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"

namespace PowerUI
{
using Widget = TSharedRef<SWidget>;
const FLinearColor Ink(.009f,.022f,.026f), Steel(.037f,.066f,.072f), Rim(.16f,.21f,.21f);
const FLinearColor Paper(.91f,.82f,.61f), Number(.11f,.075f,.048f), Muted(.53f,.66f,.62f);
const FLinearColor Amber(1.f,.53f,.15f), Mint(.31f,.89f,.74f), Alert(1.f,.3f,.17f);

// Only the visible reading reaches the dial. The circuit's actual state drives the master lamp.
class SVoltmeter : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SVoltmeter) {}
        SLATE_ARGUMENT(float, OffsetSteps)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args) { Offset = Args._OffsetSteps; }
    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(275,100); }

    virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
        FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
    {
        const FVector2f Size(Geometry.GetLocalSize());
        const FVector2f Pivot(Size.X * .5f, Size.Y * .85f);
        auto Mark = [&](float Step, float Radius)
        {
            const float Angle = Step * .28f;
            return Pivot + FVector2f(Size.X * .48f * FMath::Sin(Angle), -Size.Y * .71f * FMath::Cos(Angle)) * Radius;
        };
        auto Stroke = [&](TArray<FVector2f> Points, FLinearColor Color, float Width)
        {
            FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), MoveTemp(Points),
                ESlateDrawEffect::None, Color, true, Width);
        };
        TArray<FVector2f> Scale, SafeBand;
        for (int32 I = -32; I <= 32; ++I)
        {
            Scale.Add(Mark(I / 8.f, 1.f));
            if (FMath::Abs(I) <= 8) SafeBand.Add(Mark(I / 8.f, 1.f));
        }
        Stroke(MoveTemp(Scale), Number, 2);
        Stroke(MoveTemp(SafeBand), FLinearColor(.02f,.35f,.24f), 9);
        ++Layer;
        for (int32 I = -8; I <= 8; ++I)
            Stroke({ Mark(I * .5f, 1.f), Mark(I * .5f, I % 2 ? .92f : .8f) }, Number, I % 2 ? 1.f : 2.f);
        ++Layer;
        Stroke({ Pivot, Mark(FMath::Clamp(Offset, -4.f, 4.f), 1.1f) }, FLinearColor(.68f,.043f,.015f), 3);
        ++Layer;
        Stroke({ Pivot - FVector2f(6,0), Pivot + FVector2f(6,0) }, Ink, 10);
        return Layer;
    }

private:
    float Offset = 0;
};

Widget Label(const FString& Value, int32 Size, FLinearColor Color, bool Bold = false)
{
    return SNew(STextBlock).Text(FText::FromString(Value)).ColorAndOpacity(Color)
        .Font(FCoreStyle::GetDefaultFontStyle(Bold ? "Bold" : "Regular", Size))
        .OverflowPolicy(ETextOverflowPolicy::Ellipsis);
}

Widget Plate(Widget Child, FLinearColor Color, float Inset = 0)
{
    static const FSlateColorBrush Brush(FLinearColor::White);
    return SNew(SBorder).BorderImage(&Brush).BorderBackgroundColor(Color).Padding(FMargin(Inset))[Child];
}

Widget Switch(const FString& Caption, TFunction<void()> Click, FLinearColor Color, int32 Size = 20)
{
    static const FButtonStyle Style = FButtonStyle()
        .SetNormal(FSlateColorBrush(FLinearColor(.85f,.85f,.85f)))
        .SetHovered(FSlateColorBrush(FLinearColor(1.35f,1.35f,1.35f)))
        .SetPressed(FSlateColorBrush(FLinearColor(.56f,.56f,.56f)));
    return SNew(SButton).ButtonStyle(&Style).ButtonColorAndOpacity(Color).ContentPadding(FMargin(0))
        .HAlign(HAlign_Center).VAlign(VAlign_Center).Cursor(EMouseCursor::Hand).IsFocusable(false)
        .OnClicked_Lambda([Click = MoveTemp(Click)] { Click(); return FReply::Handled(); })
        [Label(Caption, Size, Color == Steel ? Paper : Ink, true)];
}

Widget Meter(int32 Line, int32 VisibleVolts, const FPowerRules& Rules, bool Selected)
{
    const float Steps = float(VisibleVolts - Rules.NominalVolts) / Rules.StepVolts;
    auto Row = SNew(SHorizontalBox);
    Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(20,0)
        [Label(FString::Printf(TEXT("L%d"), Line + 1), 19, Number, true)];
    Row->AddSlot().FillWidth(1)[SNew(SVoltmeter).OffsetSteps(Steps)];
    Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(16,0,24,0)
        [Label(FString::Printf(TEXT("%d V"), VisibleVolts), 25, Ink, true)];
    return Plate(Plate(Row, Paper), Selected ? Amber : Steel, 5);
}
}

TSharedRef<SWidget> BuildPowerPanel(AOfficeController* PC)
{
    using namespace PowerUI;
    const FPowerReadout& Power = PC->Session->Read().Power;
    const FPowerRules& Rules = PC->Session->Settings()->Power;
    if (Power.Volts.Num() != 3 || !Rules.IsValid())
        return Switch(TEXT("仪表无信号    /    返回"), [PC] { PC->Back(); }, Steel);
    const FLinearColor Lamp = Power.bBlackout ? Alert : Power.bWarning ? Amber : Mint;
    const TCHAR* Status = Power.bBlackout ? TEXT("已停电    /    恢复平衡以接通电源")
        : Power.bWarning ? TEXT("电压失衡    /    下个整点将停电") : TEXT("供电正常    /    三路平衡");

    auto Header = SNew(SHorizontalBox);
    Header->AddSlot().AutoWidth().VAlign(VAlign_Center)[Label(TEXT("配电箱"), 28, Paper, true)];
    Header->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(24,0)
        [Label(TEXT("AC   /   03"), 15, Muted, true)];
    Header->AddSlot().AutoWidth().Padding(18,8)[SNew(SBox).WidthOverride(6)[Plate(SNullWidget::NullWidget, Lamp)]];
    Header->AddSlot().FillWidth(1).VAlign(VAlign_Center)[Label(Status, 18, Lamp, true)];
    Header->AddSlot().AutoWidth().Padding(0,5)
        [SNew(SBox).WidthOverride(154)[Switch(PC->IsRoom() ? TEXT("关闭仪表") : TEXT("返回房间"), [PC] { PC->Back(); }, Steel, 16)]];

    auto Lines = SNew(SVerticalBox);
    auto Keys = SNew(SVerticalBox);
    auto Meters = SNew(SVerticalBox);
    Lines->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(38)[Label(TEXT("01    选择线路"), 15, Muted, true)]];
    Keys->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(38)
        [Label(FString::Printf(TEXT("02    调压    /    L%d"), PC->SelectedLine + 1), 15, Amber, true)]];
    Meters->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(38)
        [Label(FString::Printf(TEXT("03    电压表        绿区   %d – %d V"),
            Rules.NominalVolts - Rules.StepVolts, Rules.NominalVolts + Rules.StepVolts), 15, Muted, true)]];

    const TCHAR* Names[] = { TEXT("一号线路"), TEXT("二号线路"), TEXT("三号线路") };
    for (int32 I = 0; I < 3; ++I)
    {
        const bool Selected = PC->SelectedLine == I;
        Lines->AddSlot().FillHeight(1).Padding(0,5)
            [Switch(FString::Printf(TEXT("L%d    %s"), I+1, Names[I]), [PC,I] { PC->SelectLine(I); }, Selected ? Amber : Steel)];
        Meters->AddSlot().FillHeight(1).Padding(0,5)[Meter(I, Power.Volts[I], Rules, Selected)];
    }
    Keys->AddSlot().FillHeight(1).Padding(0,5)
        [Switch(FString::Printf(TEXT("升压    +%d V"), Rules.StepVolts), [PC] { PC->AdjustVoltage(true); }, Mint)];
    Keys->AddSlot().FillHeight(1).Padding(0,5)
        [Switch(FString::Printf(TEXT("降压    -%d V"), Rules.StepVolts), [PC] { PC->AdjustVoltage(false); }, Mint)];

    auto Controls = SNew(SHorizontalBox);
    Controls->AddSlot().AutoWidth().Padding(0,0,24,0)[SNew(SBox).WidthOverride(252)[Lines]];
    Controls->AddSlot().AutoWidth().Padding(0,0,24,0)[SNew(SBox).WidthOverride(276)[Keys]];
    Controls->AddSlot().FillWidth(1)[Meters];

    auto Footer = SNew(SHorizontalBox);
    Footer->AddSlot().AutoWidth().VAlign(VAlign_Center)[Label(TEXT("调压不耗时"), 15, Mint, true)];
    Footer->AddSlot().FillWidth(1).VAlign(VAlign_Center).Padding(24,0,0,0)
        [Label(PC->Feedback.IsEmpty() ? FString(TEXT("选中线路，升降电压，让三根指针回到绿区。")) : PC->Feedback, 15, Paper)];
    if (Power.bDistorted)
        Footer->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(16,0,0,0)
            [Label(PC->Session->Read().bShowSanity ? TEXT("理智极低，读数可能失真") :
                TEXT("仪表看起来不太对劲"), 15, Alert, true)];

    auto Panel = SNew(SVerticalBox);
    Panel->AddSlot().AutoHeight().Padding(0,0,0,16)[SNew(SBox).HeightOverride(64)[Header]];
    Panel->AddSlot().FillHeight(1)[Controls];
    Panel->AddSlot().AutoHeight().Padding(0,16,0,0)[SNew(SBox).HeightOverride(52)[Plate(Footer, Steel, 12)]];
    return SNew(SBox).WidthOverride(1180).HeightOverride(600)[Plate(Plate(Panel, Ink, 22), Rim, 2)];
}
