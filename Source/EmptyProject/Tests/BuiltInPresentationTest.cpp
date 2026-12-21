#include "Controller/PresentationDirector.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Controller/OfficeController.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBuiltInPresentationTest, "Survivor.Presentation.BuiltIn",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FBuiltInPresentationTest::RunTest(const FString&)
{
    AOfficeController* P = nullptr;
    if (FParse::Param(FCommandLine::Get(),TEXT("game")) && FParse::Param(FCommandLine::Get(),TEXT("OfficeClicks")))
    {
        for (const auto& Context : GEngine->GetWorldContexts())
        {
            if (Context.WorldType != EWorldType::Game || !Context.World()) continue;
            P = Cast<AOfficeController>(Context.World()->GetFirstPlayerController());
            if (P) break;
        }
    }
    if (!TestTrue(TEXT("Isolated player"), P && P->Session && P->GetViewTarget())) return false;
    const auto Before = P->Session->GetSnapshot();
    const TWeakObjectPtr<AActor> Original = P->GetViewTarget();
    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    auto* Camera = P->GetWorld()->SpawnActor<ACameraActor>(Params);
    if (!TestNotNull(TEXT("Test camera"),Camera)) return false;
    Camera->Tags.Add("OfficeZone.ShotTest");
    Camera->GetCameraComponent()->SetFieldOfView(83.f);

    FPresentationCueRow Row;
    Row.bBuiltIn = Row.bOncePerRun = true;
    Row.Hook = EPresentationHook::StationOpened;
    Row.MatchId = "Printer";
    Row.RequiredEvent = "EVT_PRINT_03";
    Row.CameraId = "ShotTest";
    Row.FieldOfView = 36.f;
    TMap<FName,FPresentationCueRow> Cues;
    Cues.Add("CloseUp",Row);
    Cues.Add("Legacy",Row);
    auto* Table = NewObject<UDataTable>();
    Table->RowStruct = FPresentationCueRow::StaticStruct();
    Row.bEnabled = false;
    Table->AddRow("Legacy",Row);
    Cues.Add("Disabled",Row);
    Cues.Add("FlashOnly",Row).CameraId = NAME_None;
    Row.bEnabled = true;
    Row.MatchId = "Absent";
    Row.CameraId = "MissingView";
    Cues.Add("Unavailable",Row);
    Row.CameraId = "ShotTest";
    Row.RequiredEvent = NAME_None;
    Row.bOncePerRun = false;
    Row.MatchId = "Timeout";
    Row.bSkippable = false;
    Row.BlendSeconds = .04f;
    Row.HoldSeconds = 30.f;
    Row.TimeoutSeconds = .12f;
    Cues.Add("Watchdog",Row);
    Row.MatchId = "Complete";
    Row.DelaySeconds = .04f;
    Row.HoldSeconds = .08f;
    Row.TimeoutSeconds = 30.f;
    Cues.Add("Last",Row);
    Row.FlashStrength = 2.f;
    TestFalse(TEXT("Invalid flash"),Row.IsValidTiming());
    Row.FlashStrength = 0.f;
    Row.BlendSeconds = Row.HoldSeconds = 0.f;
    TestFalse(TEXT("Zero duration cannot leave a stuck timer"),Row.IsValidTiming());

    TStrongObjectPtr<UPresentationDirector> Director(NewObject<UPresentationDirector>(P));
    Director->Initialize(P,Table,&Cues);
    Cues.Reset(); // Initialization must own the rows used after this point.
    TArray<FName> Seen;
    Director->WasConsumed.BindLambda([&](FName Id){return Seen.Contains(Id);});
    Director->MarkConsumed.BindLambda([&](FName Id){Seen.Add(Id);});
    constexpr auto Hook = EPresentationHook::StationOpened;
    Director->Enqueue(Hook,"Printer");
    Director->Enqueue(Hook,"Printer","AnotherEvent");
    Director->Enqueue(Hook,"Phone","EVT_PRINT_03");
    TestTrue(TEXT("Station and pending event must both match"), !Director->IsBlocking() && Seen.IsEmpty());
    AddExpectedMessagePlain(TEXT("Skipping unavailable room shot Unavailable"),ELogVerbosity::Warning);
    Director->Enqueue(Hook,"Absent","EVT_PRINT_03");
    TestTrue(TEXT("Missing camera has no lock or consumption"), !Director->IsBlocking() && Seen.IsEmpty());
    TestTrue(TEXT("Flash alone preserves the current camera"),Director->Preview("FlashOnly") &&
        P->GetViewTarget()==Original.Get());
    P->SetViewTarget(Camera);
    Director->Skip();
    TestTrue(TEXT("Flash cleanup leaves the camera alone"),P->GetViewTarget()==Camera);
    P->SetViewTarget(Original.Get());
    TestTrue(TEXT("Preview can audition an unarmed row"),Director->Preview("Disabled") && Director->IsBlocking());
    TestFalse(TEXT("No preview while blocked"),Director->Preview("Disabled"));
    Director->Reset();
    TestTrue(TEXT("Reset after preview"), P->GetViewTarget()==Original.Get() && Seen.IsEmpty());
    Director->Enqueue(Hook,"Printer","EVT_PRINT_03");
    auto* Shot = Cast<ACameraActor>(P->GetViewTarget());
    auto* Clip = Cast<URoomShotClip>(Director->Active.Get());
    TestTrue(TEXT("Fresh shot during a pending blend"),Director->IsBlocking() && Shot && Shot!=Camera &&
        Shot!=Original.Get() && Shot->GetCameraComponent()->FieldOfView==36.f && Camera->GetCameraComponent()->FieldOfView==83.f);
    TestTrue(TEXT("A real flash is attached"),Clip && Clip->Flash.IsValid());
    Director->Skip();
    if (Clip) Clip->Finish();
    Director->Enqueue(Hook,"Printer","EVT_PRINT_03");
    TestTrue(TEXT("No late callback, duplicate ID or repeat opening"),!Director->IsBlocking() &&
        Seen==TArray<FName>{"CloseUp"} && P->GetViewTarget()==Original.Get() && !IsValid(Shot) && Clip && !Clip->Flash);
    TestTrue(TEXT("Preview ignores consumption"),Director->Preview("CloseUp") && Seen.Num()==1);
    Director->Skip();
    Director->MarkConsumed.Unbind();
    Director->WasConsumed.Unbind();

    // If either timeout or normal completion fails this queue stays locked for 30 seconds.
    Director->Enqueue(Hook,"Timeout");
    Director->Skip();
    TestTrue(TEXT("Non-skippable clip remains active"),Director->IsBlocking());
    Director->Enqueue(Hook,"Complete");
    const TWeakObjectPtr<AOfficeController> Controller=P;
    const TWeakObjectPtr<ACameraActor> Source=Camera;
    ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([this,Director,Controller,Original,Source,Before]{
        if (Director->IsBlocking()) return false;
        TestTrue(TEXT("Timeout followed by delayed completion"),Director->Current.Id=="Last" &&
            Controller.IsValid() && Controller->GetViewTarget()==Original.Get());
        if (Controller.IsValid() && Controller->Session)
        {
            const auto& After=Controller->Session->Read();
            TestTrue(TEXT("Presentation leaves the gameplay snapshot untouched"),
                Before.Hour==After.Hour && Before.Revision==After.Revision && Before.CommitNo==After.CommitNo &&
                Before.ActiveEvent==After.ActiveEvent && Before.Evidence==After.Evidence);
        }
        if (Source.IsValid()) Source->Destroy();
        return true;
    },[this,Director,Source]{
        Director->Reset();
        if (Source.IsValid()) Source->Destroy();
        AddError(TEXT("Room shots failed to release the queue"));
        return true;
    },5.f));
    return true;
}
#endif
