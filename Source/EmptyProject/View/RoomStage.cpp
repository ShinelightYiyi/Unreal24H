#include "View/RoomStage.h"
#include "View/RoomProfile.h"
#include "Controller/OfficeController.h"
#include "EngineUtils.h"
#include "Engine/Light.h"
#include "Engine/Canvas.h"
#include "Components/LightComponent.h"
#include "Components/TextRenderComponent.h"

void FRoomStage::Bind(UWorld& World, URoomProfile* InProfile)
{
    Profile=InProfile;
    Parts.Reset();
    MainLights.Reset();
    Alarm.Reset();
    for (TActorIterator<AActor> It(&World); It; ++It)
    {
        if (It->ActorHasTag("RoomState")) Parts.Add(*It);
        const ALight* Lamp = Cast<ALight>(*It);
        if (!Lamp) continue;
        auto* Light = Lamp->GetLightComponent();
        if (!Light) continue;
        if (It->ActorHasTag("RoomAlarm"))
        {
            Alarm = Light;
            if (InProfile) Light->SetLightColor(InProfile->Lighting.AlarmColor);
            continue;
        }
        const bool bMains = It->ActorHasTag("OfficeMains");
        if (bMains && Light->GetVisibleFlag()) MainLights.Add(Light);
        if (InProfile)
        {
            const float Scale=bMains ? InProfile->Lighting.MainScale : InProfile->Lighting.EmergencyScale;
            Light->SetIntensity(Light->Intensity*Scale);
        }
    }
}

void FRoomStage::Display(const FOfficeSnapshot& S, const FPowerRules& Rules, bool bPrinterEvent)
{
    const bool bWarning = S.Power.bWarning;
    for (const auto& Main : MainLights)
        if (Main.IsValid()) Main->SetVisibility(!S.Power.bBlackout);
    if (Alarm.IsValid()) Alarm->SetVisibility(bWarning);
    for (const auto& Weak : Parts)
    {
        AActor* Part = Weak.Get();
        if (!Part) continue;
        bool bShow = true;
        if (Part->ActorHasTag("RoomParcel")) bShow = !S.bBagOpen;
        if (Part->ActorHasTag("RoomReward")) bShow = !S.DoorStock.IsEmpty();
        if (Part->ActorHasTag("RoomCRT")) bShow = !S.Power.bBlackout;
        if (Part->ActorHasTag("RoomWarning")) bShow = bWarning;
        if (Part->ActorHasTag("RoomStable")) bShow = !bWarning;
        if (Part->ActorHasTag("RoomEvent")) bShow = bPrinterEvent;
        if (Part->ActorHasTag("RoomRoster")) bShow = !S.CasePeople.IsEmpty();
        const int32 Count = Part->ActorHasTag("RoomExtra") ? 2 : 1;
        if (Part->ActorHasTag("RoomBread")) bShow = !S.EndHour || S.Stock.FindRef(Profile.IsValid() ? Profile->BreadItem : FName("Bread")) >= Count;
        if (Part->ActorHasTag("RoomWater")) bShow = !S.EndHour || S.Stock.FindRef(Profile.IsValid() ? Profile->WaterItem : FName("Bottle")) >= Count;
        if (Part->ActorHasTag("RoomEvidence")) bShow = !S.Evidence.IsEmpty();
        if (Part->ActorHasTag("RoomPin")) bShow = !S.Pins.IsEmpty();
        Part->SetActorHiddenInGame(!bShow);
        if (auto* Text = Part->FindComponentByClass<UTextRenderComponent>())
        {
            if (Part->ActorHasTag("RoomClock"))
                Text->SetText(FText::FromString(FString::Printf(TEXT("%02d:00"),S.Hour)));
            if (Part->ActorHasTag("RoomInbox"))
                Text->SetText(FText::FromString(FString::Printf(TEXT("FILES   /   %02d"),S.Evidence.Num())));
            if (Part->ActorHasTag("RoomRange"))
                Text->SetText(FText::FromString(FString::Printf(TEXT("%d  -  %d V"),
                    Rules.NominalVolts - Rules.StepVolts, Rules.NominalVolts + Rules.StepVolts)));
            const FName Lines[] = {"RoomL1","RoomL2","RoomL3"};
            for (int32 I=0; I<3; ++I)
                if (Part->ActorHasTag(Lines[I]) && S.Power.Volts.IsValidIndex(I))
                    Text->SetText(FText::FromString(FString::Printf(TEXT("%d V"),S.Power.Volts[I])));
        }
    }
}

void FRoomStage::Update(float Dt)
{
    if (!Alarm.IsValid() || !Alarm->IsVisible()) return;
    const auto& Style = Profile.IsValid() ? Profile->Lighting : FRoomLighting{};
    Pulse = FMath::Fmod(Pulse + Dt * Style.AlarmSpeed,2.f * PI);
    Alarm->SetIntensity(FMath::Max(0.f,Style.AlarmBase + Style.AlarmAmplitude * FMath::Sin(Pulse)));
}

void ARoomHUD::DrawHUD()
{
    Super::DrawHUD();
    auto* P = Cast<AOfficeController>(GetOwningPlayerController());
    if (!P || !P->IsRoom() || P->Screen != EDeskStation::Desk || P->bConfirm ||
        P->IsPresenting() || !Canvas || P->Turning()) return;
    const float Scale = FMath::Max(0.8f, Canvas->SizeX / 1440.f);
    const auto& Style = P->RoomProfile ? P->RoomProfile->Lighting : FRoomLighting{};
    for (const AOfficeFixture* Prop : P->Props)
    {
        if (!IsValid(Prop) || !Prop->GetActorEnableCollision()) continue;
        FVector2D Pixel;
        if (!P->ProjectWorldLocationToScreen(Prop->GetActorLocation(),Pixel,true) ||
            Pixel.X < 0 || Pixel.Y < 0 || Pixel.X >= Canvas->SizeX || Pixel.Y >= Canvas->SizeY) continue;
        const bool bHot = P->Hovered.Get() == Prop;
        const float R = Style.MarkerSize*(bHot ? 10.f/6.f : 1.f)*Scale;
        const FLinearColor Ink = bHot ? Style.HoverColor : FLinearColor(.95f,.96f,.94f,.94f);
        for (bool bOutline : {true,false})
        {
            const auto Color = bOutline ? FLinearColor(0,0,0,.78f) : Ink;
            for (int32 X : {-1,1}) for (int32 Y : {-1,1})
                DrawLine(Pixel.X+X*R,Pixel.Y,Pixel.X,Pixel.Y+Y*R,Color,(bOutline ? 4.f : 1.6f)*Scale);
        }
        if (bHot) DrawRect(Ink,Pixel.X-2*Scale,Pixel.Y-2*Scale,4*Scale,4*Scale);
    }
}
