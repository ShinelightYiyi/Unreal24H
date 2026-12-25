#include "View/RoomProfile.h"
#if WITH_EDITOR
#include "JsonObjectConverter.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "Serialization/JsonSerializer.h"
#endif

using KPanel=EDeskStation;
using KVerb=EDeskVerb;

URoomProfile* URoomProfile::LoadDefault()
{
    return LoadObject<URoomProfile>(nullptr,Path(),nullptr,LOAD_NoWarn | LOAD_Quiet);
}

TArray<FName> URoomProfile::Views()
{
    return {"Desk","Door"};
}

bool FRoomTurnArrow::IsValid() const
{
    auto InRange=[](float V,float Min,float Max){return FMath::IsFinite(V) && V>=Min && V<=Max;};
    auto RGB=[&](const FLinearColor& C){
        return InRange(C.R,0,1) && InRange(C.G,0,1) && InRange(C.B,0,1) && InRange(C.A,0,1);
    };
    return Side<=ERoomArrowSide::Right && InRange(EdgeInset,0,15) && InRange(CenterY,25,75) &&
        InRange(HitWidth,3,12) && InRange(HitHeight,16,48) && InRange(IconHeight,4,18) &&
        InRange(Opacity,.1f,1) && InRange(HoverOpacity,.1f,1) && InRange(HoverScale,1,1.5f) &&
        InRange(HoverSeconds,0,1) && RGB(Tint) && RGB(HoverTint);
}

bool FRoomTurnCurve::IsValid() const
{
    return X1>=0 && X1<=X2 && X2<=1 && Y1>=0 && Y1<=Y2 && Y2<=1;
}

FRoomTurnCurve FRoomTurnCurve::Preset(ERoomTurnPreset Kind)
{
    FRoomTurnCurve Result;
    switch (Kind)
    {
    case ERoomTurnPreset::Linear: Result.Y1=Result.X1; Result.Y2=Result.X2; break;
    case ERoomTurnPreset::EaseOut: Result.X1=.22f; Result.Y1=.60f; Result.X2=.55f; break;
    case ERoomTurnPreset::EaseIn: Result.X1=.45f; Result.X2=.78f; Result.Y2=.40f; break;
    case ERoomTurnPreset::Smooth: break;
    }
    return Result;
}

float FRoomTurnCurve::Evaluate(float TimeFraction) const
{
    const float Time=FMath::Clamp(TimeFraction,0.f,1.f);
    if (Time==0.f || Time==1.f) return Time;
    if (!IsValid()) return FMath::SmoothStep(0.f,1.f,Time);
    if (X1==Y1 && X2==Y2) return Time;
    auto Cubic=[](double T,double A,double B){
        const double U=1.-T;
        return T*(3.*U*(U*A+T*B)+T*T);
    };
    // Equally spaced time handles give x(t)=t, including the default smooth turn.
    if (X1==1.f/3.f && X2==2.f/3.f) return float(Cubic(Time,Y1,Y2));
    // Invert the time axis as well. Bisection also works for a vertical starting/ending tangent.
    double Low=0.,High=1.;
    for (int32 I=0; I<32; ++I)
    {
        const double Mid=(Low+High)*.5;
        if (Cubic(Mid,X1,X2)<Time) Low=Mid;
        else High=Mid;
    }
    return float(Cubic((Low+High)*.5,Y1,Y2));
}

float FRoomTransition::SignedTurnDegrees(float StartYaw,float EndYaw,bool bRight)
{
    // A shortest-path blend cannot disambiguate the two directions of a half turn.
    const float Sign=bRight ? 1.f : -1.f;
    return Sign*FRotator::ClampAxis(Sign*(EndYaw-StartYaw));
}

FName URoomProfile::StationName(KPanel Id)
{
    return StaticEnum<EDeskStation>()->GetNameByValue(int64(Id)).IsNone() ? FName() :
        FName(*StaticEnum<EDeskStation>()->GetNameStringByValue(int64(Id)));
}

bool URoomProfile::CanReceiveEvent(KPanel Id)
{
    return (Id>=KPanel::Clock && Id<=KPanel::Notebook && Id!=KPanel::Board) || Id==KPanel::Door || Id==KPanel::Rest;
}

TArray<KVerb> URoomProfile::PanelVerbs(KPanel Id)
{
    switch(Id)
    {
    case KPanel::Clock: return {KVerb::Wait};
    case KPanel::Terminal: return {KVerb::Verify,KVerb::Search,KVerb::Hypothesis,KVerb::Listen,KVerb::Deepen,KVerb::Original,KVerb::Consult};
    case KPanel::Board: return {KVerb::Pin};
    case KPanel::Phone: return {KVerb::Report};
    case KPanel::Door: return {KVerb::OpenBag,KVerb::Collect};
    case KPanel::Supplies: return {KVerb::UseItem};
    case KPanel::Rest: return {KVerb::Rest};
    case KPanel::Power: return {KVerb::AdjustVoltage};
    default: return {};
    }
}

