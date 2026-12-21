#include "RoomCatalog.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"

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
    for (FName Id : Names) if (!Cameras.Contains(Id)) Issues.Add(Id.ToString()+TEXT("  关卡机位缺失。"));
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
