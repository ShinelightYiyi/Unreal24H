#include "SAuthoringWorkbench.h"
#include "PropertyCustomizationHelpers.h"
#include "Sound/SoundBase.h"
#include "Widgets/Layout/SScrollBox.h"

namespace
{
using FCue = FPresentationCueRow;
using ECueHook = EPresentationHook;
const TPair<ECueHook,FName> CueHooks[]={
    {ECueHook::ZoneEntered,TEXT("切换视角")},{ECueHook::StationOpened,TEXT("打开面板")},
    {ECueHook::ActionCommitted,TEXT("执行行动")},{ECueHook::HourAdvanced,TEXT("整点推进")},
    {ECueHook::EventTriggered,TEXT("触发事件")},{ECueHook::BeforeOptions,TEXT("显示选项前")},
    {ECueHook::ChoiceFailed,TEXT("选项判定失败")},{ECueHook::ClueReceived,TEXT("获得线索")},
    {ECueHook::ClueMatched,TEXT("线索关联成功")},{ECueHook::DeliveryArrived,TEXT("收到回执")},
    {ECueHook::SuppliesDelivered,TEXT("物资送达")},{ECueHook::SuppliesCollected,TEXT("领取物资")},
    {ECueHook::PowerLost,TEXT("停电")},{ECueHook::PowerRestored,TEXT("恢复供电")},
    {ECueHook::CaseRevealed,TEXT("案件场景公开")},{ECueHook::PersonRevealed,TEXT("案件人物公开")},
    {ECueHook::ResourceBandEntered,TEXT("资源进入区间")},
    {ECueHook::ShiftEnded,TEXT("本轮结束")}
};

FString CueHookLabel(ECueHook Hook)
{
    for (const auto& Entry : CueHooks) if (Entry.Key==Hook) return Entry.Value.ToString();
    return TEXT("未知挂点");
}

TArray<FName> CueTargets(ECueHook Hook,const URoomProfile& Profile,const UShiftSettings& Data)
{
    TArray<FName> Ids;
    auto Append=[&](const UDataTable* Table){if (Table) Ids.Append(Table->GetRowNames());};
    switch (Hook)
    {
    case ECueHook::ZoneEntered: Ids=URoomProfile::Views(); break;
    case ECueHook::StationOpened:
        for (const auto& Panel : Profile.Panels) Ids.AddUnique(URoomProfile::StationName(Panel.Station));
        break;
    case ECueHook::HourAdvanced:
        for (int32 H=1; H<=24; ++H) Ids.Add(FName(*FString::Printf(TEXT("%02d"),H)));
        break;
    case ECueHook::ActionCommitted: Append(Data.Actions); break;
    case ECueHook::ChoiceFailed: Append(Data.Options); break;
    case ECueHook::DeliveryArrived: Append(Data.Actions); Append(Data.Events); break;
    case ECueHook::BeforeOptions:
    case ECueHook::EventTriggered:
        Append(Data.Events);
        if (Hook==ECueHook::BeforeOptions)
            Ids.RemoveAll([&](FName Id){const auto* E=Data.Event(Id); return !E || E->Choices.IsEmpty();});
        break;
    case ECueHook::ClueReceived: case ECueHook::ClueMatched: Ids=Data.CaseClueIds(); break;
    case ECueHook::SuppliesDelivered: case ECueHook::SuppliesCollected: Append(Data.Items); break;
    case ECueHook::PowerRestored: Ids={"Line1","Line2","Line3"}; break;
    case ECueHook::CaseRevealed:
        for (const auto& Scene:Data.CaseRules.Scenes) Ids.AddUnique(Scene.Id);
        break;
    case ECueHook::PersonRevealed:
        for (const auto& Scene:Data.CaseRules.Scenes)
            for (int32 Slot=1;Slot<=FMath::Min(Scene.People,12);++Slot)
                Ids.AddUnique(FCasePlan::PersonId(Scene.Id,Slot));
        break;
    case ECueHook::ResourceBandEntered: Ids={"SanityLow","SanityCritical","SanityNormal","TrustLow","TrustNormal"}; break;
    case ECueHook::ShiftEnded: Ids={"Death","EndHour"}; break;
    case ECueHook::PowerLost: break;
    }
    Ids.Sort(FNameLexicalLess());
    Ids.Insert(NAME_None,0);
    return Ids;
}
}

