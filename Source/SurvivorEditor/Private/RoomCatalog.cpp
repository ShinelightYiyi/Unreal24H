#include "RoomCatalog.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"

FString FRoomCatalog::ViewLabel(FName View)
{
    if (View=="Desk") return TEXT("主桌面");
    if (View=="Door") return TEXT("门口");
    return View.ToString();
}

FString FRoomCatalog::PanelLabel(EDeskStation Station)
{
    using S=EDeskStation;
    switch (Station)
    {
    case S::Clock: return TEXT("翻页钟");
    case S::Terminal: return TEXT("终端");
    case S::Board: return TEXT("线索板");
    case S::Phone: return TEXT("电话");
    case S::Printer: return TEXT("打印机");
    case S::Supplies: return TEXT("食物与饮水");
    case S::Notebook: return TEXT("笔记本");
    case S::Door: return TEXT("房门");
    case S::Rest: return TEXT("伏案休息");
    case S::Power: return TEXT("配电箱");
    default: return TEXT("请选择面板");
    }
}

void FRoomCatalog::Read()
{
    Cameras.Reset();
    Volumes.Reset();
    Issues.Reset();
    auto* World=LoadObject<UWorld>(nullptr,LevelPath());
    if (!World || !World->PersistentLevel)
    {
        Issues.Add(TEXT("未能读取密室关卡，请确认 L_RoomBlockout。"));
        return;
    }
    const auto Names=URoomProfile::Views();
    for (AActor* Actor : World->PersistentLevel->Actors)
    {
        if (!IsValid(Actor)) continue;
        // Unregistered components may not yet have a world transform.
        auto* Component=Actor->GetRootComponent();
        if (!Component) continue;
        const FTransform Pose=Component->IsRegistered() ? Actor->GetActorTransform() : Component->GetRelativeTransform();
        FRoomEntry Entry={Actor->GetFName(),Pose.GetTranslation(),Pose.Rotator(),0,Actor};
        if (Actor->IsA<ARoomHotspot>()) Volumes.Add(Entry.ActorId,Entry);
        if (const auto* Camera=Cast<ACameraActor>(Actor))
        {
            for (FName Id : Names)
            {
                if (!Actor->ActorHasTag(Id=="Desk" ? FName("OfficeSeat") : FName(*(TEXT("OfficeZone.")+Id.ToString())))) continue;
                Entry.FieldOfView=Camera->GetCameraComponent()->FieldOfView;
                if (Cameras.Contains(Id)) Issues.Add(Id.ToString()+TEXT("  机位标签重复。"));
                Cameras.Add(Id,Entry);
            }
        }
    }
    for (FName Id : Names) if (!Cameras.Contains(Id)) Issues.Add(ViewLabel(Id)+TEXT("  关卡机位缺失。"));
    const auto* Desk=Cameras.Find("Desk");
    const auto* Door=Cameras.Find("Door");
    if (Desk && Door && Desk->ActorId==Door->ActorId)
        Issues.Add(TEXT("主桌面与门口需要绑定不同的相机。"));
    if (Volumes.IsEmpty()) Issues.Add(TEXT("未找到 RoomHotspot。"));
}

TArray<FString> FRoomCatalog::Check(const URoomProfile& Profile) const
{
    auto Result=Issues;
    for (const auto& H : Profile.Hotspots)
        if (!Volumes.Contains(H.ActorId)) Result.Add(H.ActorId.ToString()+TEXT("  原交互盒在关卡中不存在。"));
    for (const auto& Pair : Volumes)
        if (!Profile.FindHotspot(Pair.Key)) Result.Add(Pair.Key.ToString()+TEXT("  关卡新增交互盒尚未绑定。"));
    return Result;
}
