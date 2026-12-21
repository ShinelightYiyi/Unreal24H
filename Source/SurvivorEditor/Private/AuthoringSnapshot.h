#pragma once

#include "CoreMinimal.h"

class URoomProfile;
class UShiftSettings;

namespace AuthoringSnapshot
{
    // Author-facing data includes the solution. Never expose this document in the player UI.
    // Without a room the version 1 document and content revision are unchanged.
    FString Export(const UShiftSettings& Settings, const URoomProfile* Room = nullptr);
    FName TargetTable(FName Field);

    // TableId is the UShiftSettings property name, e.g. Options or Actions.
    TArray<FString> References(const UShiftSettings& Settings, FName TableId, FName RowId);
}
