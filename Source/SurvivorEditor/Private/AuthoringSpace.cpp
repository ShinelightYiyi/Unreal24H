#include "SAuthoringWorkbench.h"
#include "Algo/AnyOf.h"
#include "Algo/AnyOf.h"
#include "RoomCatalog.h"
#include "Widgets/Layout/SScrollBox.h"

namespace AuthoringSpace
{
    using EPanel = EDeskStation;

    FString Caption(EPanel Station)
    {
        switch (Station)
        {
        case EPanel::Clock: return TEXT("翻页钟");
        case EPanel::Terminal: return TEXT("终端");
        case EPanel::Board: return TEXT("线索板");
        case EPanel::Phone: return TEXT("电话");
        case EPanel::Printer: return TEXT("打印机");
        case EPanel::Supplies: return TEXT("茶几");
        case EPanel::Notebook: return TEXT("笔记本");
        case EPanel::Door: return TEXT("门口");
        case EPanel::Rest: return TEXT("沙发");
        case EPanel::Power: return TEXT("配电箱");
        default: return TEXT("请选择面板");
        }
    }

    const TPair<FName,FString> Zones[] = {
        {"Hall",TEXT("房间中央")}, {"Desk",TEXT("工作桌")}, {"Door",TEXT("门口")},
        {"Sofa",TEXT("休息区")}, {"Power",TEXT("配电箱")}
    };

    FString Area(FName Id)
    {
        for (const auto& Z : Zones) if (Z.Key==Id) return Z.Value;
        return Id.ToString();
    }
}