const FRoomTransition* URoomProfile::FindView(FName Id) const
{
    return Transitions.FindByPredicate([Id](const auto& View){return View.CameraId==Id;});
}

const FRoomBinding* URoomProfile::FindHotspot(FName Id) const
{
    return Hotspots.FindByPredicate([Id](const auto& Hot){return Hot.ActorId==Id;});
}

const FRoomPanel* URoomProfile::FindPanel(KPanel Id) const
{
    return Panels.FindByPredicate([Id](const auto& P){return P.Station==Id;});
}

float URoomProfile::MaxEventSoundDelay() const
{
    // Leave a 50 ms gap before fade-in. Allow for float rounding at the slider's hundredth-second ticks.
    const float Limit=FMath::Max(.2f,HourDisplaySeconds-.05f);
    const float Tick=FMath::RoundToFloat(Limit*100.f)/100.f;
    return FMath::IsNearlyEqual(Limit,Tick,1.e-6f) ? Tick : Limit;
}

TArray<FString> URoomProfile::Check(const UShiftSettings& Rules) const
{
    using Hook=EPresentationHook;
    TArray<FString> Errors;
    auto Valid=[](float Value,float Max=10.f){return FMath::IsFinite(Value) && Value>=0 && Value<=Max;};
    const auto Areas=Views();
    const TArray<KPanel> Required={KPanel::Clock,KPanel::Terminal,KPanel::Board,KPanel::Phone,KPanel::Printer,
        KPanel::Supplies,KPanel::Notebook,KPanel::Power,KPanel::Door,KPanel::Rest};
    TSet<FName> Seen;
    TSet<KPanel> Stations;
    for (const auto& H : Hotspots)
    {
        const FString Key=H.ActorId.ToString();
        if (H.ActorId.IsNone() || Seen.Contains(H.ActorId)) Errors.Add(Key+TEXT("  热点 ID 为空或重复"));
        Seen.Add(H.ActorId);
        if (!H.bEnabled) continue;
        if ((H.InputKey!="LeftMouseButton" && H.InputKey!="MiddleMouseButton") || H.Prompt.TrimStartAndEnd().IsEmpty())
            Errors.Add(Key+TEXT("  请填写点击提示并选择有效鼠标键"));
        if (Areas.Contains(H.FromZone) && H.TargetZone.IsNone() && Required.Contains(H.Station))
            Stations.Add(H.Station);
        else Errors.Add(Key+TEXT("  热点只能在主桌面或门口打开物件面板"));
    }
    Seen.Reset();
    for (const auto& V : Transitions)
    {
        if (!V.Arrow.IsValid())
            Errors.Add(V.CameraId.ToString()+TEXT("  请检查边缘箭头的方向、位置、范围、颜色与悬停参数"));
        if (!V.Curve.IsValid())
            Errors.Add(V.CameraId.ToString()+TEXT("  转头曲线的控制点必须在 0–100% 内，时间和转角进度均不能倒退"));
        if (Seen.Contains(V.CameraId) || !Areas.Contains(V.CameraId) ||
            !Areas.Contains(V.ReturnView) || V.ReturnView==V.CameraId ||
            !Valid(V.BlendSeconds,3) || !Valid(V.FadeSeconds,3) || !Valid(V.HoldSeconds,3) || !Valid(V.FadeOpacity,1) ||
            (V.FieldOfView!=0 && (!Valid(V.FieldOfView,150) || V.FieldOfView<20)))
            Errors.Add(V.CameraId.ToString()+TEXT("  检查机位 ID、转身目标、视野角和转场参数"));
        Seen.Add(V.CameraId);
    }
    for (FName Id : Areas) if (!Seen.Contains(Id)) Errors.Add(Id.ToString()+TEXT("  缺少机位配置"));
    TSet<int32> UsedKeys;
    TSet<KPanel> UsedPanels;
    for (const auto& Panel : Panels)
    {
        auto Id=Panel.Station;
        const auto Key=StationName(Id).ToString();
        if (!Required.Contains(Id) || UsedPanels.Contains(Id) || Panel.Shortcut<0 || Panel.Shortcut>8 ||
            (Panel.Shortcut && UsedKeys.Contains(Panel.Shortcut))) Errors.Add(Key+TEXT("  面板或数字键重复或无效"));
        UsedKeys.Add(Panel.Shortcut); UsedPanels.Add(Id);
        const auto Allowed=PanelVerbs(Id);
        TSet<FName> Used;
        TSet<KVerb> Verbs;
        for (auto Act : Panel.Actions)
        {
            auto* A=Rules.Action(Act);
            if (!A || !Allowed.Contains(A->Verb) || Used.Contains(Act) ||
                (Id==KPanel::Board && Act!="Pin") || (Id==KPanel::Power && Act!="AdjustVoltage"))
                Errors.Add(Key+TEXT("  行动缺失、重复或不适用于面板  ")+Act.ToString());
            Used.Add(Act);
            if (A) Verbs.Add(A->Verb);
        }
        if (Verbs.Num()!=Allowed.Num()) Errors.Add(Key+TEXT("  缺少必要的面板行动"));
    }
    for (auto Id : Required)
        if (!Stations.Contains(Id) || !UsedPanels.Contains(Id))
            Errors.Add(StationName(Id).ToString()+TEXT("  面板不可达，请保留至少一个可点击入口与面板定义"));
    for (const auto& Pair : EventStations)
        if (!Rules.Event(Pair.Key) || !CanReceiveEvent(Pair.Value))
            Errors.Add(Pair.Key.ToString()+TEXT("  事件入口无效"));
    if (!Rules.Item(BreadItem) || !Rules.Item(WaterItem)) Errors.Add(TEXT("主桌面物资 ID 无效"));
    if (!Valid(FadeOut,3) || !Valid(FadeIn,3) || !Valid(BlackHold,3)) Errors.Add(TEXT("整点淡出、纯黑等待和淡入需分别在 0–3 秒之间"));
    if (!Valid(HourDisplaySeconds,5) || HourDisplaySeconds<.25f) Errors.Add(TEXT("整点时间显示时长需在 0.25–5 秒之间"));
    if (!Valid(EventSoundDelay,MaxEventSoundDelay()) || EventSoundDelay<.1f)
        Errors.Add(TEXT("事件音需在时间出现至少 0.10 秒后响起，距画面淡入至少 0.05 秒"));
    const auto& L=Lighting;
    auto ColorOK=[&](const FLinearColor& Col){return Valid(Col.R,1)&&Valid(Col.G,1)&&Valid(Col.B,1)&&Valid(Col.A,1);};
    if (!Valid(L.MainScale,5) || !Valid(L.EmergencyScale,5) || L.EmergencyScale<=0 || !Valid(L.AlarmBase,5000) ||
        !Valid(L.AlarmAmplitude,L.AlarmBase) || !Valid(L.AlarmSpeed,12) || !ColorOK(L.AlarmColor) || !ColorOK(L.HoverColor) ||
        !Valid(L.MarkerSize,24) || L.MarkerSize<1) Errors.Add(TEXT("检查光强、警报振幅、颜色与交互标记尺寸，应急灯倍率需大于 0"));
    for (const auto& Pair : Cues)
    {
        const auto& Cue=Pair.Value;
        const auto Key=Pair.Key.ToString();
        if (Pair.Key.IsNone() || !Cue.IsValidTiming() || Cue.TimeoutSeconds>120 || Cue.DelaySeconds>30 ||
            (Cue.bBuiltIn && !Cue.CameraId.IsNone() && !FindView(Cue.CameraId)))
            Errors.Add(Key+TEXT("  演绎时序、ID 或镜头参数无效"));
        if (!Cue.bEnabled) continue;
        if (!Cue.bBuiltIn && Cue.Clip.IsNull()) Errors.Add(Key+TEXT("  启用蓝图演绎前需指定片段"));
        if (!Cue.RequiredEvent.IsNone() && (!Rules.Event(Cue.RequiredEvent) || Rules.Event(Cue.RequiredEvent)->Choices.IsEmpty()))
            Errors.Add(Key+TEXT("  所需待办必须是带选项的事件"));
        const auto Id=Cue.MatchId;
        if (Id.IsNone()) continue;
        bool bKnown=true;
        switch(Cue.Hook)
        {
        case Hook::ZoneEntered: bKnown=Areas.Contains(Id); break;
        case Hook::StationOpened: bKnown=Required.ContainsByPredicate([&](auto P){return StationName(P)==Id;}); break;
        case Hook::EventTriggered: bKnown=Rules.Event(Id)!=nullptr; break;
        case Hook::BeforeOptions: bKnown=Rules.Event(Id) && Rules.Event(Id)->Choices.Num()>0; break;
        case Hook::HourAdvanced: {
            const int32 Hour=FCString::Atoi(*Id.ToString());
            bKnown=Hour>=1 && Hour<=24 && FName(*FString::Printf(TEXT("%02d"),Hour))==Id;
            break;
        }
        case Hook::SuppliesCollected: case Hook::SuppliesDelivered: bKnown=Rules.Item(Id)!=nullptr; break;
        case Hook::PowerLost: bKnown=false; break;
        case Hook::PowerRestored: bKnown=Id=="Line1" || Id=="Line2" || Id=="Line3"; break;
        case Hook::ShiftEnded: bKnown=Id=="Death" || Id=="EndHour"; break;
        case Hook::CaseRevealed:
            bKnown=Rules.CaseRules.Scenes.ContainsByPredicate([&](const auto& Scene){return Id==Scene.Id;});
            break;
        case Hook::PersonRevealed:
            bKnown=Rules.CaseRules.Scenes.ContainsByPredicate([&](const auto& Scene){
                for (int32 Slot=1;Slot<=FMath::Min(Scene.People,12);++Slot)
                    if (FCasePlan::PersonId(Scene.Id,Slot)==Id) return true;
                return false;
            });
            break;
        case Hook::ResourceBandEntered:
            bKnown=Id=="SanityNormal" || Id=="SanityLow" || Id=="SanityCritical" || Id=="TrustNormal" || Id=="TrustLow";
            break;
        case Hook::DeliveryArrived: bKnown=Rules.Action(Id) || Rules.Event(Id); break;
        case Hook::ClueReceived: case Hook::ClueMatched: bKnown=Rules.CaseClueIds().Contains(Id); break;
        case Hook::ActionCommitted: bKnown=Rules.Action(Id)!=nullptr; break;
        case Hook::ChoiceFailed: bKnown=Rules.Choice(Id)!=nullptr; break;
        default: break;
        }
        if (!bKnown) Errors.Add(Key+TEXT("  挂点匹配对象不存在  ")+Id.ToString());
    }
    return Errors;
}

