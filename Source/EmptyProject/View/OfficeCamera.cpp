#include "View/OfficeCamera.h"
#include "View/RoomProfile.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

void FOfficeCameraView::Begin(APlayerController& Owner, const FOfficeCameraStyle& Settings)
{
    Style = Settings;
    for (TActorIterator<ACameraActor> It(Owner.GetWorld()); It; ++It)
    {
        if (It->ActorHasTag("OfficeSeat")) Camera = *It;
        if (It->ActorHasTag("OfficeZone.Door")) bRoom = true;
    }
    if (!Camera.IsValid())
        Camera = Owner.GetWorld()->SpawnActor<ACameraActor>(FVector(-118,0,138), FRotator(-16,0,0));
    if (!Camera.IsValid()) return;
    Seat = Camera->GetActorLocation();
    Forward = Camera->GetActorRotation();
    Owner.SetViewTarget(Camera.Get());
}

void FOfficeCameraView::ConfigureRoom(APlayerController& Owner, URoomProfile* InProfile)
{
    if (!bRoom || !InProfile) return;
    Profile = InProfile;
    Style.FadeOut = Profile->FadeOut;
    Style.BlackHold = Profile->BlackHold;
    Style.FadeIn = Profile->FadeIn;
    // This is the running game world, never the editor's level or its camera templates.
    for (TActorIterator<ACameraActor> It(Owner.GetWorld()); It; ++It)
    {
        for (const auto& View : Profile->Transitions)
        {
            if (View.FieldOfView<=0.f) continue;
            if ((View.CameraId=="Desk" && It->ActorHasTag("OfficeSeat")) ||
                It->ActorHasTag(FName(*(TEXT("OfficeZone.") + View.CameraId.ToString()))))
            {
                It->GetCameraComponent()->SetFieldOfView(View.FieldOfView);
                break;
            }
        }
    }
}

void FOfficeCameraView::SwitchView(APlayerController& Owner, ACameraActor* Target, FName View, bool bTransition)
{
    Travel = 0.f;
    if (!bTransition || !bRoom)
    {
        Owner.SetViewTarget(Target);
        return;
    }
    CancelFade(Owner);
    const auto* Settings = Profile.IsValid() ? Profile->FindView(View) : nullptr;
    const FRoomTransition Defaults{};
    const auto& StyleForView = Settings ? *Settings : Defaults;
    Owner.SetViewTargetWithBlend(Target,StyleForView.BlendSeconds,StyleForView.bSmooth ? VTBlend_Cubic : VTBlend_Linear);
    const bool bFade = StyleForView.FadeSeconds>0.f && StyleForView.FadeOpacity>0.f && Owner.PlayerCameraManager;
    if (bFade) Owner.PlayerCameraManager->StartCameraFade(StyleForView.FadeOpacity,0.f,StyleForView.FadeSeconds,FLinearColor::Black);
    Travel = FMath::Max(StyleForView.BlendSeconds,bFade ? StyleForView.FadeSeconds : 0.f)+StyleForView.HoldSeconds;
}

bool FOfficeCameraView::FocusZone(APlayerController& Owner, FName Zone, bool bTransition)
{
    if (Zone.IsNone() || !Camera.IsValid()) return false;
    if (Zone == "Desk")
    {
        FixedZone.Reset();
        SwitchView(Owner,Camera.Get(),Zone,bTransition);
        return true;
    }
    if (bRoom && Zone != "Door") return false;
    const FName Tag(*(TEXT("OfficeZone.") + Zone.ToString()));
    for (TActorIterator<ACameraActor> It(Owner.GetWorld()); It; ++It)
    {
        if (!It->ActorHasTag(Tag)) continue;
        FixedZone = *It;
        SwitchView(Owner,*It,Zone,bTransition);
        return true;
    }
    return false;
}

void FOfficeCameraView::CancelFade(APlayerController& Owner)
{
    if (FadeClock > 0.f && Owner.PlayerCameraManager) Owner.PlayerCameraManager->StopCameraFade();
    FadeClock = 0.f;
}

void FOfficeCameraView::OnClockChanged(APlayerController& Owner, USoundBase* Cue)
{
    if (Cue && !Cue->IsLooping()) UGameplayStatics::PlaySound2D(&Owner,Cue,.14f,.65f);
    Pan = 0;
    if (!Owner.PlayerCameraManager) return;
    if (Style.FadeOut<=0)
    {
        if (!Profile.IsValid()) return;
        FadeClock=Style.BlackHold;
        if (FadeClock>0.f) Owner.PlayerCameraManager->SetManualCameraFade(1.f,FLinearColor::Black,false);
        else if (Style.FadeIn>0.f) Owner.PlayerCameraManager->StartCameraFade(1.f,0.f,Style.FadeIn,FLinearColor::Black);
        else Owner.PlayerCameraManager->StopCameraFade();
        return;
    }
    FadeClock = Style.FadeOut + Style.BlackHold;
    Owner.PlayerCameraManager->StartCameraFade(0.f,1.f,Style.FadeOut,FLinearColor::Black,false,true);
}

void FOfficeCameraView::Update(APlayerController& Owner, float Dt, bool bAtDesk, float TurnAxis, const AActor* Focus)
{
    if (FadeClock > 0.f)
    {
        FadeClock -= Dt;
        if (FadeClock <= 0.f && Owner.PlayerCameraManager)
        {
            if (Style.FadeIn > 0.f) Owner.PlayerCameraManager->StartCameraFade(1.f,0.f,Style.FadeIn,FLinearColor::Black);
            else Owner.PlayerCameraManager->StopCameraFade();
        }
    }
    if (bRoom || !Camera.IsValid() || FixedZone.IsValid()) return;
    FVector Goal = Seat;
    FRotator Aim = Forward;
    Pan = bAtDesk ? FMath::Clamp(Pan + TurnAxis*Dt*Style.TurnSpeed,-Style.TurnLimit,Style.TurnLimit) : 0.f;
    Aim.Yaw += Pan;
    if (Focus)
    {
        const FVector Target = Focus->GetActorLocation();
        Goal = Seat + (Target - Seat) * Style.FocusRatio;
        Aim = (Target - Goal).Rotation();
        Aim.Yaw += Style.PanelOffset;
    }
    Camera->SetActorLocationAndRotation(FMath::VInterpTo(Camera->GetActorLocation(),Goal,Dt,Style.EaseSpeed),
        FMath::RInterpTo(Camera->GetActorRotation(),Aim,Dt,Style.EaseSpeed));
}
