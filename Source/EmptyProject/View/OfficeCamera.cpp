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
    Style.HourDisplaySeconds = Profile->HourDisplaySeconds;
    Style.EventSoundDelay = Profile->EventSoundDelay;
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

void FOfficeCameraView::SwitchView(APlayerController& Owner, ACameraActor* Target, FName View, bool bTransition, int32 Direction)
{
    EndTurn(Owner);
    Travel = 0.f;
    if (!bTransition || !bRoom)
    {
        Owner.SetViewTarget(Target);
        return;
    }
    const auto* Settings = Profile.IsValid() ? Profile->FindView(View) : nullptr;
    const FRoomTransition Defaults{};
    const auto& StyleForView = Settings ? *Settings : Defaults;
    const auto* From=Cast<ACameraActor>(Owner.GetViewTarget());
    const auto* Lens=From ? From->GetCameraComponent() : nullptr;
    if (Lens && From!=Target && StyleForView.BlendSeconds>0)
    {
        // Right-click, shortcuts and rehearsal follow the outgoing arrow, just like a direct click.
        const FName StartView=Settings ? Settings->ReturnView : FName(From==Camera.Get() ? TEXT("Desk") : TEXT("Door"));
        const auto* Start=Profile.IsValid() ? Profile->FindView(StartView) : nullptr;
        const bool bRight=Direction ? Direction>0 : (Start ? Start->Arrow : Defaults.Arrow).IsRight(StartView);
        TurnStart=Lens->GetComponentLocation();
        TurnRotation=Lens->GetComponentRotation();
        StartFov=Lens->FieldOfView;
        YawSweep=FRoomTransition::SignedTurnDegrees(TurnRotation.Yaw,
            Target->GetCameraComponent()->GetComponentRotation().Yaw,bRight);
        TurnSeconds=StyleForView.BlendSeconds;
        TurnCurve=StyleForView.Curve;
        FActorSpawnParameters Params;
        Params.ObjectFlags |= RF_Transient;
        Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        TurnCamera=Owner.GetWorld()->SpawnActor<ACameraActor>(TurnStart,TurnRotation,Params);
        if (TurnCamera.IsValid())
        {
            TurnTarget=Target;
            auto* Moving=TurnCamera->GetCameraComponent();
            Moving->SetFieldOfView(StartFov);
            Moving->SetAspectRatio(Lens->AspectRatio);
            Moving->SetConstraintAspectRatio(Lens->bConstrainAspectRatio);
            Moving->PostProcessSettings=Lens->PostProcessSettings;
            Moving->PostProcessBlendWeight=Lens->PostProcessBlendWeight;
            // A fast half-turn smears the entire wall with the engine default. Respect an explicit camera override.
            auto& Post=Moving->PostProcessSettings;
            if (!Post.bOverride_MotionBlurAmount)
            {
                Post.bOverride_MotionBlurAmount=true;
                Post.MotionBlurAmount=0.f;
            }
        }
    }
    Owner.SetViewTarget(TurnCamera.IsValid() ? TurnCamera.Get() : Target);
    const bool bFade = StyleForView.FadeSeconds>0.f && StyleForView.FadeOpacity>0.f && Owner.PlayerCameraManager;
    if (bFade) Owner.PlayerCameraManager->StartCameraFade(StyleForView.FadeOpacity,0.f,StyleForView.FadeSeconds,FLinearColor::Black);
    Travel = FMath::Max(TurnCamera.IsValid() ? TurnSeconds : 0.f,bFade ? StyleForView.FadeSeconds : 0.f)+StyleForView.HoldSeconds;
}

