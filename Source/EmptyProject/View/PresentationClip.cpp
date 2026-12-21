#include "View/PresentationClip.h"
#include "Controller/PresentationDirector.h"
#include "Controller/OfficeController.h"
#include "View/RoomProfile.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Widgets/Images/SImage.h"

UWorld* UPresentationClip::GetWorld() const
{
    const auto* Controller = Cast<APlayerController>(GetOuter());
    return Controller ? Controller->GetWorld() : nullptr;
}

void UPresentationClip::Play_Implementation(APlayerController*, FName, FName)
{
    Finish();
}

void UPresentationClip::Stop_Implementation(EPresentationEndReason)
{
}

void UPresentationClip::Finish()
{
    FSimpleDelegate Callback = MoveTemp(OnFinished);
    Callback.ExecuteIfBound();
}

bool URoomShotClip::Prepare(const FPresentationCueRow& Cue)
{
    auto* World = GetWorld();
    if (!World) return false;
    bUseCamera = !Cue.CameraId.IsNone();
    AimZone = Cue.bAimAtStation && Cue.Hook==EPresentationHook::StationOpened ? Cue.CameraId : NAME_None;
    if (bUseCamera)
    {
        const FName Tag = Cue.CameraId == "Desk" ? FName("OfficeSeat") :
            FName(*(TEXT("OfficeZone.") + Cue.CameraId.ToString()));
        for (TActorIterator<ACameraActor> It(World); It; ++It)
        {
            if (It->ActorHasTag(Tag))
            {
                Source = *It;
                break;
            }
        }
        if (!Source.IsValid()) return false;
    }
    if (!Cue.Sound.IsNull())
    {
        Sound = Cue.Sound.LoadSynchronous();
        if (!Sound || Sound->IsLooping()) return false;
    }
    Fov = Cue.FieldOfView;
    Blend = Cue.BlendSeconds;
    Duration = Blend + Cue.HoldSeconds;
    Strength = Cue.FlashStrength;
    return true;
}

void URoomShotClip::Play_Implementation(APlayerController* Controller, FName, FName MatchId)
{
    auto* World = GetWorld();
    if (!World || !Controller) { Finish(); return; }
    if (bUseCamera)
    {
        auto* Origin = Source.IsValid() ? Source->GetCameraComponent() : nullptr;
        if (!Origin) { Finish(); return; }
        FActorSpawnParameters Params;
        Params.ObjectFlags |= RF_Transient;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        FRotator Rotation = Origin->GetComponentRotation();
        if (!AimZone.IsNone() && !MatchId.IsNone())
        {
            const auto* Office = Cast<AOfficeController>(Controller);
            for (TActorIterator<ARoomHotspot> It(World); It; ++It)
            {
                if (It->FromZone!=AimZone || !It->TargetZone.IsNone() || URoomProfile::StationName(It->Station)!=MatchId) continue;
                const auto* Bound = Office && Office->RoomProfile ? Office->RoomProfile->FindHotspot(It->GetFName()) : nullptr;
                if (Bound && !Bound->bEnabled) continue;
                const FVector Offset = It->GetActorLocation()-Origin->GetComponentLocation();
                if (!Offset.IsNearlyZero()) Rotation=Offset.Rotation();
                break;
            }
        }
        Shot = World->SpawnActor<ACameraActor>(Origin->GetComponentLocation(),Rotation,Params);
        if (!Shot.IsValid()) { Finish(); return; }
        auto* Lens = Shot->GetCameraComponent();
        Lens->SetFieldOfView(Fov);
        Lens->SetAspectRatio(Origin->AspectRatio);
        Lens->SetConstraintAspectRatio(Origin->bConstrainAspectRatio);
        Lens->PostProcessSettings = Origin->PostProcessSettings;
        Lens->PostProcessBlendWeight = Origin->PostProcessBlendWeight;
        Controller->SetViewTargetWithBlend(Shot.Get(),Blend,VTBlend_Cubic);
    }
    if (Sound) Audio = UGameplayStatics::SpawnSound2D(Controller,Sound);
    if (Strength > 0.f && World->GetGameViewport())
    {
        Viewport = World->GetGameViewport();
        const double Start = World->GetTimeSeconds();
        const float Pulse = FMath::Min(Duration,.16f);
        Flash = SNew(SImage)
            .Visibility(EVisibility::HitTestInvisible)
            .Image(FCoreStyle::Get().GetBrush("WhiteBrush"))
            .ColorAndOpacity_Lambda([Clock=TWeakObjectPtr<UWorld>(World),Start,Pulse,Peak=Strength]() -> FSlateColor
            {
                const float Alpha = Clock.IsValid() ?
                    Peak * (1.f - FMath::Clamp(float(Clock->GetTimeSeconds() - Start) / Pulse,0.f,1.f)) : 0.f;
                return FLinearColor(1.f,.93f,.81f,Alpha);
            });
        Viewport->AddViewportWidgetContent(Flash.ToSharedRef(),1000);
    }
    FTimerHandle Completion;
    World->GetTimerManager().SetTimer(Completion,static_cast<UPresentationClip*>(this),&UPresentationClip::Finish,Duration);
}

void URoomShotClip::Stop_Implementation(EPresentationEndReason)
{
    if (Viewport.IsValid() && Flash) Viewport->RemoveViewportWidgetContent(Flash.ToSharedRef());
    Flash.Reset();
    if (Audio.IsValid()) Audio->Stop();
    if (Shot.IsValid()) Shot->Destroy();
    Audio.Reset();
    Shot.Reset();
    Sound = nullptr;
}
