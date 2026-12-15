#include "View/OfficeCamera.h"
#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

void FOfficeCameraView::Begin(APlayerController& Owner, const FOfficeCameraStyle& Settings)
{
    Style = Settings;
    for (TActorIterator<ACameraActor> It(Owner.GetWorld()); It; ++It)
        if (It->ActorHasTag("OfficeSeat")) { Camera = *It; break; }
    if (!Camera.IsValid())
        Camera = Owner.GetWorld()->SpawnActor<ACameraActor>(FVector(-118,0,138), FRotator(-16,0,0));
    if (!Camera.IsValid()) return;
    Seat = Camera->GetActorLocation();
    Forward = Camera->GetActorRotation();
    Owner.SetViewTarget(Camera.Get());
}

void FOfficeCameraView::OnClockChanged(APlayerController& Owner)
{
    Pan = 0;
    if (Style.FadeOut <= 0 || !Owner.PlayerCameraManager) return;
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
    if (!Camera.IsValid()) return;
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