#if WITH_EDITOR
FString URoomProfile::PreviewFile(const FGuid& ID)
{
    return FPaths::ProjectSavedDir()/TEXT("Authoring")/(TEXT("Rehearsal-")+ID.ToString(EGuidFormats::Digits)+TEXT(".json"));
}

FString URoomProfile::Snapshot(bool bPortable) const
{
    auto Data=MakeShared<FJsonObject>();
    if (!FJsonObjectConverter::UStructToJsonObject(StaticClass(),this,Data,CPF_Edit,CPF_Transient,nullptr,
        EJsonObjectConversionFlags::SkipStandardizeCase)) return {};
    if (bPortable)
    {
        // Content references are project-local. The exchange document carries asset names only.
        if (const auto* List=Data->Values.Find(TEXT("Cues")))
            for (const auto& Pair : (*List)->AsObject()->Values)
            {
                auto Entry=Pair.Value->AsObject();
                for (const auto* Name : {TEXT("Sound"),TEXT("Clip")})
                {
                    FString PathValue;
                    if (Entry->TryGetStringField(Name,PathValue) && !PathValue.IsEmpty() && PathValue!=TEXT("None"))
                        Entry->SetStringField(Name,FSoftObjectPath(PathValue).GetAssetName());
                }
            }
    }
    FString Text;
    FJsonSerializer::Serialize(Data,TJsonWriterFactory<>::Create(&Text));
    return Text;
}
#endif

