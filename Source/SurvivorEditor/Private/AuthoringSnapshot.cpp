#include "AuthoringSnapshot.h"

#include "AuthoringCase.h"
#include "Dom/JsonObject.h"
#include "Misc/SecureHash.h"
#include "Model/ShiftData.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/EnumProperty.h"
#include "UObject/UnrealType.h"
#include "View/RoomProfile.h"

namespace AuthoringSnapshot
{
namespace
{
    using FObject = TSharedRef<FJsonObject>;
    using FValues = TArray<TSharedPtr<FJsonValue>>;

    const TCHAR* EdgeKind(AuthoringCase::EKind Kind)
    {
        using AuthoringCase::EKind;
        switch (Kind)
        {
        case EKind::Bag: return TEXT("Bag");
        case EKind::Hourly: return TEXT("Hourly");
        case EKind::Verify: return TEXT("Verify");
        case EKind::Search: return TEXT("Search");
        case EKind::Locker: return TEXT("Locker");
        case EKind::Require: return TEXT("Require");
        case EKind::Grant: return TEXT("Grant");
        case EKind::Choice: return TEXT("Choice");
        case EKind::Callback: return TEXT("Callback");
        case EKind::Match: return TEXT("Match");
        case EKind::Support: return TEXT("Support");
        }
        checkNoEntry();
        return TEXT("Unknown");
    }

    // Author-only projection of the same graph used by the editor. Keep it outside the content revision.
    FObject CaseGraph(const UShiftSettings& Settings)
    {
        auto Graph = AuthoringCase::Build(Settings);
        const FObject Result = MakeShared<FJsonObject>();
        Result->SetNumberField(TEXT("version"), 1);
        Result->SetBoolField(TEXT("authorOnly"), true);
        FValues Edges;
        for (const auto& Edge : Graph.Edges)
        {
            const FObject Item = MakeShared<FJsonObject>();
            Item->SetStringField(TEXT("kind"), EdgeKind(Edge.Kind));
            Item->SetStringField(TEXT("clue"), Edge.Clue.ToString());
            if (!Edge.Person.IsNone()) Item->SetStringField(TEXT("person"), Edge.Person.ToString());
            if (!Edge.Event.IsNone()) Item->SetStringField(TEXT("event"), Edge.Event.ToString());
            if (!Edge.Option.IsNone()) Item->SetStringField(TEXT("option"), Edge.Option.ToString());
            if (Edge.Hour >= 0) Item->SetNumberField(TEXT("hour"), Edge.Hour);
            Edges.Add(MakeShared<FJsonValueObject>(Item));
        }
        Result->SetArrayField(TEXT("edges"), Edges);

        Graph.SourceGroups.KeySort(FNameLexicalLess());
        FValues Groups;
        for (auto& Pair : Graph.SourceGroups)
        {
            Pair.Value.Sort(FNameLexicalLess());
            FValues Clues;
            for (const FName Id : Pair.Value) Clues.Add(MakeShared<FJsonValueString>(Id.ToString()));
            const FObject Group = MakeShared<FJsonObject>();
            Group->SetStringField(TEXT("sourceId"), Pair.Key.ToString());
            Group->SetArrayField(TEXT("clues"), Clues);
            Groups.Add(MakeShared<FJsonValueObject>(Group));
        }
        Result->SetArrayField(TEXT("sourceGroups"), Groups);
        auto WriteMessages = [&](const TCHAR* Field, TArray<FString>& Messages)
        {
            Messages.Sort();
            FValues List;
            for (const FString& Text : Messages) List.Add(MakeShared<FJsonValueString>(Text));
            Result->SetArrayField(Field, List);
        };
        WriteMessages(TEXT("warnings"), Graph.Warnings);
        WriteMessages(TEXT("errors"), Graph.Errors);
        return Result;
    }

    // SourceId names an independent source of evidence. It is not a clue row reference.
    const TMap<FString, FString> Targets = {
        {TEXT("Prize"), TEXT("Items")}, {TEXT("RewardItem"), TEXT("Items")}, {TEXT("GrantItem"), TEXT("Items")},
        {TEXT("BagClue"), TEXT("Clues")}, {TEXT("HourlyClues"), TEXT("Clues")},
        {TEXT("VerifyClue"), TEXT("Clues")}, {TEXT("SearchClue"), TEXT("Clues")},
        {TEXT("LockerClue"), TEXT("Clues")}, {TEXT("RequireClue"), TEXT("Clues")},
        {TEXT("GrantClue"), TEXT("Clues")}, {TEXT("MatchPersonIds"), TEXT("Characters")},
        {TEXT("Supports"), TEXT("Characters")}, {TEXT("Choices"), TEXT("Options")},
        {TEXT("Action"), TEXT("Actions")}, {TEXT("FollowUp"), TEXT("Events")},
        {TEXT("RequireEvent"), TEXT("Events")}, {TEXT("RequireChoice"), TEXT("Options")},
        {TEXT("ExcludeEvents"), TEXT("Events")}
    };

