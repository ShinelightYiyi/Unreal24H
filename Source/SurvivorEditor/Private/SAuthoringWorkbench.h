#pragma once

#include "AuthoringController.h"
#include "Widgets/SCompoundWidget.h"

class SScrollBox;
class SSplitter;

class SAuthoringWorkbench final : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SAuthoringWorkbench) {}
    SLATE_END_ARGS()

    void Construct(const FArguments& Args);
    bool CanClose() const;
    void Tick(const FGeometry& Geometry, double Time, float Delta) override;

private:
    friend class FAuthoringWorkbenchTest;
    FAuthoringController C;
    bool bRoot = false;
    bool bRefresh = false;
    bool bResetScroll = false;
    TSharedPtr<SScrollBox> Columns[3];
    TSharedPtr<SBox> Header;
    TSharedPtr<SSplitter> Panels;
    bool bWide = false;
    TMap<FName,FString> PendingIds;
    bool bTextCommit = false;
    using FLookup = TFunction<void*(UShiftSettings&)>;
    using FWidget = TSharedRef<SWidget>;
    FWidget Label(const FString& Text, int32 Size = 10, bool bEmphasis = false);
    FWidget Button(const FString& Text, TFunction<void()> Click, bool bActive = false, bool bEnabled = true);
    FWidget TextInput(const FString& Value, TFunction<void(FString)> OnCommit, bool bMultiline = false);
    FString ReferenceLabel(FName Table,FName Id) const;
    FWidget Pick(const FString& Value, TArray<FName> Items, TFunction<void(FName)> OnPick, FName Table=NAME_None);
    void Add(int32 Column, FWidget Widget);
    void Title(int32 Column, const FString& Text);
    void Refresh();
    void Show(EWorkbenchPage Page);
    void OpenAsset(FName Kind);
    void RenderFlow();
    void RenderLibrary();
    void RenderSimulation();
    enum class ESeedTab : uint8 { Event, Option, Thread, Variable };
    ESeedTab SeedTab = ESeedTab::Event;
    int32 SeedHour = 3;
    void OpenSeedEvent(FName Id, FName Option=NAME_None);
    void RenderSeeds();
    void SeedControls();
    void RenderSeedInspector();
    FWidget SeedInput();
    enum class ECaseTab : uint8 { Rules, Matrix, Reveal, Activities, Names, Traits };
    ECaseTab CaseTab = ECaseTab::Matrix;
    int32 SceneIndex = 0;
    int32 TraitIndex = 0;
    int32 ActivityIndex = 0;
    void RenderCaseSeeds();
    void CaseMatrix();
    void CaseActivities();
    void CasePools();
    void RenderCase();
    void RenderPlayerCase();
    void OpenCase();
    void RenderReview();
    void RenderSpace();
    enum class ECameraTab : uint8 { Arrow, Turn, Camera };
    ECameraTab CameraTab=ECameraTab::Arrow;
    void RenderArrow(const FRoomTransition& View,const FRoomEntry& Entry);
    void RenderTurn(const FRoomTransition& View,const FRoomEntry& Entry);
    void ColorField(int32 Column,const TCHAR* Caption,FLinearColor Color,TFunction<void(FLinearColor)> Commit);
    void RenderCamera();
    void RenderCues();
    void RoomDiagram(int32 Column,bool bCamera);
    void LocateRoom(int32 Column,const FRoomEntry& Entry);
    void Dial(int32 Column,const FString& Caption,float Value,float Min,float Max,TFunction<void(float)> Commit,FName InputTag=NAME_None);
    void Timeline(int32 Column,const TArray<TPair<FString,float>>& Parts,float Marker=-1.f);
    void RenderEventList();
    void RenderForm(int32 Column, FName Table, FName Row);
    void RenderFields(int32 Column, const UStruct* Type, const FLookup& Resolve, FName Group=NAME_None);
    void References(int32 Column, FName Table, FName Row);
    void CopyControls(int32 Column, const FString& Caption, TFunction<void(FName)> OnCreate);
};