void SAuthoringWorkbench::RenderSpace()
{
    using namespace AuthoringSpace;
    const auto* Room=C.Draft.Room();
    const auto* Data=C.Data();
    if (!Room || !Data)
    {
        Add(1,Label(TEXT("未加载密室配置，请检查 DA_RoomProfile 后重新读取。")));
        return;
    }

    // Capture only stable IDs in callbacks. Committing text can replace the whole draft
    // just before the button under the pointer receives the click.
    auto PanelPicker=[this,Room](EPanel Selected,bool bEvent,TFunction<void(EPanel)> OnPick)
    {
        TMap<FName,EPanel> Choices;
        if (bEvent) Choices.Add(NAME_None,EPanel::Desk);
        for (const auto& P : Room->Panels)
            if (!bEvent || URoomProfile::CanReceiveEvent(P.Station))
                Choices.Add(FName(*Caption(P.Station)),P.Station);
        TArray<FName> Names;
        Choices.GetKeys(Names);
        const FString Value=bEvent && Selected==EPanel::Desk ? TEXT("默认 · 笔记本") : Caption(Selected);
        return Pick(Value,Names,[Choices=MoveTemp(Choices),OnPick](FName Name){
            if (const auto* Found=Choices.Find(Name)) OnPick(*Found);
        });
    };
    auto SelectButton=[this](const FRoomBinding& H)
    {
        const FString Target=H.FromZone=="Hall" ? Area(H.TargetZone) : Caption(H.Station);
        FString Key=H.ActorId.ToString();
        Key.RemoveFromStart(TEXT("RoomHotspot_"));
        const FString Text=FString(H.bEnabled ? TEXT("") : TEXT("停用  ·  "))+TEXT("#")+Key+TEXT("    /    ")+Target;
        Add(0,Button(Text,[this,Id=H.ActorId]{
            C.SelectHotspot(Id);
            Columns[1]->SetScrollOffset(0);
            Columns[2]->SetScrollOffset(0);
        },C.HotspotId==H.ActorId));
    };
    Title(0,FString::Printf(TEXT("场景热点   /   %d"),Room->Hotspots.Num()));
    for (const auto& Zone : Zones)
    {
        Title(0,Zone.Value);
        for (const auto& H : Room->Hotspots) if (H.FromZone==Zone.Key) SelectButton(H);
    }
    for (const auto& H : Room->Hotspots)
        if (!Algo::AnyOf(Zones,[&](const auto& Z){return Z.Key==H.FromZone;})) SelectButton(H);
    for (const auto& Pair : C.RoomMap.Volumes)
    {
        if (Room->FindHotspot(Pair.Key)) continue;
        Add(0,Button(TEXT("绑定新热点  +  ")+Pair.Key.ToString(),[this,Id=Pair.Key]{
            const auto* Entry=C.RoomMap.Volumes.Find(Id);
            const auto* Spot=Entry ? Cast<ARoomHotspot>(Entry->Actor.Get()) : nullptr;
            if (!Spot) { C.Message(TEXT("关卡热点不可用，请重读。"),true); return; }
            C.EditRoom([&](URoomProfile& R){
                if (R.FindHotspot(Id)) return;
                auto& H=R.Hotspots.AddDefaulted_GetRef();
                H.ActorId=Id; H.FromZone=Spot->FromZone; H.TargetZone=Spot->TargetZone;
                H.Station=Spot->Station; H.Prompt=Spot->Prompt;
            });
            C.SelectHotspot(Id);
        }));
    }

    Title(1,TEXT("密室平面图   /   选择热点"));
    RoomDiagram(1,false);
    if (const auto* Hot=Room->FindHotspot(C.HotspotId))
    {
        const FName Id=Hot->ActorId;
        auto Edit=[this,Id](TFunctionRef<void(FRoomBinding&)> Change){
            C.EditRoom([&](URoomProfile& R){
                for (auto& H : R.Hotspots) if (H.ActorId==Id) { Change(H); break; }
            });
        };
        Title(1,Area(Hot->FromZone)+TEXT("   /   ")+Id.ToString());
        if (const auto* Entry=C.RoomMap.Volumes.Find(Id)) LocateRoom(1,*Entry);
        else
        {
            Add(1,Label(TEXT("关卡中找不到这个交互盒。请检查关卡中的 Actor 名称。")));
            if (C.RoomMap.Issues.IsEmpty())
                Add(1,Button(TEXT("从草稿移除失效绑定"),[this,Id]{C.EditRoom([Id](URoomProfile& R){
                    R.Hotspots.RemoveAll([Id](const auto& H){return H.ActorId==Id;});
                });}));
        }
        Add(1,Label(TEXT("悬停提示")));
        Add(1,TextInput(Hot->Prompt,[Edit](FString V){Edit([&](auto& H){H.Prompt=V;});}));
        Add(1,SNew(SHorizontalBox)
            +SHorizontalBox::Slot()[Button(Hot->bEnabled ? TEXT("已启用") : TEXT("已停用"),
                [Edit]{Edit([](auto& H){H.bEnabled=!H.bEnabled;});},Hot->bEnabled)]
            +SHorizontalBox::Slot()[Button(TEXT("鼠标左键"),[Edit]{Edit([](auto& H){H.InputKey="LeftMouseButton";});},
                Hot->InputKey=="LeftMouseButton")]
            +SHorizontalBox::Slot()[Button(TEXT("鼠标中键"),[Edit]{Edit([](auto& H){H.InputKey="MiddleMouseButton";});},
                Hot->InputKey=="MiddleMouseButton")]);
        const bool bTravel=Hot->FromZone=="Hall";
        Add(1,Label(bTravel ? TEXT("生效区域    →    前往位置") : TEXT("生效区域    →    打开面板")));
        auto ZonePicker=[this](FName Current,bool bIncludeHall,TFunction<void(FName)> Change){
            TArray<FName> Options;
            for (const auto& Z : Zones) if (bIncludeHall || Z.Key!="Hall") Options.Add(FName(*Z.Value));
            return Pick(Area(Current),Options,[Change](FName Value){
                for (const auto& Z : Zones) if (Value==FName(*Z.Value)) { Change(Z.Key); break; }
            });
        };
        auto Source=ZonePicker(Hot->FromZone,true,[this,Edit,Id](FName Zone){
            Edit([&](auto& H){
                H.FromZone=Zone;
                if (Zone=="Hall")
                {
                    H.Station=EPanel::Desk;
                    if (H.TargetZone.IsNone()) H.TargetZone="Desk";
                }
                else
                {
                    H.TargetZone=NAME_None;
                    if (H.Station==EPanel::Desk)
                        H.Station=Zone=="Power" ? EPanel::Power : Zone=="Door" ? EPanel::Door :
                            Zone=="Sofa" ? EPanel::Rest : EPanel::Terminal;
                }
            });
            C.SelectHotspot(Id);
        });
        auto Target=bTravel ? ZonePicker(Hot->TargetZone,false,[Edit](FName Zone){
            Edit([&](auto& H){H.TargetZone=Zone; H.Station=EPanel::Desk;});
        }) : PanelPicker(Hot->Station,false,[this,Edit,Id](EPanel Station){
            Edit([&](auto& H){H.Station=Station; H.TargetZone=NAME_None;});
            C.SelectHotspot(Id);
        });
        Add(1,SNew(SHorizontalBox)
            +SHorizontalBox::Slot()[Source]
            +SHorizontalBox::Slot().AutoWidth()[Label(TEXT("    →    "))]
            +SHorizontalBox::Slot()[Target]);
        Add(1,Label(TEXT("切换生效区域不会移动交互盒。每个区域和面板都要保留可点击的入口。")));
    }

    const EPanel Station=C.RoomPanel;
    Title(2,TEXT("操作面板"));
    Add(2,PanelPicker(Station,false,[this](EPanel Id){C.RoomPanel=Id;}));
    if (const auto* Panel=Room->FindPanel(Station))
    {
        auto Edit=[this,Station](TFunctionRef<void(FRoomPanel&)> Change){
            C.EditRoom([&](URoomProfile& R){
                for (auto& P : R.Panels) if (P.Station==Station) { Change(P); break; }
            });
        };
        Add(2,Label(TEXT("数字快捷键   /   0 关闭，选择已占用的键会互换")));
        TArray<FName> Keys;
        for (int32 I=0; I<=8; ++I) Keys.Add(FName(*FString::FromInt(I)));
        Add(2,Pick(FString::FromInt(Panel->Shortcut),Keys,[this,Station](FName Picked){
            const int32 Key=FCString::Atoi(*Picked.ToString());
            C.EditRoom([&](URoomProfile& R){
                const auto* Selected=R.FindPanel(Station);
                if (!Selected) return;
                const int32 Old=Selected->Shortcut;
                for (auto& P : R.Panels)
                    if (P.Station==Station) P.Shortcut=Key;
                    else if (Key && P.Shortcut==Key) P.Shortcut=Old;
            });
        }));
        Title(2,TEXT("面板行动   /   从上至下"));
        const auto Allowed=URoomProfile::PanelVerbs(Station);
        if (Allowed.IsEmpty()) Add(2,Label(TEXT("此面板没有独立行动。")));
        for (int32 I=0; I<Panel->Actions.Num(); ++I)
        {
            const FName Id=Panel->Actions[I];
            const auto* Act=Data->Action(Id);
            auto Move=[Edit,I,Id](int32 Offset){
                Edit([&](auto& P){
                    if (!P.Actions.IsValidIndex(I) || P.Actions[I]!=Id) return;
                    if (!Offset) P.Actions.RemoveAt(I);
                    else if (P.Actions.IsValidIndex(I+Offset)) P.Actions.Swap(I,I+Offset);
                });
            };
            Add(2,SNew(SHorizontalBox)
                +SHorizontalBox::Slot().VAlign(VAlign_Center)[Label((Act ? Act->Label : TEXT("缺失"))+TEXT("  /  ")+Id.ToString())]
                +SHorizontalBox::Slot().AutoWidth()[Button(TEXT("↑"),[Move]{Move(-1);},false,I>0)]
                +SHorizontalBox::Slot().AutoWidth()[Button(TEXT("↓"),[Move]{Move(1);},false,I+1<Panel->Actions.Num())]
                +SHorizontalBox::Slot().AutoWidth()[Button(TEXT("移除"),[Move]{Move(0);})]);
        }
        TArray<FName> Available;
        for (FName Id : Data->Actions->GetRowNames())
            if (const auto* A=Data->Action(Id); A && Allowed.Contains(A->Verb) && !Panel->Actions.Contains(Id))
                Available.Add(Id);
        if (!Available.IsEmpty())
            Add(2,Pick(TEXT("＋ 添加适用行动"),Available,[Edit](FName Id){Edit([&](auto& P){P.Actions.AddUnique(Id);});},"Actions"));
        if (!Allowed.IsEmpty()) Add(2,Label(TEXT("每种必要行动至少保留一项。移除仅影响该面板，不删除行动表内容。")));
        if (Station==EPanel::Supplies)
        {
            Title(2,TEXT("茶几陈列   /   对应库存"));
            const auto Items=Data->Items->GetRowNames();
            Add(2,Pick(TEXT("面包   /   ")+Room->BreadItem.ToString(),Items,[this](FName Id){
                C.EditRoom([Id](URoomProfile& R){R.BreadItem=Id;});
            },"Items"));
            Add(2,Pick(TEXT("水瓶   /   ")+Room->WaterItem.ToString(),Items,[this](FName Id){
                C.EditRoom([Id](URoomProfile& R){R.WaterItem=Id;});
            },"Items"));
        }
    }

    Title(2,TEXT("待办事件   /   处理入口"));
    auto Events=Data->Events->GetRowNames();
    Events.RemoveAll([Data](FName Id){
        const auto* E=Data->Event(Id);
        return !E || E->Choices.IsEmpty();
    });
    for (const auto& Pair : Room->EventStations) Events.AddUnique(Pair.Key);
    if (Events.IsEmpty()) { Add(2,Label(TEXT("当前没有带选项的事件。"))); return; }
    const FName Event=Events.Contains(C.RoomEvent) ? C.RoomEvent : Events[0];
    const auto* Row=Data->Event(Event);
    Add(2,Pick(Event.ToString(),Events,[this](FName Id){C.RoomEvent=Id;},"Events"));
    Add(2,Label(Row ? Row->Title : TEXT("事件已删除，请清除入口。")));
    if (Row && !Row->Choices.IsEmpty())
    {
        Add(2,PanelPicker(Room->EventStations.FindRef(Event),true,[this,Event](EPanel Id){
            C.EditRoom([&](URoomProfile& R){
                if (Id==EPanel::Desk) R.EventStations.Remove(Event);
                else R.EventStations.Add(Event,Id);
            });
        }));
        Add(2,Button(TEXT("查看事件流程  →"),[this,Event]{
            C.SelectEvent(Event);
            bRoot=true;
            Show(EWorkbenchPage::Flow);
        }));
    }
    else Add(2,Button(TEXT("清除无效入口"),[this,Event]{
        C.EditRoom([Event](URoomProfile& R){R.EventStations.Remove(Event);});
    }));
    Add(2,Label(TEXT("选择「无」恢复笔记本入口。停电时终端待办也会转到笔记本。")));
}