    // Threads and variables live in Settings arrays. They have IDs but no separate DataTable.
    const TMap<EStorySource,FString> StoryTargets = {
        {EStorySource::Variable,TEXT("StoryVariables")}, {EStorySource::Stock,TEXT("Items")},
        {EStorySource::Clue,TEXT("Clues")}
    };

    const FString* ReferenceTable(const UStruct* Type, const FString& Key, const void* Data = nullptr)
    {
        static const FString Traits(TEXT("Traits")), Scenes(TEXT("Scenes"));
        if (Type==FCaseGate::StaticStruct() && Key==TEXT("RequireSolved")) return &Scenes;
        if ((Type==FCaseTrait::StaticStruct() && (Key==TEXT("Requires") || Key==TEXT("Excludes"))) ||
            (Type==FCaseSceneRule::StaticStruct() && (Key==TEXT("Allowed") || Key==TEXT("Fixed") || Key==TEXT("Pool")))) return &Traits;
        static const FString Threads(TEXT("Threads"));
        if (Type == FEventPlacement::StaticStruct() && Key == TEXT("Thread")) return &Threads;
        if (Key == TEXT("Key"))
        {
            if (Type == FStoryChange::StaticStruct()) return StoryTargets.Find(EStorySource::Variable);
            if (Type == FStoryCondition::StaticStruct() && Data)
                return StoryTargets.Find(static_cast<const FStoryCondition*>(Data)->Source);
        }
        return Targets.Find(Key);
    }

    FString Unit(const FString& Key)
    {
        if (Key == TEXT("Seconds")) return TEXT("seconds");
        if (Key == TEXT("Hours") || Key==TEXT("LeadInterval")) return TEXT("gameHours");
        if (Key.EndsWith(TEXT("Hour"))) return TEXT("gameHour");
        if (Key == TEXT("Chance") || Key.EndsWith(TEXT("Percent"))) return TEXT("percent");
        if (Key.EndsWith(TEXT("Volts"))) return TEXT("V");
        if (Key == TEXT("Initial") || Key == TEXT("InBag")) return TEXT("count");
        if (Key == TEXT("Slot")) return TEXT("index1");
        if (Key==TEXT("People") || Key==TEXT("Spies") || Key==TEXT("TraitCount") || Key==TEXT("RandomCount") || Key==TEXT("Limit")) return TEXT("count");
        if (Key == TEXT("CorrectIndex")) return TEXT("index0");
        if (Key == TEXT("RulesVersion") || Key.EndsWith(TEXT("Seed")) || Key == TEXT("Priority")) return TEXT("integer");
        return TEXT("points");
    }

    void DescribeEnum(const UEnum& Enum, const FObject& Field)
    {
        FValues Values;
        const FObject Durations = MakeShared<FJsonObject>();
        const bool bVerb = &Enum == StaticEnum<EDeskVerb>();
        const int32 Count = Enum.NumEnums() - (Enum.ContainsExistingMax() ? 1 : 0);
        for (int32 Index = 0; Index < Count; ++Index)
        {
            const FString Id = Enum.GetNameStringByIndex(Index);
            Values.Add(MakeShared<FJsonValueString>(Id));
            if (bVerb)
            {
                FDeskActionRow Probe;
                Probe.Verb = static_cast<EDeskVerb>(Enum.GetValueByIndex(Index));
                FValues Hours;
                for (Probe.Hours = 0; Probe.Hours <= 1; ++Probe.Hours)
                {
                    if (Probe.HasValidDuration()) Hours.Add(MakeShared<FJsonValueNumber>(Probe.Hours));
                }
                Durations->SetArrayField(Id, Hours);
            }
        }
        Field->SetArrayField(TEXT("values"), Values);
        if (bVerb) Field->SetObjectField(TEXT("allowedHours"), Durations);
    }

