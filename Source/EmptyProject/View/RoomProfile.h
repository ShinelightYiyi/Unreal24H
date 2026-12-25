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

UENUM(BlueprintType)
enum class ERoomArrowSide : uint8
{
    Auto, Left, Right
};

// Percentages refer to the full player viewport, independent of the HUD's 16:9 safe area.
USTRUCT(BlueprintType)
struct EMPTYPROJECT_API FRoomTurnArrow
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere,BlueprintReadOnly) ERoomArrowSide Side=ERoomArrowSide::Auto;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,meta=(ClampMin="0",ClampMax="15")) float EdgeInset=1.5f;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,meta=(ClampMin="25",ClampMax="75")) float CenterY=48.f;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,meta=(ClampMin="3",ClampMax="12")) float HitWidth=5.5f;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,meta=(ClampMin="16",ClampMax="48")) float HitHeight=32.f;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,meta=(ClampMin="4",ClampMax="18")) float IconHeight=11.f;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,meta=(HideAlphaChannel)) FLinearColor Tint=FLinearColor(.98f,.91f,.74f);
    UPROPERTY(EditAnywhere,BlueprintReadOnly,meta=(HideAlphaChannel)) FLinearColor HoverTint=FLinearColor(1.f,.51f,.12f);
    UPROPERTY(EditAnywhere,BlueprintReadOnly,meta=(ClampMin="0.1",ClampMax="1")) float Opacity=.68f;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,meta=(ClampMin="0.1",ClampMax="1")) float HoverOpacity=1.f;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,meta=(ClampMin="1",ClampMax="1.5")) float HoverScale=1.12f;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,meta=(ClampMin="0",ClampMax="1")) float HoverSeconds=.12f;

    bool IsRight(FName CurrentView) const {return Side==ERoomArrowSide::Right || (Side==ERoomArrowSide::Auto && CurrentView=="Door");}
    bool IsValid() const;
};

enum class ERoomTurnPreset : uint8 { Linear, Smooth, EaseOut, EaseIn };

// Unit cubic Bezier. X is elapsed time and Y is completed rotation, with fixed (0,0) and (1,1).
USTRUCT(BlueprintType)
struct EMPTYPROJECT_API FRoomTurnCurve
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere,BlueprintReadOnly,meta=(ClampMin="0",ClampMax="1")) float X1=.33333334f;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,meta=(ClampMin="0",ClampMax="1")) float Y1=0;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,meta=(ClampMin="0",ClampMax="1")) float X2=.6666667f;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,meta=(ClampMin="0",ClampMax="1")) float Y2=1;

    bool IsValid() const;
    float Evaluate(float TimeFraction) const;
    static FRoomTurnCurve Preset(ERoomTurnPreset Kind);
};

USTRUCT(BlueprintType)
struct EMPTYPROJECT_API FRoomTransition
{
    GENERATED_BODY()
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly) FName CameraId;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly) FName ReturnView;
    // The arrow is visible here. The turn and fade below apply on the way into this view.
    UPROPERTY(EditAnywhere,BlueprintReadOnly) FRoomTurnArrow Arrow;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) float FieldOfView=0;
    UPROPERTY(EditAnywhere,BlueprintReadOnly,meta=(ClampMin="0",ClampMax="3")) float BlendSeconds=.45f;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) FRoomTurnCurve Curve;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) float FadeSeconds=0;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) float FadeOpacity=0;
    UPROPERTY(EditAnywhere,BlueprintReadOnly) float HoldSeconds=0;

    static float SignedTurnDegrees(float StartYaw,float EndYaw,bool bRight);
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
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Camera",meta=(ClampMin="0.25",ClampMax="5")) float HourDisplaySeconds=.88f;
    // Measured from the moment the destination hour appears, only on a newly triggered event.
    UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Camera",meta=(ClampMin="0.1",ClampMax="4.95")) float EventSoundDelay=.38f;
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
    float MaxEventSoundDelay() const;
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
