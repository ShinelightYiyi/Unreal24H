#pragma once

#include "Model/ShiftData.h"

namespace AuthoringSimulation
{
// Synchronous, transient run. INDEX_NONE preserves the sanity reached in play.
FString Run(UShiftSettings* Settings, FName EventId, FName OptionId, EShiftMemory Memory,
    int32 Seed, int32 Sanity, bool bBlackout, bool bFullDay);
}