    FObject Schema(const UStruct* Type, const FString& Group=FString())
    {
        const FObject Result = MakeShared<FJsonObject>();
        for (TFieldIterator<FProperty> It(Type, EFieldIterationFlags::None); It; ++It)
        {
            const FProperty* P = *It;
            const FString Key = P->GetAuthoredName();
            const FObject Field = MakeShared<FJsonObject>();
            Field->SetBoolField(TEXT("editable"), P->HasAnyPropertyFlags(CPF_Edit) && !P->HasAnyPropertyFlags(CPF_EditConst));
            if (const FArrayProperty* Array = CastField<FArrayProperty>(P))
            {
                Field->SetBoolField(TEXT("array"), true);
                P = Array->Inner;
            }
            if (const FStructProperty* Struct = CastField<FStructProperty>(P))
            {
                Field->SetStringField(TEXT("type"), TEXT("object"));
                Field->SetObjectField(TEXT("fields"), Schema(Struct->Struct,Key));
            }
            else if (const FEnumProperty* Enum = CastField<FEnumProperty>(P))
            {
                Field->SetStringField(TEXT("type"), TEXT("enum"));
                DescribeEnum(*Enum->GetEnum(), Field);
            }
            else if (P->IsA<FFloatProperty>())
            {
                Field->SetStringField(TEXT("type"), TEXT("number"));
                Field->SetStringField(TEXT("unit"), Unit(Key));
                Field->SetNumberField(TEXT("step"), P->GetFloatMetaData(TEXT("Delta")));
                Field->SetNumberField(TEXT("min"), Group==TEXT("Initial") ? .5 : 0);
                Field->SetNumberField(TEXT("max"), P->GetFloatMetaData(TEXT("ClampMax")));
            }
            else if (P->IsA<FIntProperty>())
            {
                Field->SetStringField(TEXT("type"), TEXT("integer"));
                if (Group==TEXT("TriggerCost")) Field->SetBoolField(TEXT("editable"),false);
                if (Type==FEventPlacement::StaticStruct() && Key==TEXT("Periods"))
                {
                    Field->SetStringField(TEXT("unit"), TEXT("period"));
                    Field->SetNumberField(TEXT("min"),1);
                    Field->SetNumberField(TEXT("max"),4);
                }
                else if (Type==FEventPeriod::StaticStruct()) Field->SetStringField(TEXT("unit"),TEXT("count"));
                else Field->SetStringField(TEXT("unit"), Unit(Key));
                if (P->HasMetaData(TEXT("ClampMin"))) Field->SetNumberField(TEXT("min"), P->GetIntMetaData(TEXT("ClampMin")));
                if (P->HasMetaData(TEXT("ClampMax"))) Field->SetNumberField(TEXT("max"), P->GetIntMetaData(TEXT("ClampMax")));
            }
            else if (P->IsA<FNameProperty>())
            {
                Field->SetStringField(TEXT("type"), TEXT("id"));
                if (const FString* Table = ReferenceTable(Type,Key)) Field->SetStringField(TEXT("targetTable"), *Table);
                if (Type == FStoryCondition::StaticStruct() && Key == TEXT("Key"))
                {
                    const FObject TablesBySource = MakeShared<FJsonObject>();
                    for (const auto& Pair : StoryTargets)
                        TablesBySource->SetStringField(StaticEnum<EStorySource>()->GetNameStringByValue(int64(Pair.Key)),Pair.Value);
                    Field->SetObjectField(TEXT("targetBySource"),TablesBySource);
                }
            }
            else if (P->IsA<FStrProperty>()) Field->SetStringField(TEXT("type"), TEXT("string"));
            else if (P->IsA<FBoolProperty>()) Field->SetStringField(TEXT("type"), TEXT("boolean"));
            else continue;
            Result->SetObjectField(Key, Field);
        }
        return Result;
    }

    struct FSource
    {
        const TCHAR* Table;
        const TCHAR* Label;
        FName Id;
    };
    using FOnReference = TFunctionRef<void(const FSource&, const FString&, const FString&, FName)>;

    FObject Fields(const UStruct* Type, const void* Data, const FSource& Source, FOnReference OnReference,
        bool bWrite, const FString& Prefix = FString());

