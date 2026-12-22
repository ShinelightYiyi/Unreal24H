#include "SAuthoringWorkbench.h"
#include "View/RoomTurnArrow.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
// Project only the centers of the actual click volumes. Occlusion is checked in rehearsal.
TSharedRef<SWidget> ArrowGuide(const FRoomCatalog& Map,const URoomProfile& Room,
    const FRoomTransition& View,const FRoomEntry& Entry)
{
    const auto Markers=SNew(SConstraintCanvas).Visibility(EVisibility::HitTestInvisible);
    constexpr float Width=1280,Height=720;
    const float Fov=View.FieldOfView>0 ? View.FieldOfView : Entry.FieldOfView;
    const float Focal=Width*.5f/FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Fov,1.f,179.f)*.5f));
    for (const auto& H:Room.Hotspots)
    {
        if (!H.bEnabled || H.FromZone!=View.CameraId) continue;
        const auto* Box=Map.Volumes.Find(H.ActorId);
        if (!Box) continue;
        const FVector Point=Entry.Rotation.UnrotateVector(Box->Position-Entry.Position);
        if (Point.X<=0) continue;
        const float X=.5f+float(Point.Y/Point.X)*Focal/Width;
        const float Y=.5f-float(Point.Z/Point.X)*Focal/Height;
        if (X<0 || X>1 || Y<0 || Y>1) continue;
        Markers->AddSlot().Anchors(FAnchors(X,Y)).Alignment(FVector2D(.5,0)).AutoSize(true).Offset(FMargin(0,-6,0,0))
            [SNew(SVerticalBox)
                +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
                [SNew(SBox).WidthOverride(12).HeightOverride(12)
                    [SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
                        .BorderBackgroundColor(FLinearColor(.10f,.86f,.69f))]]
                +SVerticalBox::Slot().AutoHeight().Padding(0,5)
                [SNew(STextBlock).Text(FText::FromString(FRoomCatalog::PanelLabel(H.Station)))
                    .Font(FCoreStyle::GetDefaultFontStyle("Regular",17))
                    .ColorAndOpacity(FLinearColor(.70f,.87f,.91f))]];
    }
    return Markers;
}
}

void SAuthoringWorkbench::RenderArrow(const FRoomTransition& View,const FRoomEntry& Entry)
{
    using FArrow=FRoomTurnArrow;
    const FName Id=View.CameraId;
    const auto& Arrow=View.Arrow;
    const auto Other=View.ReturnView;
    auto Change=[this,Id](TFunctionRef<void(FArrow&)> Update){
        C.EditRoom([&](URoomProfile& R){
            for (auto& T:R.Transitions) if (T.CameraId==Id) Update(T.Arrow);
        });
    };
    Title(0,TEXT("预览说明"));
    Add(0,Label(TEXT("悬停查看高亮，点击箭头切换预览。框线标出点击范围，绿色方块标出物件中心。请在排练中检查实际遮挡。")));
    Add(0,Label(TEXT("打开面板、转场和播放演绎时，游戏内的箭头会隐藏。")));
    Title(1,FRoomCatalog::ViewLabel(Id)+TEXT("    →    ")+FRoomCatalog::ViewLabel(Other)+
        (Arrow.IsRight(Id) ? TEXT("    /    右侧箭头") : TEXT("    /    左侧箭头")));
    auto Preview=SNew(SOverlay).Clipping(EWidgetClipping::ClipToBounds);
    Preview->AddSlot()[SNew(SBorder).Padding(0).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
        .BorderBackgroundColor(FLinearColor(.009f,.025f,.039f))
        [ArrowGuide(C.RoomMap,*C.Draft.Room(),View,Entry)]];
    Preview->AddSlot().VAlign(VAlign_Top).HAlign(HAlign_Center).Padding(0,36)
        [SNew(STextBlock).Text(FText::FromString(TEXT("16:9  /  ")+Id.ToString()))
            .Font(FCoreStyle::GetDefaultFontStyle("Bold",19)).ColorAndOpacity(FLinearColor(.32f,.9f,.75f))];
    if (Arrow.IsValid())
        Preview->AddSlot()[MakeRoomTurnArrow(Arrow,Id,FSimpleDelegate::CreateLambda([this,Other]{
            if (URoomProfile::Views().Contains(Other)) C.ViewId=Other;
            bTextCommit=false;
            bRefresh=true;
        }),true)];
    Add(1,SNew(SBox).HeightOverride(350)
        [SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
            [SNew(SBox).WidthOverride(1280).HeightOverride(720)[Preview]]]);
    Title(1,TEXT("方向与点击范围"));
    auto Sides=SNew(SHorizontalBox);
    auto Side=[&](const TCHAR* Name,ERoomArrowSide Value){
        Sides->AddSlot().Padding(1,0)[Button(Name,[Change,Value]{
            Change([Value](FArrow& A){A.Side=Value;});
        },Arrow.Side==Value)];
    };
    Side(TEXT("自动"),ERoomArrowSide::Auto);
    Side(TEXT("左侧"),ERoomArrowSide::Left);
    Side(TEXT("右侧"),ERoomArrowSide::Right);
    Add(1,Sides);
    Add(1,Label(TEXT("自动跟随视角。主桌面在左，门口在右。切换方向只改变箭头位置与朝向，目标视角保持不变。")));
    auto Slide=[&](int32 Col,const TCHAR* Caption,float FArrow::* Field,float Min,float Max){
        Dial(Col,Caption,Arrow.*Field,Min,Max,[Change,Field](float Value){
            Change([Field,Value](FArrow& A){A.*Field=Value;});
        });
    };
    Slide(1,TEXT("距侧边    屏宽 %"),&FArrow::EdgeInset,0,15);
    Slide(1,TEXT("中心距顶部    屏高 %"),&FArrow::CenterY,25,75);
    Slide(1,TEXT("点击宽度    屏宽 %"),&FArrow::HitWidth,3,12);
    Slide(1,TEXT("点击高度    屏高 %"),&FArrow::HitHeight,16,48);
    Add(1,Label(TEXT("上、下各预留屏高的 12%。越界时点击区自动向内移，高度不变。")));

    Title(2,TEXT("图标外观"));
    auto Color=[&](const TCHAR* Caption,FLinearColor FArrow::* Field){
        ColorField(2,Caption,Arrow.*Field,[Change,Field](FLinearColor Value){
            Change([Field,Value](FArrow& A){A.*Field=Value;});
        });
    };
    Color(TEXT("常态颜色"),&FArrow::Tint);
    Slide(2,TEXT("不透明度"),&FArrow::Opacity,.1f,1);
    Slide(2,TEXT("图标高度    屏高 %"),&FArrow::IconHeight,4,18);
    Title(2,TEXT("悬停反馈"));
    Color(TEXT("高亮颜色"),&FArrow::HoverTint);
    Slide(2,TEXT("高亮不透明度"),&FArrow::HoverOpacity,.1f,1);
    Slide(2,TEXT("放大倍率"),&FArrow::HoverScale,1,1.5f);
    Slide(2,TEXT("渐变时间    秒"),&FArrow::HoverSeconds,0,1);
    Add(2,Label(TEXT("图标会缩小以适应点击区。悬停不改变点击范围，也不会自动切换视角。")));
    Add(2,Button(TEXT("还原当前视角箭头"),[Change]{Change([](FArrow& A){A=FArrow{};});}));
}
