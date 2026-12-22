#pragma once

#include "Model/ShiftModel.h"

namespace AuthoringCase
{
// These records are exclusively for the author. The player-facing view reads
// the selected frame from AuthoringSimulation::FPlayback instead.
struct FReview
{
    int32 Pending=0;
    int32 Incorrect=0;
    TArray<FName> Covered;
    TArray<FName> Candidates;
    bool bDistinguishable=false;
};

struct FGraph
{
    FCasePlan Plan;
    FCaseFiles Files;
    TArray<FReview> Reviews;
    TArray<FString> Warnings;
    TArray<FString> Errors;
};

FGraph Build(const UShiftSettings& Data,int32 Seed);
}
