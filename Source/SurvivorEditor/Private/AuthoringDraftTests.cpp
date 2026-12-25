#include "AuthoringDraft.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/ScopeExit.h"
#include "UObject/ObjectSaveContext.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAuthoringDraftTest, "Survivor.Authoring.Draft",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAuthoringDraftTest::RunTest(const FString&)
{
    auto* Source = LoadObject<UShiftSettings>(nullptr, TEXT("/Game/Survivor/Data/DA_GameSettings.DA_GameSettings"));
    FAuthoringDraft Draft;
    FString Error;
    if (!TestTrue(TEXT("Load demo"), Draft.Load(Source, Error)) ||
        !TestNotNull(TEXT("Default option"), Source->Choice("TakeSheet"))) return false;
    const int32 OriginalHour = Source->Choice("TakeSheet")->FollowHour;
    TestTrue(TEXT("Entire graph detached"), Draft.Get() != Source && Draft.Get()->Options != Source->Options &&
        Draft.Get()->Events != Source->Events && Draft.Get()->Actions != Source->Actions &&
        Draft.Get()->Items != Source->Items && Draft.Get()->CaseRules.Scenes.GetData()!=Source->CaseRules.Scenes.GetData());
    TestFalse(TEXT("No-op creates no history"), Draft.Edit([](UShiftSettings&) {}));
    TestTrue(TEXT("Rules-only use keeps the room optional"), !Draft.Room() && !Draft.EditRoom([](URoomProfile&) {}));
    TestFalse(TEXT("Cannot rebind a live table"), Draft.Edit([&](UShiftSettings& D){ D.Items = Source->Items; }));
    TestFalse(TEXT("No undo yet"), Draft.CanUndo());
    Draft.Edit([](UShiftSettings& D)
    {
        auto& First = D.EventRules.Periods[0];
        First.Min = First.Min == 1 ? 2 : 1;
    });
    TestTrue(TEXT("Preview a nested scheduling edit, then discard it"),
        Draft.Diff().Num()==1 && Draft.Diff()[0].Contains(TEXT("EventRules.Periods[0].Min")) &&
        Draft.Undo() && !Draft.IsDirty());
    Draft.Edit([](UShiftSettings& D)
    {
        D.Options->FindRow<FDeskChoiceRow>("TakeSheet", TEXT("Test"))->FollowHour = 0;
    });
    TestTrue(TEXT("Diff identifies field"), Draft.Diff().Num() == 1 && Draft.Diff()[0].Contains(TEXT("TakeSheet.FollowHour")));
    TestFalse(TEXT("Invalid follow-up blocked by shared rules"), Draft.Validate().IsEmpty());
    TestEqual(TEXT("Production untouched"), Source->Choice("TakeSheet")->FollowHour, OriginalHour);
    TestTrue(TEXT("Undo restores baseline"), Draft.Undo() && !Draft.IsDirty());
    TestTrue(TEXT("Redo restores error"), Draft.Redo() && Draft.IsDirty());
    Draft.Undo();
    Draft.Edit([](UShiftSettings& D){ D.Events->RemoveRow("EVT_PRINT_03"); });
    TestTrue(TEXT("Delete tracked and redo branch discarded"), Draft.IsDirty() && !Draft.CanRedo());
    TestTrue(TEXT("Undo restores row"), Draft.Undo() && Draft.Get()->Event("EVT_PRINT_03") && !Draft.IsDirty());
    auto* Room = URoomProfile::LoadDefault();
    if (!TestNotNull(TEXT("Default room"),Room) || !TestTrue(TEXT("Load paired draft"),Draft.Load(Source,Error,Room)) ||
        !TestTrue(TEXT("Detached room"),Draft.Room() && Draft.Room()!=Room)) return false;
    TestFalse(TEXT("Room no-op creates no history"),Draft.EditRoom([](URoomProfile&) {}));
    auto Timing=[&](float Duration,float Delay,bool bValid){
        Draft.EditRoom([&](URoomProfile& R){R.HourDisplaySeconds=Duration; R.EventSoundDelay=Delay;});
        TestEqual(FString::Printf(TEXT("Hour display %.2f, event delay %.2f"),Duration,Delay),Draft.Validate().IsEmpty(),bValid);
        if (Draft.IsDirty()) TestTrue(TEXT("Undo both hour settings"),Draft.Undo() && !Draft.IsDirty());
    };
    Timing(.25f,.10f,true);
    Timing(.35f,.30f,true);
    Timing(5.f,4.95f,true);
    Timing(.24f,.10f,false);
    Timing(5.01f,.10f,false);
    Timing(.88f,.09f,false);
    Timing(.88f,.84f,false);
    const float Fade = Room->FadeOut;
    const int32 Seed = Source->Seed;
    Draft.EditRoom([](URoomProfile& R){ R.FadeOut = -1.f; });
    TestTrue(TEXT("Room validity blocks the whole draft"),!Draft.Validate().IsEmpty() && Room->FadeOut==Fade);
    Draft.Edit([](UShiftSettings& D){ D.Seed = D.Seed == 0 ? 1 : 0; });
    TestTrue(TEXT("Undo gameplay leaves the room edit"),Draft.Undo() && Draft.Get()->Seed==Seed && Draft.Room()->FadeOut==-1.f);
    TestTrue(TEXT("Undo room returns to the starting pair"),Draft.Undo() && !Draft.IsDirty() && Draft.Room()->FadeOut==Fade);
    TestTrue(TEXT("Redo interleaved revisions"),Draft.Redo() && Draft.Redo() &&
        Draft.Get()->Seed!=Seed && Draft.Room()->FadeOut==-1.f);
    if (!TestTrue(TEXT("Reload without room clears its history"),Draft.Load(Source,Error) && !Draft.Room() &&
        !Draft.IsDirty() && !Draft.CanUndo())) return false;
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAuthoringSaveTest, "Survivor.Authoring.IsolatedSave",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAuthoringSaveTest::RunTest(const FString&)
{
    auto* Source = LoadObject<UShiftSettings>(nullptr, TEXT("/Game/Survivor/Data/DA_GameSettings.DA_GameSettings"));
    auto* RoomSource = URoomProfile::LoadDefault();
    if (!TestNotNull(TEXT("Demo settings"), Source) || !TestTrue(TEXT("Valid demo"), Source->CheckRules().IsEmpty()) ||
        !TestNotNull(TEXT("Demo room"), RoomSource) ||
        !TestTrue(TEXT("Demo hotspot and cue"), !RoomSource->Hotspots.IsEmpty() && !RoomSource->Cues.IsEmpty()) ||
        !TestNotNull(TEXT("Default event"), Source->Event("EVT_PRINT_03")) ||
        !TestNotNull(TEXT("Default option"), Source->Choice("TakeSheet"))) return false;

    // Use UE's fixture mount convention. A custom root outside AutomationTransientDir
    // would queue ordinary content validation after the fixture has been unmounted.
    const FString Id = FGuid::NewGuid().ToString();
    const FString Root = TEXT("/SurvivorTest") + Id + TEXT("/");
    const FString Dir = FPaths::AutomationTransientDir() / TEXT("SurvivorAuthoring") / Id + TEXT("/");
    if (!FPackageName::RegisterMountPoint(Root, Dir)) return false;
    TArray<UObject*> Created;
    ON_SCOPE_EXIT
    {
        for (UObject* Asset : Created)
        {
            Asset->ClearFlags(RF_Standalone);
            Asset->GetPackage()->SetDirtyFlag(false);
            IFileManager::Get().Delete(*(Dir + Asset->GetName() + TEXT(".uasset")));
        }
        FPackageName::UnRegisterMountPoint(Root, Dir);
        IFileManager::Get().DeleteDirectory(*Dir, false, false);
    };
    auto Copy = [&]<typename T>(T* Asset)
    {
        UPackage* Package = CreatePackage(*(Root + Asset->GetName()));
        T* Result = DuplicateObject<T>(Asset, Package, Asset->GetFName());
        Result->SetFlags(RF_Public | RF_Standalone);
        Created.Add(Result);
        return Result;
    };
    auto Save = [&](UObject* Asset)
    {
        FSavePackageArgs Args;
        Args.TopLevelFlags = RF_Public | RF_Standalone;
        return Asset->GetPackage()->GetName().StartsWith(Root) &&
            UPackage::SavePackage(Asset->GetPackage(), Asset, *(Dir + Asset->GetName() + TEXT(".uasset")), Args);
    };
    UShiftSettings* Live = Copy(Source);
    for (auto* Ref : {&Live->Items, &Live->Actions, &Live->Events, &Live->Options})
    {
        *Ref = Copy(Ref->Get());
        if (!TestTrue(TEXT("Persist temporary table"), Save(Ref->Get()))) return false;
    }
    if (!TestTrue(TEXT("Persist temporary DA"), Save(Live))) return false;
    URoomProfile* LiveRoom = Copy(RoomSource);
    if (!TestTrue(TEXT("Persist temporary room"),Save(LiveRoom))) return false;

    FAuthoringDraft Draft;
    FString Error;
    if (!TestTrue(TEXT("Read temporary copies"), Draft.Load(Live, Error, LiveRoom))) return false;
    const FName Cue = LiveRoom->Cues.CreateConstIterator().Key();
    const bool bInitiallySkippable = LiveRoom->Cues.FindChecked(Cue).bSkippable;
    const float InitialFade = LiveRoom->FadeOut;
    const float NewFade = InitialFade==.15f ? .2f : .15f;
    const FString OldPrompt = LiveRoom->Hotspots[0].Prompt;
    const int32 InitialSeed = Live->Seed;
    const int32 InitialHour = Live->Choice("TakeSheet")->FollowHour;
    const int32 NewHour = InitialHour == 5 ? 6 : 5;
    auto* OriginalTable = Live->Options.Get();
    const auto* OriginalRow = Live->Choice("TakeSheet");
    Draft.Edit([&](UShiftSettings& D)
    {
        D.Seed++;
        auto& Variable = D.StoryVariables.AddDefaulted_GetRef();
        Variable.Id = "IsolatedCounter";
        Variable.Label = TEXT("测试计数");
        auto& Result = D.Options->FindRow<FDeskChoiceRow>("TakeSheet", TEXT("Test"))->Changes.AddDefaulted_GetRef();
        Result.Key = Variable.Id;
        Result.Value = TEXT("2");
        FSupplyRow Item = *D.Item(D.RewardItem);
        Item.Initial = Item.InBag = 0;
        D.Items->AddRow("IsolatedItem", Item);
        D.Actions->FindRow<FDeskActionRow>("Rest", TEXT("Test"))->Label += TEXT("测试");
        D.CaseRules.Scenes[0].Activities[0].Action+=TEXT("测试");
        D.Events->FindRow<FDeskEventRow>("EVT_PRINT_03", TEXT("Test"))->Title += TEXT("测试");
        D.Options->FindRow<FDeskChoiceRow>("TakeSheet", TEXT("Test"))->FollowHour = NewHour;
    });
    Draft.EditRoom([&](URoomProfile& R)
    {
        R.FadeOut = NewFade;
        R.Hotspots[0].Prompt += TEXT("测试");
        R.Cues.FindChecked(Cue).bSkippable = !bInitiallySkippable;
    });
    const auto Changes = Draft.Diff();
    TestTrue(TEXT("Diff pinpoints room fields in arrays and maps"),
        Changes.ContainsByPredicate([](const FString& Line){return Line.Contains(TEXT("Hotspots[0].Prompt"));}) &&
        Changes.ContainsByPredicate([&](const FString& Line){return Line.Contains(Cue.ToString()+TEXT(".bSkippable"));}));
    Draft.Edit([](UShiftSettings& D){ D.EndHour = 0; });
    TestFalse(TEXT("Invalid draft rejected"), Draft.Apply(Error));
    Draft.Undo();
    Live->Actions->GetPackage()->SetDirtyFlag(true);
    TestFalse(TEXT("Unsaved edit on related package rejected"), Draft.Apply(Error));
    Live->Actions->GetPackage()->SetDirtyFlag(false);
    Live->Seed++;
    TestFalse(TEXT("External in-memory change rejected"), Draft.Apply(Error));
    Live->Seed = InitialSeed;
    LiveRoom->FadeOut = NewFade;
    TestFalse(TEXT("External room edit blocks a mixed save"),Draft.Apply(Error));
    LiveRoom->FadeOut = InitialFade;

    // Simulate an editor changing a later table after both settings packages have been saved.
    bool bForcedConflict = false;
    const auto Handle = UPackage::PackageSavedWithContextEvent.AddLambda(
        [&](const FString&, UPackage* Package, FObjectPostSaveContext)
        {
            if (Package == LiveRoom->GetPackage())
            {
                bForcedConflict = true;
                OriginalTable->GetPackage()->SetDirtyFlag(true);
            }
        });
    const bool bApplied = Draft.Apply(Error);
    UPackage::PackageSavedWithContextEvent.Remove(Handle);
    TestTrue(TEXT("Room package was saved before the conflict"), bForcedConflict);
    TestFalse(TEXT("Partial save rejected"), bApplied);
    TestTrue(TEXT("Rolled back memory, kept draft"), Live->Seed == InitialSeed && !Live->Item("IsolatedItem") && Draft.IsDirty());
    TestTrue(TEXT("Room rollback preserved live values and pending edits"),
        LiveRoom->FadeOut==InitialFade && LiveRoom->Hotspots[0].Prompt==OldPrompt &&
        LiveRoom->Cues.FindChecked(Cue).bSkippable==bInitiallySkippable && Draft.Room()->FadeOut==NewFade);
    OriginalTable->GetPackage()->SetDirtyFlag(false);
    if (!Draft.Apply(Error))
    {
        AddError(TEXT("Read-back after rollback failed: ") + Error);
        return false;
    }
    TestTrue(TEXT("Readback clean, table identity and current row pointer preserved"),
        !Draft.IsDirty() && Live->Seed == InitialSeed + 1 && Live->Options == OriginalTable &&
        Live->Choice("TakeSheet") == OriginalRow && Live->Choice("TakeSheet")->FollowHour == NewHour);
    FAuthoringDraft Reopened;
    TestTrue(TEXT("Reopen all six tables and both settings packages"), Reopened.Load(Live, Error, LiveRoom) && !Reopened.IsDirty() &&
        Reopened.Room()->FadeOut==NewFade && Reopened.Room()->Hotspots[0].Prompt==OldPrompt+TEXT("测试") &&
        Reopened.Room()->Cues.FindChecked(Cue).bSkippable!=bInitiallySkippable &&
        Reopened.Validate().IsEmpty() && Reopened.Get()->Item("IsolatedItem") &&
        Reopened.Get()->StoryVariables.Last().Id == "IsolatedCounter" &&
        Reopened.Get()->Choice("TakeSheet")->Changes.Last().Key == "IsolatedCounter" &&
        Reopened.Get()->Event("EVT_PRINT_03")->Title.EndsWith(TEXT("测试")));
    TestTrue(TEXT("Undo after apply creates only a room diff"), Draft.Undo() && Draft.IsDirty() &&
        Draft.Get()->Seed==InitialSeed+1 && Draft.Room()->FadeOut==InitialFade);
    Live->Seed++;
    if (!TestTrue(TEXT("External write to temporary DA"), Save(Live))) return false;
    Live->Seed--;
    TestFalse(TEXT("Disk-only change rejected"), Draft.Apply(Error));
    TestEqual(TEXT("Real DA untouched"), Source->Seed, InitialSeed);
    TestEqual(TEXT("Real table untouched"), Source->Choice("TakeSheet")->FollowHour, InitialHour);
    TestTrue(TEXT("Real room untouched"),RoomSource->FadeOut==InitialFade &&
        RoomSource->Hotspots[0].Prompt==OldPrompt && RoomSource->Cues.FindChecked(Cue).bSkippable==bInitiallySkippable);
    return true;
}
#endif
