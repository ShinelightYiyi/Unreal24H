#pragma once

#include "CoreMinimal.h"

class UShiftSettings;

namespace AuthoringSnapshot
{
    // Author-facing data includes the solution. Never expose this document in the player UI.
    FString Export(const UShiftSettings& Settings);
    FName TargetTable(FName Field);

    // TableId is the UShiftSettings property name, e.g. Options or Actions.
    TArray<FString> References(const UShiftSettings& Settings, FName TableId, FName RowId);
}
