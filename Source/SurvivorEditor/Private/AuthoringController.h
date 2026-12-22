#pragma once

#include "AuthoringDraft.h"
#include "AuthoringCase.h"
#include "AuthoringSimulation.h"
#include "RoomCatalog.h"

enum class EWorkbenchPage : uint8 { Flow, Library, Case, Space, Camera, Cues, Simulate, Review, Seeds, CaseSeeds };

struct FCaseSelection
{
    FName Table = "Events";
    FName Row = "EVT_PRINT_03";
    FName Clue = "Third";
    FName Person = "Elena";
    AuthoringCase::FEdge Port{AuthoringCase::EKind::Choice,"Third",NAME_None,"EVT_PRINT_03","TakeSheet"};
    bool bPlayer = false;
    int32 Frame = 0;
};

struct FCaseSlice
{
    TArray<AuthoringCase::FEdge> Ports;
    TArray<FName> Clues;
    int32 Selected=INDEX_NONE;
};

struct FCaseCoverage
{
    int32 Sources=0, Supporting=0;
    int32 Observed=0, ObservedSupporting=0;
    int32 PairHour=INDEX_NONE, CorroboratedHour=INDEX_NONE;
};

// Selection is by logical ID only. A draft revision can replace every table at once.
class FAuthoringController
{
public:
    FAuthoringDraft Draft;
    FRoomCatalog RoomMap;
    FName HotspotId;
    FName ViewId = "Desk";
    FName CueId = "PrinterInspection";
    FName RoomEvent = "EVT_PRINT_03";
    EDeskStation RoomPanel = EDeskStation::Printer;
    void SelectHotspot(FName Id);
    bool EditRoom(TFunctionRef<void(URoomProfile&)> Change);
    bool PreviewRoom(bool bSingleCue);
    EWorkbenchPage Page = EWorkbenchPage::Flow;
    FName EventId = "EVT_PRINT_03";
    FName OptionId = "TakeSheet";
    FName LibrarySection = "Survival";
    FName LibraryRow;
    FString Notice;
    bool bError = false;
    int32 Seed = 0;
    int32 Sanity = 80;
    bool bBlackout = false;
    bool bFullDay = false;
    EShiftMemory Memory = EShiftMemory::Worker;
    FString Trace;
    FCaseSelection Case;
    AuthoringSimulation::FPlayback Playback;
    void ResetTrace();
    void FocusCase(FName Kind,FName Id,FName Option=NAME_None);
    bool SetRelation(FName Clue,FName Person,AuthoringCase::EKind Kind,bool bConnect);
    bool SetPort(const AuthoringCase::FEdge& Port,FName Clue);
    bool TogglePersonFlag(bool bTarget);
    bool ExampleEvidence();
    bool PlayerPreview();
    FCaseSlice CaseSlice(const AuthoringCase::FGraph& Graph) const;
    FCaseCoverage Coverage(FName Person) const;

    bool Open(UShiftSettings* Source);
    bool Reload();
    void SelectEvent(FName Id, FName Option = NAME_None);
    void SelectLibrary(FName Section,FName Row=NAME_None);
    TArray<FName> LibraryRows() const;
    static FName SettingsSection(FName Field);
    bool FixedFreeAction(FName Id) const;
    void Normalize();
    bool Edit(TFunctionRef<void(UShiftSettings&)> Change);
    void History(bool bRedo);
    bool Reorder(int32 Delta);
    bool Link(FName Id);
    bool Unlink();
    bool Duplicate(FName NewId, bool bEvent);
    bool CopyContent(FName Kind,FName SourceId,FName NewId);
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
    void Changed();
};
