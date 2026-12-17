#include "Controller/PresentationDirector.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPresentationRoutingTest, "Survivor.Presentation.Routing",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FPresentationRoutingTest::RunTest(const FString&)
{
    APlayerController* Player = nullptr;
    for (const auto& Context : GEngine->GetWorldContexts())
    {
        if (Context.World() && Context.World()->IsGameWorld())
            Player = Context.World()->GetFirstPlayerController();
        if (Player) break;
    }
    if (!TestNotNull(TEXT("Run in the isolated game world"), Player)) return false;

    using EHook = EPresentationHook;
    auto* Table = NewObject<UDataTable>();
    Table->RowStruct = FPresentationCueRow::StaticStruct();
    FPresentationCueRow Row;
    Row.Clip = UPresentationClip::StaticClass();
    Row.bOncePerRun = true;
    Row.Order = 20;
    Table->AddRow("Tail", Row); // wildcard, native clip completes synchronously
    Row.Order = 10;
    Row.MatchId = "Door";
    Row.DelaySeconds = 2.f;
    Row.bSkippable = false;
    Table->AddRow("B", Row);
    Row.bSkippable = true;
    Table->AddRow("A", Row);
    Row.MatchId = "Desk";
    Table->AddRow("Other", Row);
    Row.Hook = EHook::HourAdvanced;
    Row.MatchId = NAME_None;
    Row.Order = 0;
    Row.bOncePerRun = false;
    Table->AddRow("NextHook", Row);
    Row.bEnabled = false;
    Table->AddRow("Disabled", Row);

    auto* Director = NewObject<UPresentationDirector>(Player);
    Director->Initialize(Player, Table);
    TArray<FName> Seen;
    int32 Drained = 0;
    Director->WasConsumed.BindLambda([&](FName Id){ return Seen.Contains(Id); });
    Director->MarkConsumed.BindLambda([&](FName Id){ Seen.Add(Id); });
    Director->OnIdle.BindLambda([&]{ ++Drained; });
    Director->Enqueue(EHook::ZoneEntered, "Door");
    Director->Enqueue(EHook::HourAdvanced, "03");
    Director->Enqueue(EHook::ZoneEntered, "Door");
    TestTrue(TEXT("same-order ties use row ID"), Director->IsBlocking() && Director->Current.Id == "A");
    auto* First = Director->Active.Get();
    Director->Skip();
    Director->Skip();
    if (First) First->Finish();
    TestTrue(TEXT("skip respects policy and stale callbacks"), Director->Current.Id == "B" && Director->IsBlocking());
    Director->BeginPlayback(); // simulate delay expiry, native Play finishes synchronously
    TestTrue(TEXT("match and wildcard run before the next hook"),
        Seen == TArray<FName>{"A", "B", "Tail"} && Director->Current.Id == "NextHook" && Drained == 0);
    const FTimerHandle Watch = Director->Timer;
    Director->EndPlayback(EPresentationEndReason::TimedOut);
    TestTrue(TEXT("timeout drains duplicate once-per-run entries and cancels the timer"),
        !Director->IsBlocking() && !Player->GetWorldTimerManager().TimerExists(Watch) && Seen.Num() == 3 && Drained == 1);

    Director->Enqueue(EHook::HourAdvanced, "04");
    Director->Enqueue(EHook::ZoneEntered, "Desk");
    Director->Reset();
    TestTrue(TEXT("reset drops pending work without announcing completion"),
        !Director->IsBlocking() && Drained == 1 && !Seen.Contains("Other"));
    Row.Hook = EHook::BeforeOptions;
    Row.bEnabled = true;
    Row.Clip.Reset();
    Table->AddRow("Missing", Row);
    AddExpectedMessagePlain(TEXT("Skipping invalid presentation cue Missing"), ELogVerbosity::Warning);
    Director->Enqueue(EHook::BeforeOptions, "EVT_PRINT_03");
    TestTrue(TEXT("missing clip does not block or replay cancelled work"),
        !Director->IsBlocking() && Drained == 2 && !Seen.Contains("Other"));
    Director->Reset();
    Director->OnIdle.Unbind();
    Director->WasConsumed.Unbind();
    Director->MarkConsumed.Unbind();
    return true;
}
#endif
