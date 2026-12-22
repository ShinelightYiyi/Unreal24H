#pragma once

#include "Model/ShiftData.h"

namespace AuthoringSimulation
{
// Keep only disclosed values. Hidden readings do not enter the player view's data.
struct FPlayerFrame
{
    int32 Hour = 0;
    float Satiety = 0;
    float Water = 0;
    TOptional<int32> Sanity;
    TOptional<int32> Trust;
    TMap<FName,FPersonRow> CasePeople;
    TMap<FName,FCaseClueRow> CaseEvidence;
    TArray<FString> Cases;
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