    // Use the same walk for the UI and the snapshot, even with unresolved references in a draft.
    // No reflection fallback to ExportText: a UObject path is never an exchange value.
    TSharedPtr<FJsonValue> Read(const FProperty* P, const void* Address, const FSource& Source,
        const FString& Path, const FString* Target, FOnReference OnReference, bool bWrite)
    {
        if (const FArrayProperty* Array = CastField<FArrayProperty>(P))
        {
            FScriptArrayHelper Helper(Array, Address);
            FValues Values;
            for (int32 Index = 0; Index < Helper.Num(); ++Index)
            {
                auto Value = Read(Array->Inner, Helper.GetRawPtr(Index), Source,
                    Path + FString::Printf(TEXT("[%d]"), Index), Target, OnReference, bWrite);
                if (Value) Values.Add(Value);
            }
            if (bWrite) return MakeShared<FJsonValueArray>(MoveTemp(Values));
        }
        else if (const auto* Struct = CastField<FStructProperty>(P))
        {
            const auto Object = Fields(Struct->Struct, Address, Source, OnReference, bWrite, Path + TEXT("."));
            if (bWrite) return MakeShared<FJsonValueObject>(Object);
        }
        else if (const FNameProperty* Name = CastField<FNameProperty>(P))
        {
            const FName Id = Name->GetPropertyValue(Address);
            if (!Id.IsNone())
            {
                if (Target) OnReference(Source, Path, *Target, Id);
                if (bWrite) return MakeShared<FJsonValueString>(Id.ToString());
            }
            if (bWrite) return MakeShared<FJsonValueNull>();
        }
        else if (bWrite)
        {
            if (const auto* Text = CastField<FStrProperty>(P)) return MakeShared<FJsonValueString>(Text->GetPropertyValue(Address));
            if (const auto* Number = CastField<FIntProperty>(P)) return MakeShared<FJsonValueNumber>(Number->GetPropertyValue(Address));
            if (const auto* Amount = CastField<FFloatProperty>(P)) return MakeShared<FJsonValueNumber>(Amount->GetPropertyValue(Address));
            if (const auto* Flag = CastField<FBoolProperty>(P)) return MakeShared<FJsonValueBoolean>(Flag->GetPropertyValue(Address));
            if (const auto* Enum = CastField<FEnumProperty>(P))
            {
                const auto Value = Enum->GetUnderlyingProperty()->GetUnsignedIntPropertyValue(Address);
                return MakeShared<FJsonValueString>(Enum->GetEnum()->GetNameStringByValue(Value));
            }
        }
        return nullptr;
    }

    FObject Fields(const UStruct* Type, const void* Data, const FSource& Source, FOnReference OnReference,
        bool bWrite, const FString& Prefix)
    {
        const FObject Result = MakeShared<FJsonObject>();
        for (TFieldIterator<FProperty> It(Type, EFieldIterationFlags::None); It; ++It)
        {
            const FString Key = It->GetAuthoredName();
            const void* Address = Type->IsA<UClass>()
                ? It->ContainerPtrToValuePtr<void>(static_cast<const UObject*>(Data))
                : It->ContainerPtrToValuePtr<void>(Data);
            if (auto Value = Read(*It, Address, Source, Prefix + Key, ReferenceTable(Type, Key, Data), OnReference, bWrite))
            {
                Result->SetField(Key, Value);
            }
        }
        return Result;
    }

