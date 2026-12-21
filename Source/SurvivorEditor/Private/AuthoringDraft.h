#pragma once

#include "CoreMinimal.h"
#include "Model/ShiftData.h"
#include "UObject/StrongObjectPtr.h"
#include "View/RoomProfile.h"

// Each revision owns a pair of snapshots. Only the domain being edited is
// cloned. Views must re-query after every change and never mutate a snapshot.
class FAuthoringDraft
{
public:
    bool Load(UShiftSettings* Source, FString& Error, URoomProfile* Profile = nullptr);
    UShiftSettings* Get() const { return Current.Rules.Get(); }
    URoomProfile* Room() const { return Current.Profile.Get(); }
    bool Edit(TFunctionRef<void(UShiftSettings&)> Change);
    bool EditRoom(TFunctionRef<void(URoomProfile&)> Change);
    bool Undo();
    bool Redo();
    bool CanUndo() const { return !Past.IsEmpty(); }
    bool CanRedo() const { return !Future.IsEmpty(); }
    bool IsDirty() const;
    TArray<FString> Validate() const;
    TArray<FString> Diff() const;
    bool Apply(FString& Error);

private:
    struct FRevision
    {
        TStrongObjectPtr<UShiftSettings> Rules;
        TStrongObjectPtr<URoomProfile> Profile;

        FRevision Clone() const;
        TArray<UObject*> Assets() const;
        bool Differs(const FRevision& Other, TArray<FString>* Lines = nullptr) const;
    };
    bool Commit(FRevision&& Next);
    FRevision Original;
    FRevision Baseline;
    FRevision Current;
    TArray<FRevision> Past;
    TArray<FRevision> Future;
    TMap<FString, TArray<uint8>> SourceFiles;
    bool bApplying = false;
};
