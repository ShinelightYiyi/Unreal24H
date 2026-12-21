#include "AuthoringSnapshot.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Model/ShiftData.h"
#include "Serialization/JsonSerializer.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAuthoringSnapshotTest, "Survivor.Authoring.Snapshot",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAuthoringSnapshotTest::RunTest(const FString&)
{
    auto* Source = LoadObject<UShiftSettings>(nullptr, TEXT("/Game/Survivor/Data/DA_GameSettings.DA_GameSettings"));
    if (!TestNotNull(TEXT("Demo settings"), Source) ||
        !TestTrue(TEXT("Valid demo configuration"), Source->CheckRules().IsEmpty())) return false;

    auto* Draft = DuplicateObject<UShiftSettings>(Source, GetTransientPackage());
    Draft->Events = DuplicateObject<UDataTable>(Source->Events, Draft);
    const FString Original = AuthoringSnapshot::Export(*Source);
    TestTrue(TEXT("Duplicated assets have identical portable content"), Original == AuthoringSnapshot::Export(*Draft));
    TestFalse(TEXT("No UE resource paths or local content directory"),
        Original.Contains(TEXT("/Game/")) || Original.Contains(TEXT("/Script/")) ||
        Original.Contains(TEXT("/Engine/Transient")) || Original.Contains(FPaths::ProjectContentDir()));

    TSharedPtr<FJsonObject> Baseline;
    if (!TestTrue(TEXT("Readable JSON"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Original), Baseline))) return false;
    TestTrue(TEXT("Versioned read-only export"), Baseline->GetBoolField(TEXT("readOnly")) &&
        Baseline->GetNumberField(TEXT("formatVersion")) == 1 &&
        Baseline->GetNumberField(TEXT("rulesVersion")) == Source->RulesVersion);
    const auto Schema = Baseline->GetObjectField(TEXT("schema"));
    const auto Actions = Schema->GetObjectField(TEXT("Actions"));
    TestFalse(TEXT("Retired compatibility field"), Actions->GetObjectField(TEXT("bStrenuous"))->GetBoolField(TEXT("editable")));
    const auto Hours = Actions->GetObjectField(TEXT("Verb"))->GetObjectField(TEXT("allowedHours"));
    TestTrue(TEXT("Duration capabilities come from the model"), Hours->GetArrayField(TEXT("Rest")).Num() == 1 &&
        Hours->GetArrayField(TEXT("Option")).Num() == 2);
    const auto Chance = Schema->GetObjectField(TEXT("Events"))->GetObjectField(TEXT("Chance"));
    TestTrue(TEXT("Numeric bounds and units"), Chance->GetNumberField(TEXT("max")) == 100 &&
        Chance->GetStringField(TEXT("unit")) == TEXT("percent"));
    const auto Tables = Baseline->GetObjectField(TEXT("tables"));
    auto CheckRows = [&](const TCHAR* Table, const UDataTable* Data)
    {
        const auto& Rows = Tables->GetArrayField(Table);
        const auto Names = Data->GetRowNames();
        if (!TestEqual(Table, Rows.Num(), Names.Num())) return;
        for (int32 Index = 0; Index < Names.Num(); ++Index)
            TestEqual(Table, Rows[Index]->AsObject()->GetStringField(TEXT("id")), Names[Index].ToString());
    };
    CheckRows(TEXT("Events"), Source->Events);
    CheckRows(TEXT("Options"), Source->Options);
    CheckRows(TEXT("Actions"), Source->Actions);
    CheckRows(TEXT("Characters"), Source->Characters);
    CheckRows(TEXT("Clues"), Source->Clues);
    CheckRows(TEXT("Items"), Source->Items);

    auto* Paper = Draft->Events->FindRow<FDeskEventRow>("EVT_PRINT_03", TEXT("Snapshot"));
    if (!TestNotNull(TEXT("Printer event"), Paper)) return false;
    Paper->Message = TEXT("纸联\n“第二页”");
    Paper->Choices = {TEXT("TakeSheet"), TEXT("CallDuty")};
    Draft->HourlyClues = {NAME_None, TEXT("Boots")};
    TSharedPtr<FJsonObject> Edited;
    if (!TestTrue(TEXT("Readable edited draft"), FJsonSerializer::Deserialize(
        TJsonReaderFactory<>::Create(AuthoringSnapshot::Export(*Draft)), Edited))) return false;
    TestTrue(TEXT("Content revision changes"), Edited->GetStringField(TEXT("revision")) != Baseline->GetStringField(TEXT("revision")));
    const auto& Clues = Edited->GetObjectField(TEXT("settings"))->GetArrayField(TEXT("HourlyClues"));
    TestTrue(TEXT("Null occupies its original slot"), Clues.Num() == 2 && Clues[0]->IsNull() && Clues[1]->AsString() == TEXT("Boots"));
    const auto& Events = Edited->GetObjectField(TEXT("tables"))->GetArrayField(TEXT("Events"));
    const int32 Index = Draft->Events->GetRowNames().IndexOfByKey(FName(TEXT("EVT_PRINT_03")));
    if (!TestTrue(TEXT("Printer row retained"), Events.IsValidIndex(Index))) return false;
    const auto Fields = Events[Index]->AsObject()->GetObjectField(TEXT("fields"));
    TestEqual(TEXT("Multiline author text"), Fields->GetStringField(TEXT("Message")), Paper->Message);
    const auto& Choices = Fields->GetArrayField(TEXT("Choices"));
    TestTrue(TEXT("Original choice order"), Choices.Num() == 2 && Choices[0]->AsString() == TEXT("TakeSheet") &&
        Choices[1]->AsString() == TEXT("CallDuty"));

    auto HasReference = [&](FName Table, FName Row, const FString& Expected)
    {
        return AuthoringSnapshot::References(*Draft, Table, Row).ContainsByPredicate(
            [&](const FString& Reference) { return Reference.Contains(Expected); });
    };
    TestTrue(TEXT("Event links to option"), HasReference("Options", "TakeSheet", TEXT("EVT_PRINT_03 · Choices[0]")));
    TestTrue(TEXT("Option links to action"), HasReference("Actions", "TakeSheet", TEXT("TakeSheet · Action")));
    TestFalse(TEXT("Same ID in different tables is not the same row"), HasReference("Actions", "TakeSheet", TEXT("Choices")));
    TestTrue(TEXT("Nested prize"), HasReference("Items", Draft->Quiz.Prize, TEXT("Quiz.Prize")));
    TestTrue(TEXT("Indexed briefing"), HasReference("Clues", "Boots", TEXT("HourlyClues[1]")));
    TestTrue(TEXT("References are included in the document"), Edited->GetArrayField(TEXT("references")).ContainsByPredicate(
        [](const TSharedPtr<FJsonValue>& Value)
        {
            const auto Link = Value->AsObject();
            return Link->GetStringField(TEXT("sourceId")) == TEXT("EVT_PRINT_03") &&
                Link->GetStringField(TEXT("targetTable")) == TEXT("Options") &&
                Link->GetStringField(TEXT("targetId")) == TEXT("TakeSheet") &&
                Link->GetStringField(TEXT("field")) == TEXT("Choices[0]");
        }));
    TestTrue(TEXT("Export never edits the source"), Original == AuthoringSnapshot::Export(*Source));
    return true;
}
#endif