void SAuthoringWorkbench::RenderCues()
{
    const auto* Room=C.Draft.Room();
    if (!Room) {Title(0,TEXT("未加载密室配置")); return;}
    TArray<FName> Ids;
    Room->Cues.GetKeys(Ids);
    Ids.Sort([Room](FName A,FName B){
        const auto& L=Room->Cues[A];
        const auto& R=Room->Cues[B];
        if (L.Hook!=R.Hook) return L.Hook<R.Hook;
        return L.Order!=R.Order ? L.Order<R.Order : A.LexicalLess(B);
    });
    if (!Room->Cues.Contains(C.CueId) && !Ids.IsEmpty()) C.CueId=Ids[0];
    const FName Id=C.CueId;
    const FCue* Row=Room->Cues.Find(Id);
    Title(0,FString::Printf(TEXT("演绎列表    /    %d"),Ids.Num()));
    for (FName Key : Ids)
    {
        const auto& Item=Room->Cues[Key];
        const FString Caption=FString::Printf(TEXT("%s%s\n%s  ·  %s"),
            Item.bEnabled ? TEXT("") : TEXT("[停用]  "),*Key.ToString(),*CueHookLabel(Item.Hook),
            Item.MatchId.IsNone() ? TEXT("全部") : *Item.MatchId.ToString());
        Add(0,Button(Caption,[this,Key]{
            C.CueId=Key;
            Columns[1]->SetScrollOffset(0);
            Columns[2]->SetScrollOffset(0);
        },Key==Id));
    }
    Title(0,TEXT("添加演绎"));
    CopyControls(0,Row ? TEXT("复制所选并停用副本") : TEXT("新建内置演绎"),[this,Id](FName Key){
        const auto* Source=C.Draft.Room();
        if (!Source || Source->Cues.Contains(Key)) {C.Message(TEXT("请使用未占用的演绎 ID。"),true); return;}
        FCue Copy=Source->Cues.FindRef(Id);
        if (!Source->Cues.Contains(Id)) Copy.bBuiltIn=true;
        Copy.bEnabled=false;
        C.EditRoom([&](URoomProfile& Draft){Draft.Cues.Add(Key,Copy);});
        if (C.Draft.Room()->Cues.Contains(Key)) {C.CueId=Key; bResetScroll=true;}
    });
    Add(0,Label(TEXT("新演绎默认停用。先单独排练，再启用。相同 ID 的关卡演绎表优先。")));
    if (!Row) return;

    // Keep ID and field only. Undo and edits replace the entire draft.
    auto Write=[this,Id](auto Field,auto Value){
        C.EditRoom([&](URoomProfile& Draft){
            if (auto* Cue=Draft.Cues.Find(Id)) Cue->*Field=Value;
        });
        bRefresh=true;
    };
    auto Toggle=[&](int32 Col,const TCHAR* On,const TCHAR* Off,bool FCue::* Field){
        const bool Current=Row->*Field;
        Add(Col,Button(Current ? On : Off,[Write,Field,Current]{Write(Field,!Current);},Current));
    };
    auto Slider=[&](int32 Col,const TCHAR* Caption,float FCue::* Field,float Min,float Max){
        Dial(Col,Caption,Row->*Field,Min,Max,[Write,Field](float V){Write(Field,V);});
    };
    Toggle(0,TEXT("已启用  ·  点击停用"),TEXT("已停用  ·  点击启用"),&FCue::bEnabled);

    Title(1,TEXT("触发条件    /    ")+Id.ToString());
    TArray<FName> Hooks;
    for (const auto& Entry : CueHooks) Hooks.Add(Entry.Value);
    Add(1,Pick(TEXT("挂点    /    ")+CueHookLabel(Row->Hook),Hooks,[this,Id](FName Chosen){
        C.EditRoom([&](URoomProfile& Draft){
            auto* Cue=Draft.Cues.Find(Id);
            for (const auto& Entry : CueHooks)
                if (Cue && Chosen==Entry.Value && Cue->Hook!=Entry.Key)
                { Cue->Hook=Entry.Key; Cue->MatchId=NAME_None; break; }
        });
    }));
    auto Targets=CueTargets(Row->Hook,*Room,*C.Data());
    if (Row->Hook==ECueHook::ZoneEntered)
        Add(1,Label(TEXT("Desk 为主桌面，Door 为门口。要在调压、进食或休息时播放，请选「打开面板」或「执行行动」。")));
    if (Row->Hook==ECueHook::StationOpened)
        Add(1,Label(TEXT("Power 对应配电箱，Supplies 对应食物与饮水，Rest 对应伏案休息。")));
    if (Row->Hook==ECueHook::ResourceBandEntered)
        Add(1,Label(TEXT("SanityLow 理智偏低，SanityCritical 极低，SanityNormal 恢复正常。TrustLow 信任偏低，TrustNormal 恢复正常。在「内容库 → 调查与举报」设置低理智和低信任阈值，在「电力与调压」设置极低理智阈值。")));
    if (Targets.Num()>1 || !Row->MatchId.IsNone())
        Add(1,Pick(Row->MatchId.IsNone() ? TEXT("匹配对象    /    全部") : TEXT("匹配对象    /    ")+Row->MatchId.ToString(),
            Targets,[Write](FName V){Write(&FCue::MatchId,V);}));
    Add(1,Pick(Row->RequiredEvent.IsNone() ? TEXT("当前待办    /    不限") : TEXT("当前待办    /    ")+Row->RequiredEvent.ToString(),
        CueTargets(ECueHook::BeforeOptions,*Room,*C.Data()),[Write](FName V){Write(&FCue::RequiredEvent,V);}));
    Add(1,Label(TEXT("挂点、对象和待办须同时符合。切换挂点会重置匹配对象。")));
    Title(1,TEXT("播放方式"));
    Add(1,SNew(SHorizontalBox)
        +SHorizontalBox::Slot()[Button(TEXT("内置镜头与特效"),[Write]{Write(&FCue::bBuiltIn,true);},Row->bBuiltIn)]
        +SHorizontalBox::Slot()[Button(TEXT("蓝图片段"),[Write]{Write(&FCue::bBuiltIn,false);},!Row->bBuiltIn)]);
    if (Row->bBuiltIn)
    {
        auto Cameras=URoomProfile::Views();
        Cameras.Insert(NAME_None,0);
        Add(1,Pick(Row->CameraId.IsNone() ? TEXT("机位    /    不切镜头") : TEXT("机位    /    ")+Row->CameraId.ToString(),
            Cameras,[Write](FName V){Write(&FCue::CameraId,V);}));
        if (Row->Hook==ECueHook::StationOpened && !Row->CameraId.IsNone())
            Toggle(1,TEXT("对准此视角的面板热点"),TEXT("沿用机位朝向"),&FCue::bAimAtStation);
        Timeline(1,{{TEXT("延迟"),Row->DelaySeconds},{TEXT("切入"),Row->BlendSeconds},{TEXT("停留"),Row->HoldSeconds}});
        if (Row->TimeoutSeconds<Row->BlendSeconds+Row->HoldSeconds)
            Add(1,Label(TEXT("超时早于播放结束，片段会提前中止。"),10,true));
        if (!Row->CameraId.IsNone()) Slider(1,TEXT("视野角度  °"),&FCue::FieldOfView,5,170);
        Slider(1,TEXT("切入时间  秒"),&FCue::BlendSeconds,0,10);
        Slider(1,TEXT("停留时间  秒"),&FCue::HoldSeconds,0,30);
        Slider(1,TEXT("暖色闪屏强度"),&FCue::FlashStrength,0,1);
        Title(2,TEXT("同步声音    /    可选"));
        Add(2,SNew(SObjectPropertyEntryBox).AllowedClass(USoundBase::StaticClass()).AllowClear(true)
            .ObjectPath(Row->Sound.ToSoftObjectPath().ToString())
            .OnObjectChanged_Lambda([this,Write](const FAssetData& Asset){
                if (Asset.IsValid())
                {
                    auto* Sound=Cast<USoundBase>(Asset.GetAsset());
                    if (!Sound || Sound->IsLooping()) {C.Message(TEXT("请选择可加载的非循环声音。"),true);return;}
                }
                Write(&FCue::Sound,Asset.IsValid() ? TSoftObjectPtr<USoundBase>(Asset.GetSoftObjectPath()) : TSoftObjectPtr<USoundBase>());
            }));
        Add(2,Label(TEXT("声音与闪屏在延迟后开始。播放结束后停止声音并还原机位。")));
    }
    else
    {
        Add(1,Label(TEXT("由蓝图控制片段时长。Play 中启动演绎并在结束时调用 Finish，Stop 中释放资源。")));
        Title(2,TEXT("蓝图类    /    PresentationClip"));
        const TWeakObjectPtr<UClass> Selected=Row->Clip.LoadSynchronous();
        Add(2,SNew(SClassPropertyEntryBox).MetaClass(UPresentationClip::StaticClass()).AllowNone(true)
            .SelectedClass_Lambda([Selected]() -> const UClass* {return Selected.Get();})
            .OnSetClass_Lambda([this,Write](const UClass* Picked){
                if (Picked && !Picked->HasAnyClassFlags(CLASS_CompiledFromBlueprint))
                {C.Message(TEXT("请选择继承 PresentationClip 的蓝图类。"),true);return;}
                Write(&FCue::Clip,TSoftClassPtr<UPresentationClip>(FSoftObjectPath(Picked)));
            }));
    }
    Slider(1,TEXT("播放前延迟  秒"),&FCue::DelaySeconds,0,30);

    Title(2,TEXT("队列与输入"));
    Add(2,Label(TEXT("同一挂点按序号从小到大播放，同序按 ID 排列。")));
    Add(2,TextInput(FString::FromInt(Row->Order),[this,Write](FString Text){
        int32 V=0;
        if (LexTryParseString(V,*Text) && FString::FromInt(V)==Text) Write(&FCue::Order,V);
        else C.Message(TEXT("播放顺序需为整数。"),true);
    }));
    Slider(2,TEXT("播放超时  秒  ·  不含延迟"),&FCue::TimeoutSeconds,.1f,120);
    Toggle(2,TEXT("每轮最多一次"),TEXT("可重复触发"),&FCue::bOncePerRun);
    Toggle(2,TEXT("允许玩家跳过"),TEXT("不可跳过"),&FCue::bSkippable);
    Title(2,TEXT("独立排练"));
    Add(2,Button(TEXT("单独排练当前演绎    →"),[this]{C.PreviewRoom(true);},true,
        Row->IsValidTiming() && (Row->bBuiltIn || !Row->Clip.IsNull())));
    Add(2,Label(TEXT("回到房间画面按 R 重播，空格跳过。单独排练忽略触发条件、启用状态和每轮次数，保留延迟与超时。")));
}
