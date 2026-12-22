#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "View/OfficeFixture.h"
#include "Controller/PresentationDirector.h"
#include "RoomProfile.generated.h"

// Physical bounds and poses stay in the map. The actor name binds an existing click volume.
USTRUCT(BlueprintType)
struct EMPTYPROJECT_API FRoomBinding
{
    GENERATED_BODY()
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly) FName ActorId;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) FName FromZone;
    // Reserved for older assets. A room hotspot opens a panel in its current view.
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly) FName TargetZone;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) EDeskStation Station=EDeskStation::Desk;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) FString Prompt;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) bool bEnabled=true;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) FName InputKey="LeftMouseButton";
};

USTRUCT(BlueprintType)
struct EMPTYPROJECT_API FRoomTransition
{
    GENERATED_BODY()
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly) FName CameraId;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly) FName ReturnView;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) float FieldOfView=0;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) float BlendSeconds=0;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) float FadeSeconds=.16f;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) float FadeOpacity=.85f;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) float HoldSeconds=0;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) bool bSmooth=true;
};

USTRUCT(BlueprintType)
struct EMPTYPROJECT_API FRoomPanel
{
    GENERATED_BODY()
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly) EDeskStation Station=EDeskStation::Desk;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) int32 Shortcut=0;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) TArray<FName> Actions;
};

USTRUCT(BlueprintType)
struct EMPTYPROJECT_API FRoomLighting
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere,BlueprintReadOnly) float MainScale=1;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) float EmergencyScale=1;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) float AlarmBase=55;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) float AlarmAmplitude=42;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) float AlarmSpeed=4.5f;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) FLinearColor AlarmColor=FLinearColor(1.f,.035f,.012f);
    UPROPERTY(EditAnywhere,BlueprintReadOnly) FLinearColor HoverColor=FLinearColor(1.f,.51f,.12f);
    UPROPERTY(EditAnywhere,BlueprintReadOnly) float MarkerSize=6;
};

UCLASS(BlueprintType)
class EMPTYPROJECT_API URoomProfile : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Space") TArray<FRoomBinding> Hotspots;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Space") TArray<FRoomPanel> Panels;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Space") TMap<FName,EDeskStation> EventStations;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Camera") TArray<FRoomTransition> Transitions;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Camera") float FadeOut=.16f;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Camera") float BlackHold=.26f;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Camera") float FadeIn=.35f;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Stage") FRoomLighting Lighting;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Stage") FName BreadItem="Bread";
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Stage") FName WaterItem="Bottle";
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Presentation") TMap<FName,FPresentationCueRow> Cues;

    // Preview-only arguments live on a transient copy and are never stored in packages or snapshots.
    bool bPreview=false;
    FName PreviewCamera;
    FName PreviewCue;

    static const TCHAR* Path() {return TEXT("/Game/Survivor/Data/DA_RoomProfile.DA_RoomProfile");}
    static URoomProfile* LoadDefault();
    static URoomProfile* ForWorld(UWorld* World,URoomProfile* Base);
    const FRoomTransition* FindView(FName Id) const;
    const FRoomBinding* FindHotspot(FName Id) const;
    const FRoomPanel* FindPanel(EDeskStation Id) const;
    TArray<FString> Check(const UShiftSettings& Rules) const;
    static TArray<FName> Views();
    static TArray<EDeskVerb> PanelVerbs(EDeskStation Id);
    static FName StationName(EDeskStation Id);
    static bool CanReceiveEvent(EDeskStation Id);
#if WITH_EDITOR
    FString Snapshot(bool bPortable) const;
    static FString PreviewFile(const FGuid& ID);
#endif
};
