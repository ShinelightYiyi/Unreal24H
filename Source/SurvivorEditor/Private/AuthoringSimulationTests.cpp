#include "AuthoringSimulation.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAuthoringSimulationTest, "Survivor.Authoring.Simulation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAuthoringSimulationTest::RunTest(const FString&)
{
    auto* Source = LoadObject<UShiftSettings>(nullptr, TEXT("/Game/Survivor/Data/DA_GameSettings.DA_GameSettings"));
    if (!TestNotNull(TEXT("Demo settings"), Source) ||
        !TestTrue(TEXT("Valid rules"), Source->CheckRules().IsEmpty())) return false;
    auto* Draft = DuplicateObject<UShiftSettings>(Source, GetTransientPackage());
    Draft->Options = DuplicateObject<UDataTable>(Source->Options, Draft);
    auto* Choice = Draft->Options->FindRow<FDeskChoiceRow>("TakeSheet", TEXT("Simulation"));
    if (!TestNotNull(TEXT("Paper option"), Choice)) return false;
    const int32 OriginalHour = Choice->FollowHour;
    Choice->FollowHour = 6;

    constexpr int32 Seed = 240011;
    auto Simulate = [&](EShiftMemory Memory, FName Id, int32 Sanity = 80, bool bDark = false, bool bFullDay = false)
    {
        return AuthoringSimulation::Run(Draft, "EVT_PRINT_03", Id, Memory, Seed, Sanity, bDark, bFullDay);
    };
    using M = EShiftMemory;
    const FString Paper = Simulate(M::Worker, "TakeSheet");
    TestTrue(TEXT("Trace keeps half points and flags which readings are disclosed"),
        Paper.Contains(TEXT("01:00 饱食 4.5")) && Paper.Contains(TEXT("理智 80（隐藏）")) &&
        Paper.Contains(TEXT("物资入库 MindGauge")) && Paper.Contains(TEXT("理智 80（可见）")));
    TestTrue(TEXT("Printer event coexists with generated hourly leads"), Paper.Contains(TEXT("03:00 事件 EVT_PRINT_03")) &&
        Paper.Contains(TEXT("04:00 线索 Case.Plant.Trace.5")));
    TestTrue(TEXT("Worker gets paper and callback before closing"), Paper.Contains(TEXT("04:00 线索 Case.Plant.Trace.6")) &&
        Paper.Contains(TEXT("06:00 回访 Union")) && Paper.Find(TEXT("06:00 交班")) > Paper.Find(TEXT("06:00 回访 Union")));
    const FString Call = Simulate(M::None, "CallDuty");
    TestTrue(TEXT("No memory still gets an early lead"), Call.Contains(TEXT("04:00 线索 Case.Plant.Trace.6")) &&
        Call.Contains(TEXT("需要工人回忆")) && !Call.Contains(TEXT("06:00 回访")));
    const FString Queue = Simulate(M::Operator, "ReadQueue");
    TestTrue(TEXT("Operator gets index and audit"), Queue.Contains(TEXT("04:00 线索 Case.Plant.Trace.6")) &&
        Queue.Contains(TEXT("06:00 回访 Audit")));
    const FString Leave = Simulate(M::Worker, "Leave");
    TestTrue(TEXT("Leave resolves immediately without early delivery"), Leave.Contains(TEXT("03:00 回执 Leave")) &&
        Leave.Contains(TEXT("04:00 线索 Case.Plant.Trace.5")) && !Leave.Contains(TEXT("04:00 线索 Case.Plant.Trace.6")));
    const FString Dark = Simulate(M::Operator, "ReadQueue", INDEX_NONE, true);
    TestTrue(TEXT("Natural power loss blocks the terminal, fallback exits and repairs"),
        Dark.Contains(TEXT("02:00 停电")) && Dark.Contains(TEXT("停电，先去配电箱")) &&
        Dark.Contains(TEXT("03:00 选择 Leave")) && Dark.Contains(TEXT("03:00 复电")) &&
        !Dark.Contains(TEXT("人工")) && !Dark.Contains(TEXT("04:00 线索 Case.Plant.Trace.6")));
    const FString FullDay = Simulate(M::Worker, "TakeSheet", 80, false, true);
    TestTrue(TEXT("Survival route reaches midnight with water left"),
        FullDay.Contains(TEXT("24:00 交班")) && !FullDay.Contains(TEXT("水分 0.0")));
    const auto CatRoute = [&](FName Route, bool bFullDay)
    {
        return AuthoringSimulation::Run(Draft, "CatDoor", Route, M::Worker, Seed, 80, false, bFullDay);
    };
    const FString Welcome = CatRoute("CatWelcome",true);
    const FString Dismiss = CatRoute("CatDismiss",true);
    TestTrue(TEXT("The chosen option runs on the actual seeded hour with one author override"),
        Welcome.Contains(TEXT("事件 CatDoor")) && Welcome.Contains(TEXT("选择 CatWelcome")) &&
        Welcome.Contains(TEXT("事件 CatReturn")) && Welcome.Contains(TEXT("事件 CatGift")) &&
        !Welcome.Contains(TEXT("事件 CatSilence")) && Welcome.Contains(TEXT("Cat.Affinity  0 → 30")) &&
        Welcome.Contains(TEXT("人工设置理智")) &&
        Welcome.Find(TEXT("人工设置理智")) == Welcome.Find(TEXT("人工设置理智"),ESearchCase::CaseSensitive,ESearchDir::FromEnd));
    TestTrue(TEXT("Alternate branch, fixed seed, same clock"),
        Dismiss.Contains(TEXT("选择 CatDismiss")) && Dismiss.Contains(TEXT("事件 CatSilence")) &&
        !Dismiss.Contains(TEXT("事件 CatReturn")) && !Dismiss.Contains(TEXT("事件 CatGift")) &&
        Dismiss == CatRoute("CatDismiss",true));
    TestTrue(TEXT("Quick mode never forces a target from the second period"),
        CatRoute("CatWelcome",false).Contains(TEXT("本次未触发 CatDoor")));

    Choice->FollowHour = 5;
    const FString Revised = Simulate(M::Worker, "TakeSheet");
    TestTrue(TEXT("Only draft callback moves to 05"), Revised.Contains(TEXT("05:00 回访 Union")) &&
        !Revised.Contains(TEXT("06:00 回访 Union")) && Source->Choice("TakeSheet")->FollowHour == OriginalHour);
    TestTrue(TEXT("Low sanity shows actual risk"),
        Simulate(M::Worker, "TakeSheet", Draft->Power.CriticalSanity).Contains(
            FString::Printf(TEXT("失败率 %d%%"), Draft->LowFailPercent)));
    Draft->CriticalFailPercent = 100;
    const FString Failure = Simulate(M::Worker, "TakeSheet", 0);
    TestTrue(TEXT("Critical failure consumes the hour without paper or callback"),
        Failure.Contains(TEXT("人工设置理智")) && Failure.Contains(TEXT("失真，真值")) &&
        Failure.Contains(TEXT("03:00 判定失败 TakeSheet")) && Failure.Contains(TEXT("04:00 回执 TakeSheet")) &&
        Failure.Contains(Choice->FailureText) && Failure.Contains(TEXT("04:00 线索 Case.Plant.Trace.5")) &&
        !Failure.Contains(TEXT("04:00 线索 Case.Plant.Trace.6")) && !Failure.Contains(TEXT("回访 Union")));
    TestEqual(TEXT("Replay reproduces the entire trace"), Simulate(M::Worker, "TakeSheet", 0), Failure);
    Draft->HourlyCost.Satiety = Draft->Initial.Satiety;
    TestTrue(TEXT("Death stops simulation before the chosen event"),
        Simulate(M::Worker, "TakeSheet").Contains(TEXT("01:00 死亡")));
    Draft->Events = DuplicateObject<UDataTable>(Source->Events, Draft);
    auto* Opening = Draft->Events->FindRow<FDeskEventRow>("EVT_PRINT_03", TEXT("Simulation"));
    if (!TestNotNull(TEXT("Printer event"), Opening)) return false;
    Opening->Hour = 0;
    const FString Early = Simulate(M::Operator, "ReadQueue", INDEX_NONE, true);
    TestTrue(TEXT("Immediate artificial outages are clearly labeled"),
        Early.Contains(TEXT("人工模拟跳闸")) && Early.Contains(TEXT("00:00 复电")));
    Opening->Chance = 0;
    const FString Miss = Simulate(M::Operator, "ReadQueue");
    TestTrue(TEXT("A missed event is never forced"), Miss.Contains(TEXT("本次未触发 EVT_PRINT_03")) &&
        !Miss.Contains(TEXT("00:00 事件 EVT_PRINT_03")));
    return true;
}
#endif
