#pragma once

#include "Controller/OfficeController.h"

#if WITH_DEV_AUTOMATION_TESTS
class SWidget;

namespace OfficePlay
{
// Keep static reminders distinct from labels inside clickable controls.
struct FViewLabels
{
    explicit FViewLabels(TSharedRef<SWidget> Root) { Collect(Root,false); }
    FString All;
    FString Buttons;

private:
    void Collect(TSharedRef<SWidget> Widget, bool bButton);
};

bool FindStationClick(AOfficeController* P, EDeskStation Station, FVector2D& Fraction);
bool Click(AOfficeController* P, FVector2D Fraction, TOptional<FVector2D> DragTo = {});
bool HoverTurnArrow(AOfficeController* P, FVector2D Fraction);
int32 VisibleTurnArrows(UUserWidget* View);
void Shot(const TCHAR* Label);
FName PlantSpy(const UShiftSession& Session);
TSharedPtr<SWidget> FindCaseText(TSharedRef<SWidget> Widget, const FString& Value, bool bPrefix=false);
TOptional<FVector2D> LabelCenter(AOfficeController* P, TSharedRef<SWidget> Root, const FString& Value, bool bPrefix=false);
}
#endif
