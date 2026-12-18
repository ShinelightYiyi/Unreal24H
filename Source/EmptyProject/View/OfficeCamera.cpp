#include "View/OfficeCamera.h"
#include "Camera/CameraActor.h"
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
        if (It->ActorHasTag("OfficeZone.Hall")) bRoom = true;
    }
    if (!Camera.IsValid())
        Camera = Owner.GetWorld()->SpawnActor<ACameraActor>(FVector(-118,0,138), FRotator(-16,0,0));
    if (!Camera.IsValid()) return;
    Seat = Camera->GetActorLocation();
    Forward = Camera->GetActorRotation();
    if (!bRoom || !FocusZone(Owner,"Hall")) Owner.SetViewTarget(Camera.Get());
}

namespace
{
const FName RoomViews[] = {"Hall","HallDesk","HallSofa"};
}

bool FOfficeCameraView::TurnRoom(APlayerController& Owner, int32 Direction)
{
    if (!bRoom || (Direction != 1 && Direction != -1)) return false;
    const int32 Count = UE_ARRAY_COUNT(RoomViews);
    const int32 Next = (Heading+Direction+Count)%Count;
    const FName Tag(*(TEXT("OfficeZone.") + RoomViews[Next].ToString()));
    for (TActorIterator<ACameraActor> It(Owner.GetWorld()); It; ++It)
    {
        if (!It->ActorHasTag(Tag)) continue;
        Heading = Next;
        FixedZone = *It;
        Owner.SetViewTargetWithBlend(*It,.24f,VTBlend_Cubic);
        return true;
    }
    return false;
}

bool FOfficeCameraView::FocusZone(APlayerController& Owner, FName Zone)
{
    if (Zone.IsNone() || !Camera.IsValid()) return false;
    if (Zone == "Desk")
    {
        if (bRoom) Heading = 1;
        FixedZone.Reset();
        Owner.SetViewTarget(Camera.Get());
        return true;
    }
    if (bRoom)
    {
        if (Zone == "Hall") Zone = RoomViews[Heading];
        else if (Zone == "Door" || Zone == "Power") Heading = 0;
        else if (Zone == "Sofa") Heading = 2;
    }
    const FName Tag(*(TEXT("OfficeZone.") + Zone.ToString()));
    for (TActorIterator<ACameraActor> It(Owner.GetWorld()); It; ++It)
    {
        if (!It->ActorHasTag(Tag)) continue;
        FixedZone = *It;
        Owner.SetViewTarget(*It);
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
