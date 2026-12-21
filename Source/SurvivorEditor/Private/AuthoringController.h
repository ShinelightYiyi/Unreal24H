#pragma once

#include "AuthoringDraft.h"

enum class EWorkbenchPage : uint8 { Flow, Library, Simulate, Review };

// Selection is by logical ID only. A draft revision can replace every table at once.
class FAuthoringController
{
public:
    FAuthoringDraft Draft;
    EWorkbenchPage Page = EWorkbenchPage::Flow;
    FName EventId = "EVT_PRINT_03";
    FName OptionId = "TakeSheet";
    FName TableId = "Clues";
    FName RowId = "Third";
    FString Notice;
    bool bError = false;
    int32 Seed = 0;
    int32 Sanity = 80;
    bool bBlackout = false;
    bool bFullDay = false;
    EShiftMemory Memory = EShiftMemory::Worker;
    FString Trace;

    bool Open(UShiftSettings* Source);
    bool Reload();
    void SelectEvent(FName Id, FName Option = NAME_None);
    void SelectTable(FName Table, FName Row = NAME_None);
    void Normalize();
    bool Edit(TFunctionRef<void(UShiftSettings&)> Change);
    void History(bool bRedo);
    bool Reorder(int32 Delta);
    bool Link(FName Id);
    bool Unlink();
    bool Duplicate(FName NewId, bool bEvent);
    bool CopyContent(FName NewId);
    bool Example();
    bool Simulate();
    bool Save();
    bool Export();
    void Message(FString Text, bool bIsError = false);
    TArray<FString> Problems() const;
    const UShiftSettings* Data() const { return Draft.Get(); }
    UObject* Asset(FName Table) const;
    static UDataTable* Table(const UShiftSettings& Data, FName Kind);
    static bool ValidId(const FString& Text);
    static const TCHAR* DefaultPath();
    FString Station(FName Id) const;
private:
    TStrongObjectPtr<UShiftSettings> Original;
    TMap<FName,FString> Stations;
    void Changed();
};
