#include "SAuthoringWorkbench.h"
#include "Algo/AllOf.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Colors/SColorBlock.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/SOverlay.h"

void SAuthoringWorkbench::Dial(int32 Column,const FString& Caption,float Value,float Min,float Max,TFunction<void(float)> Commit,FName InputTag)
{
    auto Current=MakeShared<float>(Value);
    auto Dragging=MakeShared<bool>(false);
    auto Readout=[](float V){
        // Show the slider's hundredths without float noise, preserving finer typed values.
        const double Rounded=FMath::RoundToDouble(double(V)*100.)/100.;
        return FText::FromString(FString::SanitizeFloat(float(Rounded)==V ? Rounded : double(V)));
    };
    auto Apply=[this,Commit,Min,Max,Value](float V){
        if (!FMath::IsFinite(V) || V<Min || V>Max)
        {
            C.Message(FString::Printf(TEXT("请填写 %.2f 到 %.2f 范围内的数值。"),Min,Max),true);
        }
        else if (V!=Value) Commit(V);
        bRefresh=true;
    };
    auto Field=SNew(SEditableTextBox).Tag(InputTag).Text(Readout(Value)).SelectAllTextWhenFocused(true)
        .OnTextCommitted_Lambda([this,Apply,Value](const FText& Entered,ETextCommit::Type Why){
            if (Why==ETextCommit::OnCleared) return;
            float V;
            const FString Text=Entered.ToString().TrimStartAndEnd();
            if (!Text.IsNumeric() || !LexTryParseString(V,*Text))
            {
                C.Message(TEXT("请输入有效数字。"),true);
                bRefresh=true;
            }
            else if (V!=Value) Apply(V);
            bTextCommit=true;
        });
    auto Bar=SNew(SSlider).MinValue(Min).MaxValue(Max).Value(Value).StepSize(.01f)
        .SliderHandleColor(FLinearColor(.15f,.85f,.68f))
        .OnMouseCaptureBegin_Lambda([Dragging]{*Dragging=true;})
        .OnValueChanged_Lambda([Apply,Dragging,Current,Field,Readout](float V){
            *Current=FMath::RoundToFloat(V*100)/100.f;
            Field->SetText(Readout(*Current));
            if (!*Dragging) Apply(*Current);
        }).OnMouseCaptureEnd_Lambda([Apply,Dragging,Current]{
            *Dragging=false;
            Apply(*Current);
        });
    auto Row=SNew(SHorizontalBox);
    if (Column!=1) Add(Column,Label(Caption));
    else Row->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(154)[Label(Caption)]];
    Row->AddSlot().Padding(2,0,10,0).VAlign(VAlign_Center)[Bar];
    Row->AddSlot().AutoWidth()[SNew(SBox).WidthOverride(78)[Field]];
    Add(Column,Row);
}

void SAuthoringWorkbench::Timeline(int32 Column,const TArray<TPair<FString,float>>& Parts,float Marker)
{
    const FLinearColor Colors[]={FLinearColor(.05f,.54f,.46f),FLinearColor(.19f,.44f,.8f),FLinearColor(.82f,.47f,.15f)};
    auto Bar=SNew(SHorizontalBox);
    float Length=0;
    FString Caption;
    int32 Index=0;
    for (const auto& Pair : Parts)
    {
        const auto& Color=Colors[(Index++)%UE_ARRAY_COUNT(Colors)];
        if (Pair.Value>0) Bar->AddSlot().FillWidth(Pair.Value).Padding(0,0,2,0)
            [SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Color)];
        Length+=Pair.Value;
        Caption+=FString::Printf(TEXT("%s  %.2f      "),*Pair.Key,Pair.Value);
    }
    auto Track=SNew(SOverlay)+SOverlay::Slot()[Bar];
    if (Marker>0 && Marker<Length)
        Track->AddSlot()[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().FillWidth(Marker)[SNew(SBox)]
            +SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(3)
                [SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))]]
            +SHorizontalBox::Slot().FillWidth(Length-Marker)[SNew(SBox)]];
    Add(Column,SNew(SBox).HeightOverride(10)[Track]);
    Add(Column,Label(Caption+FString::Printf(TEXT("共 %.2f 秒"),Length),10,true));
}