void FOfficeCameraView::AdvanceTurn(APlayerController& Owner,float Remaining)
{
    if (!TurnCamera.IsValid()) return;
    // Use the input lock's clock so a long frame lands on the real camera before navigation cues run.
    const float Elapsed=Travel-Remaining;
    if (Remaining<=0 || Elapsed>=TurnSeconds || !TurnTarget.IsValid())
    {
        EndTurn(Owner);
        return;
    }
    const auto* Goal=TurnTarget->GetCameraComponent();
    const float Alpha=TurnCurve.Evaluate(Elapsed/TurnSeconds);
    const auto End=Goal->GetComponentRotation();
    FRotator Rotation=TurnRotation+(End-TurnRotation).GetNormalized()*Alpha;
    Rotation.Yaw=TurnRotation.Yaw+YawSweep*Alpha;
    // Move between the two framings mainly while looking sideways to keep both ends steady.
    const float Shift=FMath::SmoothStep(0.f,1.f,Alpha);
    TurnCamera->SetActorLocationAndRotation(FMath::Lerp(TurnStart,Goal->GetComponentLocation(),Shift),Rotation);
    TurnCamera->GetCameraComponent()->SetFieldOfView(FMath::Lerp(StartFov,Goal->FieldOfView,Alpha));
}

void FOfficeCameraView::EndTurn(APlayerController& Owner)
{
    if (TurnCamera.IsValid())
    {
        if (Owner.GetViewTarget()==TurnCamera.Get())
            Owner.SetViewTarget(TurnTarget.IsValid() ? TurnTarget.Get() : Camera.Get());
        TurnCamera->Destroy();
    }
    TurnCamera.Reset();
    TurnTarget.Reset();
}

bool FOfficeCameraView::FocusZone(APlayerController& Owner, FName Zone, bool bTransition, int32 Direction)
{
    if (Zone.IsNone() || !Camera.IsValid()) return false;
    if (Zone == "Desk")
    {
        FixedZone.Reset();
        SwitchView(Owner,Camera.Get(),Zone,bTransition,Direction);
        return true;
    }
    if (bRoom && Zone != "Door") return false;
    const FName Tag(*(TEXT("OfficeZone.") + Zone.ToString()));
    for (TActorIterator<ACameraActor> It(Owner.GetWorld()); It; ++It)
    {
        if (!It->ActorHasTag(Tag)) continue;
        FixedZone = *It;
        SwitchView(Owner,*It,Zone,bTransition,Direction);
        return true;
    }
    return false;
}

FHourTransition::FHourTransition(const FOfficeCameraStyle& Style, int32 InHour, bool bEvent)
    : Hour(InHour), bHasEvent(bEvent)
{
    const float Duration = FMath::Clamp(Style.HourDisplaySeconds,.25f,5.f);
    BlackAt = FMath::Clamp(Style.FadeOut,0.f,3.f);
    TimeAt = BlackAt + FMath::Clamp(Style.BlackHold,0.f,3.f);
    SoundAt = TimeAt + FMath::Clamp(Style.EventSoundDelay,.1f,Duration-.05f);
    RevealAt = TimeAt + Duration;
    End = RevealAt + FMath::Clamp(Style.FadeIn,0.f,3.f);
}

bool FHourTransition::Advance(float Seconds)
{
    if (!IsActive()) return false;
    Elapsed = FMath::Min(End,Elapsed + FMath::Max(0.f,Seconds));
    if (!bHasEvent || bSoundTriggered || Elapsed < SoundAt) return false;
    bSoundTriggered = true;
    return true;
}

float FHourTransition::BlackOpacity() const
{
    if (!IsActive()) return 0.f;
    if (Elapsed < BlackAt) return FMath::SmoothStep(0.f,BlackAt,Elapsed);
    return Elapsed < RevealAt ? 1.f : 1.f - FMath::SmoothStep(RevealAt,End,Elapsed);
}

float FHourTransition::TimeOpacity() const
{
    if (!IsActive() || Elapsed <= TimeAt) return 0.f;
    const float Fade = FMath::Min(.16f,SoundAt-TimeAt);
    return FMath::SmoothStep(TimeAt,TimeAt+Fade,Elapsed) * BlackOpacity();
}

void FOfficeCameraView::BeginHour(int32 Hour, bool bHasEvent)
{
    Pan = 0;
    HourTransition = FHourTransition(Style,Hour,bHasEvent);
}

void FOfficeCameraView::AdvanceHour(APlayerController& Owner, float Dt, USoundBase* Cue)
{
    if (HourTransition.Advance(Dt) && Cue && !Cue->IsLooping())
        UGameplayStatics::PlaySound2D(&Owner,Cue,.14f,.65f);
}

void FOfficeCameraView::Update(APlayerController& Owner, float Dt, bool bAtDesk, float TurnAxis, const AActor* Focus)
{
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
