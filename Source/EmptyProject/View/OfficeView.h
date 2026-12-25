#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "OfficeView.generated.h"

class SBox;

// UMG host with native Slate contents. The game mode may instead provide a Widget Blueprint.
UCLASS()
class EMPTYPROJECT_API UOfficeView : public UUserWidget
{
    GENERATED_BODY()
public:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    virtual void ReleaseSlateResources(bool bReleaseChildren) override;
    UFUNCTION() void Refresh();
private:
    TSharedPtr<SBox> Root;
    TSharedPtr<SBox> TurnLayer;
    FString LastFeedback;
    double FeedbackUntil = 0;
};
