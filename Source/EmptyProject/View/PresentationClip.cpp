#include "View/PresentationClip.h"
#include "GameFramework/PlayerController.h"

UWorld* UPresentationClip::GetWorld() const
{
    const auto* Controller = Cast<APlayerController>(GetOuter());
    return Controller ? Controller->GetWorld() : nullptr;
}

void UPresentationClip::Play_Implementation(APlayerController*, FName, FName)
{
    Finish();
}

void UPresentationClip::Finish()
{
    FSimpleDelegate Callback = MoveTemp(OnFinished);
    Callback.ExecuteIfBound();
}
