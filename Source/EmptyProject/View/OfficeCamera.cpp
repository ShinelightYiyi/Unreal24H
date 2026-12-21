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

int32 HallIndex(FName View)
{
    for (int32 I=0; I<int32(UE_ARRAY_COUNT(RoomViews)); ++I)
        if (RoomViews[I]==View) return I;
    return INDEX_NONE;
}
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

void FOfficeCameraView::SwitchView(APlayerController& Owner, ACameraActor* Target, FName View, bool bTransition, bool bTurn)
{
    const auto* Settings = Profile.IsValid() ? Profile->FindView(View) : nullptr;
    if (bRoom)
    {
        int32 Next = HallIndex(View);
        if (Next==INDEX_NONE && Settings) Next=HallIndex(Settings->ReturnView);
        if (Next==INDEX_NONE) Next = View=="Desk" ? 1 : View=="Sofa" ? 2 : 0;
        Heading = Next;
    }

    Travel = 0.f;
    if (!bTransition || !bRoom)
    {
        Owner.SetViewTarget(Target);
        return;
    }
    CancelFade(Owner);
    const float Blend = Settings ? Settings->BlendSeconds : bTurn ? .24f : 0.f;
    const float Fade = Settings ? Settings->FadeSeconds : bTurn ? 0.f : .16f;
    const float Opacity = Settings ? Settings->FadeOpacity : .85f;
    const float Hold = Settings ? Settings->HoldSeconds : bTurn ? .01f : 0.f;
    const bool bFade = Fade>0.f && Opacity>0.f && Owner.PlayerCameraManager;
    Owner.SetViewTargetWithBlend(Target,Blend,Settings && !Settings->bSmooth ? VTBlend_Linear : VTBlend_Cubic);
    if (bFade) Owner.PlayerCameraManager->StartCameraFade(Opacity,0.f,Fade,FLinearColor::Black);
    Travel = FMath::Max(Blend,bFade ? Fade : 0.f)+Hold;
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
        FixedZone = *It;
        SwitchView(Owner,*It,RoomViews[Next],true,true);
        return true;
    }
    return false;
}

bool FOfficeCameraView::FocusZone(APlayerController& Owner, FName Zone, bool bTransition)
{
    if (Zone.IsNone() || !Camera.IsValid()) return false;
    if (Zone == "Desk")
    {
        FixedZone.Reset();
        SwitchView(Owner,Camera.Get(),Zone,bTransition,false);
        return true;
    }
    if (bRoom && Zone == "Hall") Zone = RoomViews[Heading];
    const FName Tag(*(TEXT("OfficeZone.") + Zone.ToString()));
    for (TActorIterator<ACameraActor> It(Owner.GetWorld()); It; ++It)
    {
        if (!It->ActorHasTag(Tag)) continue;
        FixedZone = *It;
        SwitchView(Owner,*It,Zone,bTransition,false);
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
