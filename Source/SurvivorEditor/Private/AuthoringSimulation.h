#pragma once

#include "Model/ShiftData.h"

namespace AuthoringSimulation
{
// Only observed IDs are available to the player view. No future deliveries or author-only links.
struct FPlayerFrame
{
    int32 Hour = 0;
    TArray<FName> People;
    TArray<FName> Evidence;
    TArray<FName> Events;
    bool bEnded = false;
};

struct FPlayback
{
    // One frame per reached hour, including instant actions and the closing or death frame.
    TArray<FPlayerFrame> Frames;
};

// Synchronous, transient run. INDEX_NONE preserves the sanity reached in play.
FString Run(UShiftSettings* Settings, FName EventId, FName OptionId, EShiftMemory Memory,
    int32 Seed, int32 Sanity, bool bBlackout, bool bFullDay, FPlayback* Playback = nullptr);
}
