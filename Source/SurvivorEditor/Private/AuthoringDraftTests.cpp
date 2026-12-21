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
        Draft.Get()->Items != Source->Items && Draft.Get()->Characters != Source->Characters &&
        Draft.Get()->Clues != Source->Clues);
    TestFalse(TEXT("No-op creates no history"), Draft.Edit([](UShiftSettings&) {}));
    TestFalse(TEXT("Cannot rebind a live table"), Draft.Edit([&](UShiftSettings& D){ D.Items = Source->Items; }));
    TestFalse(TEXT("No undo yet"), Draft.CanUndo());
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
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAuthoringSaveTest, "Survivor.Authoring.IsolatedSave",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAuthoringSaveTest::RunTest(const FString&)
{
    auto* Source = LoadObject<UShiftSettings>(nullptr, TEXT("/Game/Survivor/Data/DA_GameSettings.DA_GameSettings"));
    if (!TestNotNull(TEXT("Demo settings"), Source) || !TestTrue(TEXT("Valid demo"), Source->CheckRules().IsEmpty()) ||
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
    for (auto* Ref : {&Live->Items, &Live->Actions, &Live->Characters, &Live->Clues, &Live->Events, &Live->Options})
    {
        *Ref = Copy(Ref->Get());
        if (!TestTrue(TEXT("Persist temporary table"), Save(Ref->Get()))) return false;
    }
    if (!TestTrue(TEXT("Persist temporary DA"), Save(Live))) return false;

    FAuthoringDraft Draft;
    FString Error;
    if (!TestTrue(TEXT("Read temporary copies"), Draft.Load(Live, Error))) return false;
    const int32 InitialSeed = Live->Seed;
    const int32 InitialHour = Live->Choice("TakeSheet")->FollowHour;
    const int32 NewHour = InitialHour == 5 ? 6 : 5;
    auto* OriginalTable = Live->Options.Get();
    const auto* OriginalRow = Live->Choice("TakeSheet");
    Draft.Edit([&](UShiftSettings& D)
    {
        D.Seed++;
        FSupplyRow Item = *D.Item(D.RewardItem);
        Item.Initial = Item.InBag = 0;
        D.Items->AddRow("IsolatedItem", Item);
        D.Actions->FindRow<FDeskActionRow>("Rest", TEXT("Test"))->Label += TEXT("测试");
        D.Characters->FindRow<FPersonRow>(D.Characters->GetRowNames()[0], TEXT("Test"))->Tags.Add(TEXT("临时标签"));
        D.Clues->FindRow<FCaseClueRow>(D.BagClue, TEXT("Test"))->Body += TEXT("\n材料");
        D.Events->FindRow<FDeskEventRow>("EVT_PRINT_03", TEXT("Test"))->Title += TEXT("测试");
        D.Options->FindRow<FDeskChoiceRow>("TakeSheet", TEXT("Test"))->FollowHour = NewHour;
    });
    Draft.Edit([](UShiftSettings& D){ D.EndHour = 0; });
    TestFalse(TEXT("Invalid draft rejected"), Draft.Apply(Error));
    Draft.Undo();
    Live->Actions->GetPackage()->SetDirtyFlag(true);
    TestFalse(TEXT("Unsaved edit on related package rejected"), Draft.Apply(Error));
    Live->Actions->GetPackage()->SetDirtyFlag(false);
    Live->Seed++;
    TestFalse(TEXT("External in-memory change rejected"), Draft.Apply(Error));
    Live->Seed = InitialSeed;

    // Simulate an editor changing the next table while the first package is being saved.
    bool bForcedConflict = false;
    const auto Handle = UPackage::PackageSavedWithContextEvent.AddLambda(
        [&](const FString&, UPackage* Package, FObjectPostSaveContext)
        {
            if (Package == Live->GetPackage())
            {
                bForcedConflict = true;
                OriginalTable->GetPackage()->SetDirtyFlag(true);
            }
        });
    const bool bApplied = Draft.Apply(Error);
    UPackage::PackageSavedWithContextEvent.Remove(Handle);
    TestTrue(TEXT("First package was saved before the conflict"), bForcedConflict);
    TestFalse(TEXT("Partial save rejected"), bApplied);
    TestTrue(TEXT("Rolled back memory, kept draft"), Live->Seed == InitialSeed && !Live->Item("IsolatedItem") && Draft.IsDirty());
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
    TestTrue(TEXT("Reopen all six tables and DA"), Reopened.Load(Live, Error) && !Reopened.IsDirty() &&
        Reopened.Validate().IsEmpty() && Reopened.Get()->Item("IsolatedItem") &&
        Reopened.Get()->Event("EVT_PRINT_03")->Title.EndsWith(TEXT("测试")));
    TestTrue(TEXT("Undo after apply creates a new diff"), Draft.Undo() && Draft.IsDirty());
    Live->Seed++;
    if (!TestTrue(TEXT("External write to temporary DA"), Save(Live))) return false;
    Live->Seed--;
    TestFalse(TEXT("Disk-only change rejected"), Draft.Apply(Error));
    TestEqual(TEXT("Real DA untouched"), Source->Seed, InitialSeed);
    TestEqual(TEXT("Real table untouched"), Source->Choice("TakeSheet")->FollowHour, InitialHour);
    return true;
}
#endif
