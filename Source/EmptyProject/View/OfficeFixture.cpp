#include "View/OfficeFixture.h"
#include "Components/TextRenderComponent.h"
#include "Components/StaticMeshComponent.h"

AOfficeFixture::AOfficeFixture()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("StationRoot")));
}

void AOfficeFixture::Display(const FOfficeSnapshot& S, bool bEventHere)
{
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
        if (Part->ComponentHasTag("Roster")) Part->SetVisibility(S.bRosterOpen);
    }
    OnDisplayChanged(S);
}