    void Visit(const UShiftSettings& Settings, FOnReference OnReference, FJsonObject* Output = nullptr)
    {
        const FObject Config = Fields(UShiftSettings::StaticClass(), &Settings,
            {TEXT("Settings"), TEXT("全局设置"), TEXT("DA_GameSettings")}, OnReference, Output != nullptr);
        const FObject Tables = MakeShared<FJsonObject>();
        const FObject Types = MakeShared<FJsonObject>();
        auto Table = [&](const TCHAR* Key, const TCHAR* Label, const UDataTable* Data, const UScriptStruct* Type)
        {
            FValues Rows;
            if (Data && Data->GetRowStruct() == Type)
            {
                for (const auto& Pair : Data->GetRowMap())
                {
                    const FObject Values = Fields(Type, Pair.Value, {Key, Label, Pair.Key}, OnReference, Output != nullptr);
                    if (!Output) continue;
                    const FObject Row = MakeShared<FJsonObject>();
                    Row->SetStringField(TEXT("id"), Pair.Key.ToString());
                    Row->SetObjectField(TEXT("fields"), Values);
                    Rows.Add(MakeShared<FJsonValueObject>(Row));
                }
            }
            if (Output)
            {
                Tables->SetArrayField(Key, Rows);
                Types->SetObjectField(Key, Schema(Type));
            }
        };
        Table(TEXT("Events"), TEXT("事件"), Settings.Events, FDeskEventRow::StaticStruct());
        Table(TEXT("Options"), TEXT("选项"), Settings.Options, FDeskChoiceRow::StaticStruct());
        Table(TEXT("Actions"), TEXT("行动"), Settings.Actions, FDeskActionRow::StaticStruct());
        Table(TEXT("Characters"), TEXT("人物"), Settings.Characters, FPersonRow::StaticStruct());
        Table(TEXT("Clues"), TEXT("线索"), Settings.Clues, FCaseClueRow::StaticStruct());
        Table(TEXT("Items"), TEXT("物资"), Settings.Items, FSupplyRow::StaticStruct());
        if (Output)
        {
            Types->SetObjectField(TEXT("Settings"), Schema(UShiftSettings::StaticClass()));
            Output->SetObjectField(TEXT("settings"), Config);
            Output->SetObjectField(TEXT("tables"), Tables);
            Output->SetObjectField(TEXT("schema"), Types);
        }
    }
}

FName TargetTable(FName Field)
{
    if (const auto* Target=Targets.Find(Field.ToString())) return FName(**Target);
    return NAME_None;
}

TArray<FString> References(const UShiftSettings& Settings, FName TableId, FName RowId)
{
    TArray<FString> Result;
    Visit(Settings, [&](const FSource& Source, const FString& Path, const FString& Table, FName Id)
    {
        if (TableId == FName(*Table) && RowId == Id)
            Result.Add(FString::Printf(TEXT("%s %s · %s"), Source.Label, *Source.Id.ToString(), *Path));
    });
    return Result;
}

FString Export(const UShiftSettings& Settings, const URoomProfile* Room)
{
    const FObject Root = MakeShared<FJsonObject>();
    FValues Links;
    Visit(Settings, [&](const FSource& Source, const FString& Path, const FString& Table, FName Id)
    {
        const FObject Link = MakeShared<FJsonObject>();
        Link->SetStringField(TEXT("sourceTable"), Source.Table);
        Link->SetStringField(TEXT("sourceId"), Source.Id.ToString());
        Link->SetStringField(TEXT("field"), Path);
        Link->SetStringField(TEXT("targetTable"), Table);
        Link->SetStringField(TEXT("targetId"), Id.ToString());
        Links.Add(MakeShared<FJsonValueObject>(Link));
    }, &Root.Get());
    // Hash only portable content. Pretty printing, derived capabilities and UI state do not affect the revision.
    const FObject Content = MakeShared<FJsonObject>();
    Content->SetObjectField(TEXT("settings"), Root->GetObjectField(TEXT("settings")));
    Content->SetObjectField(TEXT("tables"), Root->GetObjectField(TEXT("tables")));
    if (Room)
    {
        TSharedPtr<FJsonObject> Space;
        if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Room->Snapshot(true)), Space) || !Space) return {};
        // Map insertion order is not a change to the authored content. Keep array order intact.
        for (const auto* Key : {TEXT("Cues"), TEXT("EventStations")})
        {
            const TSharedPtr<FJsonObject>* Map = nullptr;
            if (Space->TryGetObjectField(Key, Map)) (*Map)->Values.KeySort([](const auto& A, const auto& B){return FStringView(A)<FStringView(B);});
        }
        Root->SetObjectField(TEXT("room"), Space);
        Content->SetObjectField(TEXT("room"), Space);
    }
    FString Compact;
    if (!FJsonSerializer::Serialize(Content, TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Compact))) return {};
    const FTCHARToUTF8 Bytes(*Compact);
    Root->SetStringField(TEXT("revision"), FMD5::HashBytes(reinterpret_cast<const uint8*>(Bytes.Get()), Bytes.Length()));
    Root->SetNumberField(TEXT("formatVersion"), Room ? 2 : 1);
    Root->SetStringField(TEXT("projectId"), TEXT("Unreal24H"));
    Root->SetStringField(TEXT("caseId"), TEXT("DA_GameSettings"));
    Root->SetNumberField(TEXT("rulesVersion"), Settings.RulesVersion);
    Root->SetBoolField(TEXT("readOnly"), true);
    const FObject Modes = MakeShared<FJsonObject>();
    Modes->SetNumberField(TEXT("quickHours"), Settings.EndHour);
    Modes->SetNumberField(TEXT("fullDayHours"), 24);
    Root->SetObjectField(TEXT("modes"), Modes);
    Root->SetArrayField(TEXT("references"), Links);
    Root->SetObjectField(TEXT("caseGraph"), CaseGraph(Settings));
    FString Json;
    if (!FJsonSerializer::Serialize(Root, TJsonWriterFactory<>::Create(&Json))) return {};
    return Json;
}
}
