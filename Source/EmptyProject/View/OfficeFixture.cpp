#include "View/OfficeFixture.h"
#include "Components/LightComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Light.h"
#include "EngineUtils.h"
#include "Components/BoxComponent.h"

AOfficeFixture::AOfficeFixture()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("StationRoot")));
}

void AOfficeFixture::ApplyBlackout(bool bBlackout)
{
    if (bWasBlackout == bBlackout) return;
    bWasBlackout = bBlackout;
    if (!bBlackout)
    {
        // Restore only what this outage turned off, including when returning to the menu.
        for (const auto& Part : SwitchedOff)
            if (Part.IsValid()) Part->SetVisibility(true);
        SwitchedOff.Reset();
        return;
    }

    auto SwitchOff = [this](USceneComponent* Part)
    {
        if (!IsValid(Part) || !Part->GetVisibleFlag()) return;
        SwitchedOff.Add(Part);
        Part->SetVisibility(false);
    };
    TInlineComponentArray<USceneComponent*> Components(this);
    for (auto* Part : Components)
        if (Part->ComponentHasTag("OfficeMains") ||
            (Station == EDeskStation::Terminal && (Part->IsA<UTextRenderComponent>() || Part->IsA<ULightComponent>())))
            SwitchOff(Part);

    // Room lighting is managed by FRoomStage even if the terminal hotspot is rebound.
    if (Station != EDeskStation::Terminal || IsA<ARoomHotspot>()) return;
    // The original map predates OfficeMains. Its desk lamp and CRT are standalone point lights.
    const bool bPrototype = GetWorld()->GetMapName().EndsWith(TEXT("L_OfficePrototype"));
    for (TActorIterator<ALight> It(GetWorld()); It; ++It)
    {
        const bool bOriginal = bPrototype && It->Tags.IsEmpty() &&
            (It->GetFName() == "PointLight_1" || It->GetFName() == "PointLight_2");
        if (bOriginal || It->ActorHasTag("OfficeMains"))
            SwitchOff(It->GetLightComponent());
    }
}

void AOfficeFixture::Display(const FOfficeSnapshot& S, bool bEventHere)
{
    ApplyBlackout(S.Power.bBlackout);
    TInlineComponentArray<UTextRenderComponent*> Labels(this);
    for (auto* Text : Labels)
    {
        if (Text->ComponentHasTag("Time"))
            Text->SetText(FText::FromString(FString::Printf(TEXT("%02d:00"), S.Hour)));
        if (Text->ComponentHasTag("Counter"))
            Text->SetText(FText::FromString(FString::Printf(TEXT("RECORDS  /  %02d"), S.Evidence.Num())));
    }
    TInlineComponentArray<UStaticMeshComponent*> Parts(this);
    for (auto* Part : Parts)
    {
        if (Part->ComponentHasTag("Jam")) Part->SetVisibility(bEventHere && Station == EDeskStation::Printer);
        if (Part->ComponentHasTag("Bag")) Part->SetVisibility(!S.bBagOpen);
        if (Part->ComponentHasTag("Roster")) Part->SetVisibility(!S.CasePeople.IsEmpty());
    }
    OnDisplayChanged(S);
}

ARoomHotspot::ARoomHotspot()
{
    Bounds = CreateDefaultSubobject<UBoxComponent>(TEXT("ClickVolume"));
    Bounds->SetupAttachment(RootComponent);
    Bounds->InitBoxExtent(FVector(50));
    Bounds->SetGenerateOverlapEvents(false);
    Bounds->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Bounds->SetCollisionResponseToAllChannels(ECR_Ignore);
    Bounds->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
    Bounds->SetCanEverAffectNavigation(false);
}
