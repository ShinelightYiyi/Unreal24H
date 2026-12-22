#pragma once

#include "CoreMinimal.h"

class SWidget;
struct FRoomTurnArrow;

// Only the button takes input. The workbench adds an outline to the same hit area.
EMPTYPROJECT_API TSharedRef<SWidget> MakeRoomTurnArrow(const FRoomTurnArrow& Style, FName ViewId,
    FSimpleDelegate OnTurn, bool bPreview=false);
