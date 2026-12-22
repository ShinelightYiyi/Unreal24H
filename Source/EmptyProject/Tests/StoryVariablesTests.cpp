#include "Model/ShiftModel.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStoryVariableTest, "Survivor.Model.StoryVariables",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FStoryVariableTest::RunTest(const FString&)
{
    using Vars = FStoryVariables;
    using Type = EStoryType;
    using Source = EStorySource;
    using Compare = EStoryCompare;
    using Op = EStoryOp;
    auto* D = NewObject<UShiftSettings>();
    auto MakeTable = [D](UScriptStruct* Struct)
    {
        auto* Table = NewObject<UDataTable>(D);
        Table->RowStruct = Struct;
        return Table;
    };
    D->Items = MakeTable(FSupplyRow::StaticStruct());
    D->Items->AddRow("Food", FSupplyRow());
    D->Clues = MakeTable(FCaseClueRow::StaticStruct());
    D->Clues->AddRow("Note", FCaseClueRow());
    D->Events = MakeTable(FDeskEventRow::StaticStruct());
    D->Options = MakeTable(FDeskChoiceRow::StaticStruct());
    D->StoryVariables = {
        {"Cat.Found", TEXT("见过猫"), Type::Boolean, TEXT("false")},
        {"Cat.Trust", TEXT("猫好感度"), Type::Integer, TEXT("0"), TEXT("0"), TEXT("60")},
        {"Cat.Weight", TEXT("体重变化"), Type::Decimal, TEXT("-0.3"), TEXT("-1"), TEXT("1")},
        {"Cat.Mood", TEXT("态度"), Type::Enum, TEXT("警惕"), {}, {}, {TEXT("警惕"), TEXT("信赖")}},
        {"Cat.Tag", TEXT("项圈"), Type::Text, TEXT("")}
    };
    FDeskEventRow Gate;
    Gate.Conditions = {
        {Source::Variable, "Cat.Found", Compare::Equal, TEXT("true")},
        {Source::Variable, "Cat.Trust", Compare::GreaterEqual, TEXT("50")},
        {Source::Variable, "Cat.Weight", Compare::Equal, TEXT("0.0")},
        {Source::Variable, "Cat.Mood", Compare::NotEqual, TEXT("警惕")},
        {Source::Variable, "Cat.Tag", Compare::Equal, TEXT("A-17")},
        {Source::Satiety, NAME_None, Compare::Greater, TEXT("0.5")},
        {Source::Water, NAME_None, Compare::LessEqual, TEXT("2.5")},
        {Source::Trust, NAME_None, Compare::Equal, TEXT("50")},
        {Source::Sanity, NAME_None, Compare::Less, TEXT("45")},
        {Source::Stock, "Food", Compare::Greater, TEXT("0")},
        {Source::Clue, "Note", Compare::Equal, TEXT("true")},
        {Source::Power, NAME_None, Compare::Equal, TEXT("true")}
    };
    FDeskChoiceRow Choice;
    Choice.Changes = {
        {"Cat.Found", Op::Set, TEXT("True")}, {"Cat.Trust", Op::Add, TEXT("30")},
        {"Cat.Weight", Op::Add, TEXT("0.1")}, {"Cat.Mood", Op::Set, TEXT("信赖")}, {"Cat.Tag", Op::Set, TEXT("A-17")}
    };
    D->Events->AddRow("Gate", Gate);
    D->Options->AddRow("Feed", Choice);
    auto Valid = [&] { TArray<FString> Errors; Vars::Validate(*D, Errors); return Errors.IsEmpty(); };
    if (!TestTrue(TEXT("All story types and comparisons accepted"), Valid() && Vars::ValidChanges(*D, Choice.Changes))) return false;

    FShiftRun Run;
    auto& Values = Run.StoryValues;
    Run.State.Vitals = {1.f, 2.5f, 50, 32};
    Run.State.Stock.Add("Food", 1);
    Run.State.Evidence.Add("Note");
    Vars::Initialize(*D, Values);
    FString Reason;
    TestTrue(TEXT("Failed all-of explains the first blocker"), !Vars::Matches(*D, Run, Gate, &Reason) && Reason.Contains(TEXT("Cat.Found")));
    for (int32 I = 0; I < 3; ++I) Vars::Apply(*D, Values, Choice.Changes);
    TestTrue(TEXT("Integer clamp and exact decimal increment"), Values.FindRef("Cat.Trust") == TEXT("60") &&
        Values.FindRef("Cat.Weight") == TEXT("0") && Vars::Matches(*D, Run, Gate, &Reason) && Reason.IsEmpty());
    Run.Grid.bBlackout = true;
    TestFalse(TEXT("Power uses the live grid, not last hour's HUD"), Vars::Matches(*D, Run, Gate));
    Gate.bAnyCondition = true;
    TestTrue(TEXT("Any-of accepts the other matches"), Vars::Matches(*D, Run, Gate));
    Gate.bAnyCondition = false;
    Run.Grid.bBlackout = false;
    Run.State.Stock.Reset();
    Run.State.DoorStock.Add("Food", 1);
    TestFalse(TEXT("Unclaimed supplies are not carried"), Vars::Matches(*D, Run, Gate));

    Vars::Apply(*D, Values, {{"Cat.Weight", Op::Subtract, TEXT("0.000001")}, {"Cat.Trust", Op::Subtract, TEXT("2147483647")}});
    auto* Save = NewObject<UOfficeSave>();
    Save->Run = Run;
    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("Write an isolated in-memory save"), UGameplayStatics::SaveGameToMemory(Save, Bytes))) return false;
    const auto* Reloaded = Cast<UOfficeSave>(UGameplayStatics::LoadGameFromMemory(Bytes));
    TestTrue(TEXT("Save preserves typed values and clamps subtraction"), Reloaded && Vars::Compatible(*D, Reloaded->Run.StoryValues) &&
        Reloaded->Run.StoryValues.FindRef("Cat.Weight") == TEXT("-0.000001") && Reloaded->Run.StoryValues.FindRef("Cat.Trust") == TEXT("0"));
    Values.Add("Cat.Trust", TEXT("61"));
    TestFalse(TEXT("Reject out-of-range saves"), Vars::Compatible(*D, Values));
    Values.Add("Stale", TEXT("1"));
    Vars::Initialize(*D, Values);
    TestTrue(TEXT("Fresh run resets all variables"), Vars::Compatible(*D, Values) && Values.FindRef("Cat.Found") == TEXT("false"));

    TestFalse(TEXT("Reject numeric change to a flag"), Vars::ValidChanges(*D, {{"Cat.Found", Op::Add, TEXT("1")}}));
    TestFalse(TEXT("Reject invalid enum assignment"), Vars::ValidChanges(*D, {{"Cat.Mood", Op::Set, TEXT("消失")}}));
    TestFalse(TEXT("Reject missing variable"), Vars::ValidChanges(*D, {{"Other", Op::Set, TEXT("1")}}));
    TestFalse(TEXT("Reject malformed decimal"), Vars::ValidChanges(*D, {{"Cat.Weight", Op::Set, TEXT("0..9")}}));
    TestFalse(TEXT("Reject out-of-domain increment"), Vars::ValidChanges(*D, {{"Cat.Trust", Op::Add, TEXT("2147483648")}}));
    Gate.Conditions[0].Compare = Compare::Less;
    D->Events->AddRow("Gate", Gate);
    TestFalse(TEXT("Boolean comparisons cannot be ordered"), Valid());
    D->Events->RemoveRow("Gate");
    D->StoryVariables.Add({"cat.trust", TEXT("重复")});
    TestFalse(TEXT("Reject duplicate variable IDs"), Valid());
    return true;
}
#endif
