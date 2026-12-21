#pragma once

#include "CoreMinimal.h"

class UShiftSettings;

namespace AuthoringCase
{
enum class EKind : uint8 { Bag, Hourly, Verify, Search, Locker, Require, Grant, Choice, Callback, Match, Support };

// Stable row IDs only. A new revision may replace all of the underlying tables.
struct FEdge
{
    EKind Kind;
    FName Clue;
    FName Person;
    FName Event;
    FName Option;
    // Hourly uses the original slot. Choice uses the completion hour. Callback
    // uses the appointment hour and Event is the callback, not the parent.
    int32 Hour = -1;
};

// Static author data. This includes spoilers and is never a player snapshot.
struct FGraph
{
    TArray<FEdge> Edges;
    TMap<FName,TArray<FName>> SourceGroups;
    TArray<FString> Warnings;
    TArray<FString> Errors;
};

// Complements UShiftSettings::CheckRules, which validates the row references.
FGraph Build(const UShiftSettings& D);
}
