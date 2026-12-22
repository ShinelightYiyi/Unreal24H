#include "AuthoringSnapshot.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Model/ShiftData.h"
#include "Serialization/JsonSerializer.h"
#include "Sound/SoundBase.h"
#include "View/RoomProfile.h"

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
    auto HasLocalPaths = [](const FString& Json)
    {
        return Json.Contains(TEXT("/Game/")) || Json.Contains(TEXT("/Script/")) ||
            Json.Contains(TEXT("/Engine/")) || Json.Contains(FPaths::ProjectContentDir());
    };
    TestFalse(TEXT("No UE resource paths or local content directory"), HasLocalPaths(Original));

    TSharedPtr<FJsonObject> Baseline;
    if (!TestTrue(TEXT("Readable JSON"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Original), Baseline))) return false;
    TestTrue(TEXT("Versioned read-only export"), Baseline->GetBoolField(TEXT("readOnly")) &&
        Baseline->GetNumberField(TEXT("formatVersion")) == 3 && !Baseline->HasField(TEXT("room")) &&
        Baseline->GetNumberField(TEXT("rulesVersion")) == Source->RulesVersion);
    const auto Schema = Baseline->GetObjectField(TEXT("schema"));
    const auto Actions = Schema->GetObjectField(TEXT("Actions"));
    const auto Food = Actions->GetObjectField(TEXT("Cost"))->GetObjectField(TEXT("fields"))->GetObjectField(TEXT("Satiety"));
    TestTrue(TEXT("Half-point values exported as numbers with a step"),
        Food->GetStringField(TEXT("type"))==TEXT("number") && Food->GetNumberField(TEXT("step"))==.5 &&
        Baseline->GetObjectField(TEXT("settings"))->GetObjectField(TEXT("HourlyCost"))->GetNumberField(TEXT("Water"))==Source->HourlyCost.Water);
    TestEqual(TEXT("Item grants use the inventory table"),
        Schema->GetObjectField(TEXT("Events"))->GetObjectField(TEXT("GrantItem"))->GetStringField(TEXT("targetTable")), FString(TEXT("Items")));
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
    CheckRows(TEXT("Items"), Source->Items);

    const auto Graph = Baseline->GetObjectField(TEXT("caseGraph"));
    if (!TestTrue(TEXT("Versioned author-only graph"), Graph.IsValid() &&
        Graph->GetNumberField(TEXT("version")) == 2 && Graph->GetBoolField(TEXT("authorOnly")))) return false;
    TestTrue(TEXT("Graph diagnostics are exported"), Graph->HasField(TEXT("warnings")) &&
        Graph->GetArrayField(TEXT("errors")).IsEmpty());
    const auto& Leads=Graph->GetArrayField(TEXT("leads"));
    int32 Total=0;
    for (const auto& Scene:Source->CaseRules.Scenes) Total+=Scene.LeadCount;
    TestTrue(TEXT("Complete derived plan for the fixed seed"),Graph->HasField(TEXT("plan")) &&
        Graph->GetNumberField(TEXT("seed"))==Source->EventRules.FixedSeed && Leads.Num()==Total && Total>0);
    const auto Ids=Source->CaseClueIds();
    for (const auto& Value:Leads)
    {
        const auto Row=Value->AsObject();
        TestTrue(TEXT("Generated lead can be delivered and matched"),Ids.Contains(FName(*Row->GetStringField(TEXT("id")))) &&
            !Row->GetStringField(TEXT("body")).IsEmpty() && !Row->GetArrayField(TEXT("matches")).IsEmpty());
    }
    auto* Paper = Draft->Events->FindRow<FDeskEventRow>("EVT_PRINT_03", TEXT("Snapshot"));
    if (!TestNotNull(TEXT("Printer event"), Paper)) return false;
    Paper->Message = TEXT("纸联\n“第二页”");
    Paper->GrantItem = "Bottle";
    Paper->TriggerCost.Water = .5f;
    Paper->Choices = {TEXT("TakeSheet"), TEXT("CallDuty")};
    auto& Thread = Draft->EventRules.Threads.AddDefaulted_GetRef();
    Thread.Id = "SnapshotThread";
    Thread.Chance = 65;
    auto& Variable = Draft->StoryVariables.AddDefaulted_GetRef();
    Variable.Id = "SnapshotProgress";
    Variable.Type = EStoryType::Enum;
    Variable.Choices = {TEXT("初识"),TEXT("信任")};
    Variable.Initial = TEXT("初识");
    Paper->Plan.Thread = Thread.Id;
    Paper->Plan.RequireEvent = "Static";
    Paper->Plan.ExcludeEvents = {"Voice"};
    Paper->Conditions.SetNum(2);
    Paper->Conditions[0].Source = EStorySource::Variable;
    Paper->Conditions[0].Key = Variable.Id;
    Paper->Conditions[0].Value = Variable.Initial;
    Paper->Conditions[1].Source = EStorySource::Stock;
    Paper->Conditions[1].Key = "Bottle";
    Paper->Changes.SetNum(1);
    Paper->Changes[0].Key = Variable.Id;
    Paper->Changes[0].Value = TEXT("信任");
    Draft->CaseRules.Scenes[0].Label=TEXT("新区电厂");
    TSharedPtr<FJsonObject> Edited;
    if (!TestTrue(TEXT("Readable edited draft"), FJsonSerializer::Deserialize(
        TJsonReaderFactory<>::Create(AuthoringSnapshot::Export(*Draft)), Edited))) return false;
    TestTrue(TEXT("Content revision changes"), Edited->GetStringField(TEXT("revision")) != Baseline->GetStringField(TEXT("revision")));
    const auto Changed=Edited->GetObjectField(TEXT("caseGraph"));
    TestTrue(TEXT("Generated text follows the editable scene"),Changed->GetArrayField(TEXT("leads")).Num()>0 &&
        Changed->GetArrayField(TEXT("leads"))[0]->AsObject()->GetStringField(TEXT("body")).Contains(TEXT("新区电厂")));
    const auto& Events = Edited->GetObjectField(TEXT("tables"))->GetArrayField(TEXT("Events"));
    const int32 Index = Draft->Events->GetRowNames().IndexOfByKey(FName(TEXT("EVT_PRINT_03")));
    if (!TestTrue(TEXT("Printer row retained"), Events.IsValidIndex(Index))) return false;
    const auto Fields = Events[Index]->AsObject()->GetObjectField(TEXT("fields"));
    const auto Config = Edited->GetObjectField(TEXT("settings"));
    const auto Schedule = Config->GetObjectField(TEXT("EventRules"));
    const auto& Variables = Config->GetArrayField(TEXT("StoryVariables"));
    const auto& Conditions = Fields->GetArrayField(TEXT("Conditions"));
    const auto& Changes = Fields->GetArrayField(TEXT("Changes"));
    TestTrue(TEXT("Nested schedule and story arrays preserve member values"),
        Schedule->GetArrayField(TEXT("Periods")).Num()==4 && !Schedule->GetArrayField(TEXT("Threads")).IsEmpty() &&
        Schedule->GetArrayField(TEXT("Threads")).Last()->AsObject()->GetNumberField(TEXT("Chance"))==65 &&
        !Variables.IsEmpty() && Variables.Last()->AsObject()->GetArrayField(TEXT("Choices")).Num()==2 &&
        Conditions.Num()==2 && Conditions[1]->AsObject()->GetStringField(TEXT("Source"))==TEXT("Stock") &&
        Changes.Num()==1 && Changes[0]->AsObject()->GetStringField(TEXT("Value"))==TEXT("信任"));
    TestEqual(TEXT("Multiline author text"), Fields->GetStringField(TEXT("Message")), Paper->Message);
    TestTrue(TEXT("Half costs and event item grants survive export"),
        Fields->GetObjectField(TEXT("TriggerCost"))->GetNumberField(TEXT("Water"))==.5 &&
        Fields->GetStringField(TEXT("GrantItem"))==TEXT("Bottle"));
    const auto& Choices = Fields->GetArrayField(TEXT("Choices"));
    TestTrue(TEXT("Original choice order"), Choices.Num() == 2 && Choices[0]->AsString() == TEXT("TakeSheet") &&
        Choices[1]->AsString() == TEXT("CallDuty"));

    auto HasReference = [&](FName Table, FName Row, const FString& Expected)
    {
        return AuthoringSnapshot::References(*Draft, Table, Row).ContainsByPredicate(
            [&](const FString& Reference) { return Reference.Contains(Expected); });
    };
    const auto Cases=Baseline->GetObjectField(TEXT("settings"))->GetObjectField(TEXT("CaseRules"));
    TestTrue(TEXT("Authored case rules are portable; generated identities are absent"),
        Cases->GetArrayField(TEXT("Scenes")).Num()==Source->CaseRules.Scenes.Num() &&
        Cases->GetArrayField(TEXT("Names")).Num()==Source->CaseRules.Names.Num() &&
        !Cases->HasField(TEXT("CasePlan")) && HasReference("Traits","Night",TEXT("CaseRules.Scenes[0].Fixed[0]")) &&
        HasReference("Scenes","Plant",TEXT("TakeSheet · LeadScene")));
    TestTrue(TEXT("Event links to option"), HasReference("Options", "TakeSheet", TEXT("EVT_PRINT_03 · Choices[0]")));
    TestTrue(TEXT("Task links, exclusions, and source-dependent keys are indexed"),
        HasReference("Threads", Thread.Id, TEXT("Plan.Thread")) &&
        HasReference("Events", "Static", TEXT("Plan.RequireEvent")) &&
        HasReference("Events", "Voice", TEXT("Plan.ExcludeEvents[0]")) &&
        HasReference("StoryVariables", Variable.Id, TEXT("Conditions[0].Key")) &&
        HasReference("StoryVariables", Variable.Id, TEXT("Changes[0].Key")) &&
        HasReference("Items", "Bottle", TEXT("Conditions[1].Key")));
    TestTrue(TEXT("Option links to action"), HasReference("Actions", "TakeSheet", TEXT("TakeSheet · Action")));
    TestFalse(TEXT("Same ID in different tables is not the same row"), HasReference("Actions", "TakeSheet", TEXT("Choices")));
    TestTrue(TEXT("Nested prize"), HasReference("Items", Draft->Quiz.Prize, TEXT("Quiz.Prize")));
    TestTrue(TEXT("Item usage includes passive devices and trigger awards"),
        HasReference("Items","MindGauge",TEXT("TakeSheet · GrantItem")) &&
        HasReference("Items","Bottle",TEXT("EVT_PRINT_03 · GrantItem")));
    TestTrue(TEXT("Generated lead dependency"),HasReference("Clues","Case.Plant.Trace.1",TEXT("Voice · RequireClue")));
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

    auto* Room = URoomProfile::LoadDefault();
    if (!TestNotNull(TEXT("Default room profile"), Room) ||
        !TestTrue(TEXT("Room has hotspots, cameras and cues"), !Room->Hotspots.IsEmpty() &&
            !Room->Transitions.IsEmpty() && !Room->Cues.IsEmpty())) return false;
    const FString Paired = AuthoringSnapshot::Export(*Source, Room);
    TSharedPtr<FJsonObject> Full;
    if (!TestTrue(TEXT("Version 2 adds a room object"), FJsonSerializer::Deserialize(
        TJsonReaderFactory<>::Create(Paired), Full) && Full->GetNumberField(TEXT("formatVersion")) == 3 &&
        Full->GetBoolField(TEXT("readOnly")) && Full->HasTypedField<EJson::Object>(TEXT("room")))) return false;
    TestFalse(TEXT("Default room is portable"), HasLocalPaths(Paired));
    const auto Space = Full->GetObjectField(TEXT("room"));
    TestTrue(TEXT("Space, camera, lighting and presentation come from the asset"),
        Space->GetArrayField(TEXT("Hotspots")).Num() == Room->Hotspots.Num() &&
        Space->GetArrayField(TEXT("Panels")).Num() == Room->Panels.Num() &&
        Space->GetArrayField(TEXT("Transitions")).Num() == Room->Transitions.Num() &&
        Space->GetObjectField(TEXT("Lighting"))->HasField(TEXT("MainScale")) &&
        Space->GetObjectField(TEXT("EventStations"))->Values.Num() == Room->EventStations.Num() &&
        Space->GetObjectField(TEXT("Cues"))->Values.Num() == Room->Cues.Num());
    auto* RoomDraft = DuplicateObject<URoomProfile>(Room, GetTransientPackage());
    RoomDraft->bPreview = true;
    RoomDraft->PreviewCamera = TEXT("DraftOnlyCamera");
    TestTrue(TEXT("Duplication and preview state have no effect"), AuthoringSnapshot::Export(*Source, RoomDraft) == Paired);
    RoomDraft->Hotspots[0].Prompt += TEXT("（草稿）");
    RoomDraft->Transitions[0].BlendSeconds = .375f;
    auto& Added = RoomDraft->Cues.Add(TEXT("SnapshotTestCue"));
    Added.Sound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/Room/Signal.Signal")));
    Added.Clip = TSoftClassPtr<UPresentationClip>(FSoftObjectPath(TEXT("/Game/Room/BP_Cut.BP_Cut_C")));
    const FString Modified = AuthoringSnapshot::Export(*Source, RoomDraft);
    TSharedPtr<FJsonObject> ChangedRoom;
    if (!TestTrue(TEXT("Room draft JSON"), FJsonSerializer::Deserialize(
        TJsonReaderFactory<>::Create(Modified), ChangedRoom))) return false;
    TestFalse(TEXT("Soft references do not leak project paths"), HasLocalPaths(Modified));
    TestTrue(TEXT("Room edits alone update the content revision"), ChangedRoom->GetStringField(TEXT("revision")) !=
        Full->GetStringField(TEXT("revision")));
    const auto Values = ChangedRoom->GetObjectField(TEXT("room"));
    const auto Cue = Values->GetObjectField(TEXT("Cues"))->GetObjectField(TEXT("SnapshotTestCue"));
    TestTrue(TEXT("Draft preserves hotspot prompt, camera tuning and portable cue names"),
        Values->GetArrayField(TEXT("Hotspots"))[0]->AsObject()->GetStringField(TEXT("Prompt")) == RoomDraft->Hotspots[0].Prompt &&
        Values->GetArrayField(TEXT("Transitions"))[0]->AsObject()->GetNumberField(TEXT("BlendSeconds")) == .375 &&
        Cue->GetStringField(TEXT("Sound")) == TEXT("Signal") && Cue->GetStringField(TEXT("Clip")) == TEXT("BP_Cut_C"));
    RoomDraft->Cues.KeySort([](FName A, FName B) { return B.LexicalLess(A); });
    TestTrue(TEXT("Map order does not change export"), AuthoringSnapshot::Export(*Source, RoomDraft) == Modified);
    TestTrue(TEXT("Room asset unchanged"), AuthoringSnapshot::Export(*Source, Room) == Paired);
    return true;
}
#endif
