#pragma once
#include "View/RoomProfile.h"

struct FRoomEntry
{
    FName ActorId;
    FVector Position;
    FRotator Rotation;
    float FieldOfView=0;
    TWeakObjectPtr<AActor> Actor;
};

// Read the selected map package without replacing the current editor world.
struct FRoomCatalog
{
    TMap<FName,FRoomEntry> Cameras;
    TMap<FName,FRoomEntry> Volumes;
    TArray<FString> Issues;
    static const TCHAR* LevelPath(){return TEXT("/Game/Survivor/Maps/L_RoomBlockout.L_RoomBlockout");}
    static FString ViewLabel(FName View);
    static FString PanelLabel(EDeskStation Station);
    void Read();
    TArray<FString> Check(const URoomProfile& Profile) const;
};
