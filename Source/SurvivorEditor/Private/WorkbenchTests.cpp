#include "SAuthoringWorkbench.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AuthoringSnapshot.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SWindow.h"

namespace
{
    TSharedPtr<SEditableTextBox> FindInput(TSharedRef<SWidget> Widget,FName Key)
    {
        if (Widget->GetTag()==Key && Widget->GetType()=="SEditableTextBox")
            return StaticCastSharedRef<SEditableTextBox>(Widget);
        auto* Children=Widget->GetChildren();
        for (int32 I=0;Children && I<Children->Num();++I)
            if (auto Field=FindInput(Children->GetChildAt(I),Key)) return Field;
        return {};
    }

    bool Press(TSharedRef<SWidget> Widget,const FString& Caption)
    {
        if (Widget->GetType()=="SButton")
        {
            auto Button=StaticCastSharedRef<SButton>(Widget);
            auto Content=Button->GetContent();
            if (Content->GetType()=="STextBlock" && StaticCastSharedRef<STextBlock>(Content)->GetText().ToString()==Caption)
            {
                if (!Button->IsEnabled()) return false;
                Button->SimulateClick();
                return true;
            }
        }
        auto* Children=Widget->GetChildren();
        for (int32 I=0;Children && I<Children->Num();++I)
            if (Press(Children->GetChildAt(I),Caption)) return true;
        return false;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAuthoringWorkbenchTest,"Survivor.Authoring.Workbench",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAuthoringWorkbenchTest::RunTest(const FString&)
{
    auto* Source=LoadObject<UShiftSettings>(nullptr,FAuthoringController::DefaultPath());
    if (!TestNotNull(TEXT("Default settings"),Source) || !TestNotNull(TEXT("Paper"),Source->Choice("TakeSheet"))) return false;
    TestTrue(TEXT("Workbench registered"),FGlobalTabmanager::Get()->HasTabSpawner("SurvivorAuthoring"));
    if (FParse::Param(FCommandLine::Get(),TEXT("SurvivorAuthoring")))
        TestTrue(TEXT("Launcher opened a live tab"),FGlobalTabmanager::Get()->FindExistingLiveTab(FTabId("SurvivorAuthoring")).IsValid());
    const auto Initial=AuthoringSnapshot::Export(*Source);
    const auto Workbench=SNew(SAuthoringWorkbench);
    auto& C=Workbench->C;
    if (!TestNotNull(TEXT("View opened"),C.Data())) return false;
    const int32 Original=C.Data()->Choice("TakeSheet")->FollowHour;
    TestTrue(TEXT("Defaults pass"),C.Problems().IsEmpty());
    TestTrue(TEXT("Printer station"),C.Station("EVT_PRINT_03").Contains(TEXT("打印机")));
    auto Click=[&](const TCHAR* Caption){
        TestTrue(Caption,Press(Workbench,Caption));
        Workbench->Refresh();
    };
    Click(TEXT("练习 · 改到 05:00"));
    TestEqual(TEXT("Exercise moved"),C.Data()->Choice("TakeSheet")->FollowHour,5);
    Click(TEXT("隔离试跑"));
    Click(TEXT("运行草稿   →"));
    TestTrue(TEXT("Simulate exercise"),C.Trace.Contains(TEXT("05:00 回访 Union")));
    Click(TEXT("检查与应用"));
    if (Original!=5)
    {
        Click(TEXT("撤销"));
        TestFalse(TEXT("Undo"),C.Draft.IsDirty());
        Click(TEXT("重做"));
        TestTrue(TEXT("Redo"),C.Draft.IsDirty());
    }
    Click(TEXT("事件流程"));
    C.Edit([](UShiftSettings& Data){Data.Options->FindRow<FDeskChoiceRow>("TakeSheet",TEXT("Test"))->FollowHour=2;});
    TestTrue(TEXT("Invalid callback refused"),!C.Problems().IsEmpty() && !C.Simulate());
    C.History(false);
    TestTrue(TEXT("Duplicate independent branch"),C.Duplicate("TestPaper_Copy",false) && C.Data()->Choice("TestPaper_Copy")->Action=="TestPaper_Copy");
    TestTrue(TEXT("Reorder"),C.Reorder(-1));
    TestTrue(TEXT("Unlink and relink"),C.Unlink() && C.Link("TestPaper_Copy"));
    TestTrue(TEXT("Clone event"),C.Duplicate("TestEvent_Copy",true) && C.Data()->Event("TestEvent_Copy")->Chance==0);
    TestTrue(TEXT("Reject duplicate"),!C.Duplicate("TestEvent_Copy",true));
    C.SelectTable("Clues","Third");
    TestTrue(TEXT("Clone content"),C.CopyContent("TestClue_Copy"));
    for (FName Key : TArray<FName>{"Settings","Items","Clues","Characters","Options","Actions","Events"})
    {
        C.SelectTable(Key);
        Workbench->Show(EWorkbenchPage::Library);
        Workbench->Refresh();
    }
    Workbench->Show(EWorkbenchPage::Review);
    Workbench->Refresh();
    C.SelectEvent("EVT_PRINT_03","TakeSheet");
    TestTrue(TEXT("Discard and reopen"),C.Reload() && !C.Draft.IsDirty());
    C.Simulate();
    Workbench->Show(EWorkbenchPage::Simulate);
    Workbench->Refresh();
    C.SelectTable("Clues","Third");
    C.Reload();
    Workbench->Show(EWorkbenchPage::Flow);
    Workbench->Refresh();
    TestEqual(TEXT("Source unchanged"),AuthoringSnapshot::Export(*Source),Initial);
    if (FParse::Param(FCommandLine::Get(),TEXT("AuthoringExportDefaults")))
    {
        const FString Dir=FPaths::ProjectSavedDir()/TEXT("Authoring");
        IFileManager::Get().MakeDirectory(*Dir,true);
        TestTrue(TEXT("Export default"),FFileHelper::SaveStringToFile(Initial,*(Dir/TEXT("Defaults.json")),
            FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
        auto Window=SNew(SWindow).ClientSize(FVector2D(1440,900)).CreateTitleBar(false)
            .UseOSWindowBorder(false).SupportsMaximize(false).SupportsMinimize(false)[Workbench];
        FSlateApplication::Get().AddWindow(Window);
        ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this,Window,Workbench,Dir]{
            FIntVector Size;
            TArray<FColor> Pixels;
            if (TestTrue(TEXT("Render Slate"),FSlateApplication::Get().TakeScreenshot(Workbench,Pixels,Size)))
            {
                for (auto& Pixel : Pixels) Pixel.A=255;
                TArray64<uint8> Bytes;
                FImageUtils::PNGCompressImageArray(Size.X,Size.Y,Pixels,Bytes);
                TestTrue(TEXT("Save preview"),FFileHelper::SaveArrayToFile(Bytes,*(Dir/TEXT("Workbench.png"))));
            }
            // Commit an actual Slate field by changing focus, independent of the sample shortcut.
            const auto Field=FindInput(Workbench,"FollowHour");
            if (TestTrue(TEXT("Found the callback input"),Field.IsValid()))
            {
                auto& Editor=Workbench->C;
                const int32 Next=Editor.Data()->Choice("TakeSheet")->FollowHour==5 ? 6 : 5;
                FSlateApplication::Get().SetKeyboardFocus(Field,EFocusCause::SetDirectly);
                Field->SetText(FText::AsNumber(Next));
                FSlateApplication::Get().ClearKeyboardFocus();
                TestEqual(TEXT("Committed the callback field"),Editor.Data()->Choice("TakeSheet")->FollowHour,Next);
                Editor.History(false);
                TestFalse(TEXT("Undid the form edit"),Editor.Draft.IsDirty());
            }
            Window->RequestDestroyWindow();
        },1.0f));
    }
    return true;
}
#endif