URoomProfile* URoomProfile::ForWorld(UWorld* World,URoomProfile* Base)
{
#if WITH_EDITOR
    FString Token;
    FGuid Id;
    if (World && FParse::Value(FCommandLine::Get(),TEXT("RoomPreview="),Token) &&
        FGuid::ParseExact(Token,EGuidFormats::Digits,Id))
    {
        FString Text;
        const FString File=PreviewFile(Id);
        if (!FFileHelper::LoadFileToString(Text,*File)) return Base;
        IFileManager::Get().Delete(*File);
        auto* Copy=NewObject<URoomProfile>(World,NAME_None,RF_Transient);
        if (!FJsonObjectConverter::JsonObjectStringToUStruct(Text,Copy,CPF_Edit,CPF_Transient)) return Base;
        FString Camera,Cue;
        FParse::Value(FCommandLine::Get(),TEXT("RoomCamera="),Camera);
        FParse::Value(FCommandLine::Get(),TEXT("RoomCue="),Cue);
        Copy->PreviewCamera=FName(*Camera);
        Copy->PreviewCue=FName(*Cue);
        Copy->bPreview=true;
        UE_LOG(LogTemp,Display,TEXT("ROOM_PREVIEW %s %s %d bindings"),*Camera,*Cue,Copy->Hotspots.Num());
        return Copy;
    }
#endif
    return Base;
}
