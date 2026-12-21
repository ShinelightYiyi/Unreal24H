#pragma once

#include "CoreMinimal.h"
#include "Model/ShiftData.h"
#include "UObject/StrongObjectPtr.h"

// One detached graph of settings and tables per revision. Views re-query Get()
// after Edit/Undo/Redo and never retain a row pointer across those calls.
class FAuthoringDraft
{
public:
    bool Load(UShiftSettings* Source, FString& Error);
    UShiftSettings* Get() const { return Current.Get(); }
    bool Edit(TFunctionRef<void(UShiftSettings&)> Change);
    bool Undo();
    bool Redo();
    bool CanUndo() const { return !Past.IsEmpty(); }
    bool CanRedo() const { return !Future.IsEmpty(); }
    bool IsDirty() const;
    TArray<FString> Validate() const;
    TArray<FString> Diff() const;
    bool Apply(FString& Error);

private:
    using FRevision = TStrongObjectPtr<UShiftSettings>;
    FRevision Original;
    FRevision Baseline;
    FRevision Current;
    TArray<FRevision> Past;
    TArray<FRevision> Future;
    TMap<FString, TArray<uint8>> SourceFiles;
    bool bApplying = false;
};