void SAuthoringWorkbench::ColorField(int32 Column,const TCHAR* Caption,FLinearColor Color,TFunction<void(FLinearColor)> Commit)
{
    Add(Column,SNew(SHorizontalBox)
        +SHorizontalBox::Slot().VAlign(VAlign_Center)[Label(Caption)]
        +SHorizontalBox::Slot().AutoWidth().Padding(4,0)[SNew(SColorBlock).Color(Color).Size(FVector2D(32,22))]
        +SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(92)[TextInput(Color.ToFColorSRGB().ToHex().Left(6),
            [this,Commit](FString Hex){
                Hex.RemoveFromStart(TEXT("#"));
                if (Hex.Len()!=6 || !Algo::AllOf(Hex,[](TCHAR Ch){return FChar::IsHexDigit(Ch);}))
                    C.Message(TEXT("颜色使用六位 RGB 十六进制，例如 FF5030。"),true);
                else Commit(FLinearColor::FromSRGBColor(FColor::FromHex(Hex)));
            })]]);
}

void SAuthoringWorkbench::RenderCamera()
{
    const auto& Room=*C.Draft.Room();
    const FName Id=C.ViewId;
    const auto* V=Room.FindView(Id);
    const auto* Entry=C.RoomMap.Cameras.Find(Id);
    Title(0,CameraTab==ECameraTab::Turn ? TEXT("进入的视角") : TEXT("当前视角"));
    for (FName View : URoomProfile::Views())
    {
        Add(0,Button(FRoomCatalog::ViewLabel(View)+TEXT("    /    ")+View.ToString(),
            [this,View]{C.ViewId=View;},Id==View));
    }
    Title(0,TEXT("调整内容"));
    auto Tab=[this](const TCHAR* Name,ECameraTab Value){
        Add(0,Button(Name,[this,Value]{CameraTab=Value; bResetScroll=true;},CameraTab==Value));
    };
    Tab(TEXT("边缘箭头"),ECameraTab::Arrow);
    Tab(TEXT("转头手感"),ECameraTab::Turn);
    Tab(TEXT("机位与转场"),ECameraTab::Camera);
    Add(0,Label(TEXT("箭头控制离开时的方向。转头时长和曲线按进入的视角设置。照明由两个视角共用。")));
    Title(0,TEXT("现场排练"));
    Add(0,Label(TEXT("点「排练房间草稿」，从另一侧转入所选视角。排练使用已保存的玩法，退出后丢弃进度。")));
    if (!V || !Entry) {Add(1,Label(TEXT("缺少机位，请检查关卡和房间配置。"))); return;}
    if (CameraTab==ECameraTab::Arrow) {RenderArrow(*V,*Entry); return;}
    if (CameraTab==ECameraTab::Turn) {RenderTurn(*V,*Entry); return;}
    auto Change=[this,Id](TFunctionRef<void(FRoomTransition&)> Update){
        C.EditRoom([&](URoomProfile& R){for(auto& T:R.Transitions) if(T.CameraId==Id) Update(T);});
    };
    Title(1,TEXT("机位与视野    /    ")+FRoomCatalog::ViewLabel(Id));
    RoomDiagram(1,true);
    LocateRoom(1,*Entry);
    const float FOV=V->FieldOfView ? V->FieldOfView : Entry->FieldOfView;
    Dial(1,V->FieldOfView ? TEXT("视野角  °") : TEXT("视野角  °   ·   关卡"),FOV,20,150,
        [Change](float Value){Change([Value](auto& T){T.FieldOfView=Value;});});
    Add(1,Button(TEXT("沿用关卡视野"),[Change]{Change([](auto& T){T.FieldOfView=0;});},!V->FieldOfView));
    const FName Other=Id=="Desk" ? FName("Door") : FName("Desk");
    if (V->ReturnView!=Other)
        Add(1,Button(TEXT("修复转向目标    →    ")+FRoomCatalog::ViewLabel(Other),
            [Change,Other]{Change([Other](auto& T){T.ReturnView=Other;});}));

    Title(1,TEXT("整点转场    /    所有机位共用"));
    const float ShowTime=Room.FadeOut+Room.BlackHold;
    const float SoundTime=ShowTime+Room.EventSoundDelay;
    Timeline(1,{{TEXT("淡出"),Room.FadeOut},{TEXT("纯黑"),Room.BlackHold},
        {TEXT("时间"),Room.HourDisplaySeconds},{TEXT("淡入"),Room.FadeIn}},SoundTime);
    Add(1,Label(FString::Printf(TEXT("%.2f 秒显示新时间。若有新事件，%.2f 秒响起提示音（白线）。"),ShowTime,SoundTime)));
    auto Hour=[&](const TCHAR* Caption,float URoomProfile::* Field){
        Dial(1,Caption,Room.*Field,0,3,[this,Field](float V2){C.EditRoom([&](auto& R){R.*Field=V2;});});
    };
    Hour(TEXT("淡出  秒"),&URoomProfile::FadeOut);
    Hour(TEXT("纯黑等待  秒"),&URoomProfile::BlackHold);
    Dial(1,TEXT("时间显示  秒"),Room.HourDisplaySeconds,.25f,5.f,[this](float Seconds){
        C.EditRoom([&](URoomProfile& R){
            R.HourDisplaySeconds=Seconds;
            R.EventSoundDelay=FMath::Min(R.EventSoundDelay,R.MaxEventSoundDelay());
        });
    },"HourDisplaySeconds");
    Dial(1,TEXT("出字后音效延迟  秒"),Room.EventSoundDelay,.1f,Room.MaxEventSoundDelay(),[this](float Seconds){
        C.EditRoom([&](URoomProfile& R){R.EventSoundDelay=Seconds;});
    },"EventSoundDelay");
    Hour(TEXT("淡入  秒"),&URoomProfile::FadeIn);
    Add(1,Label(TEXT("缩短时间显示时，提示音会按需提前，至少留出 0.05 秒再淡入。音源在 BP_OfficeMode 的 HourCue 设置。")));
    Title(2,TEXT("照明    /    全室"));
    auto Light=[&](const TCHAR* Caption,float FRoomLighting::* Field,float Min,float Max){
        Dial(2,Caption,Room.Lighting.*Field,Min,Max,[this,Field](float Value){C.EditRoom([&](auto& R){R.Lighting.*Field=Value;});});
    };
    auto Tint=[&](const TCHAR* Caption,FLinearColor FRoomLighting::* Field){
        ColorField(2,Caption,Room.Lighting.*Field,[this,Field](FLinearColor Color){
            C.EditRoom([&](auto& R){R.Lighting.*Field=Color;});
        });
    };
    Add(2,SNew(SHorizontalBox)
        +SHorizontalBox::Slot()[Button(TEXT("白盒默认"),[this]{C.EditRoom([](auto& R){R.Lighting=FRoomLighting{};});})]
        +SHorizontalBox::Slot()[Button(TEXT("低照度"),[this]{C.EditRoom([](auto& R){
            auto& L=R.Lighting; L.MainScale=.65f; L.EmergencyScale=.8f; L.AlarmBase=40; L.AlarmAmplitude=24; L.AlarmSpeed=3;
        });})]);
    Light(TEXT("主灯倍率"),&FRoomLighting::MainScale,0,5);
    Light(TEXT("应急灯倍率"),&FRoomLighting::EmergencyScale,.01f,5);
    Title(2,TEXT("电路失衡    /    警报灯"));
    Tint(TEXT("警报颜色"),&FRoomLighting::AlarmColor);
    Light(TEXT("基础强度"),&FRoomLighting::AlarmBase,0,5000);
    Light(TEXT("脉冲振幅  ·  不高于基础强度"),&FRoomLighting::AlarmAmplitude,0,FMath::Max(1.f,Room.Lighting.AlarmBase));
    Light(TEXT("脉冲速度  rad/s"),&FRoomLighting::AlarmSpeed,0,12);
    Title(2,TEXT("交互反馈"));
    Tint(TEXT("悬停颜色"),&FRoomLighting::HoverColor);
    Light(TEXT("标记尺寸"),&FRoomLighting::MarkerSize,1,24);
}
