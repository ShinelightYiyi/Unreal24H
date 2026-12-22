#include "SAuthoringWorkbench.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AuthoringSnapshot.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Input/DragAndDrop.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SWindow.h"

namespace
{
    TSharedPtr<SWidget> FindCard(TSharedRef<SWidget> Widget,FName Tag)
    {
        if (Widget->GetTag()==Tag) return Widget;
        auto* Children=Widget->GetChildren();
        for (int32 I=0;Children && I<Children->Num();++I)
            if (auto Node=FindCard(Children->GetChildAt(I),Tag)) return Node;
        return {};
    }

    bool TestDrop(const TSharedRef<SWidget>& Root,int32 Paper,int32 Destination,int32 Index)
    {
        auto Start=FindCard(Root,FName(*FString::Printf(TEXT("Case.1.%d"),Paper)));
        auto End=FindCard(Root,FName(*FString::Printf(TEXT("Case.%d.%d"),Destination,Index)));
        if (!Start || !End) return false;
        const FPointerEvent Mouse;
        const auto Drag=Start->OnDragDetected(Start->GetCachedGeometry(),Mouse).GetDragDropContent();
        if (!Drag) return false;
        const bool Handled=End->OnDrop(End->GetCachedGeometry(),FDragDropEvent(Mouse,Drag)).IsEventHandled();
        Drag->OnDrop(Handled,Mouse);
        return Handled;
    }

    bool SaveShot(TSharedRef<SWidget> Widget,const FString& Path)
    {
        FIntVector Size;
        TArray<FColor> Pixels;
        if (!FSlateApplication::Get().TakeScreenshot(Widget,Pixels,Size)) return false;
        for (auto& Pixel : Pixels) Pixel.A=255;
        TArray64<uint8> Bytes;
        FImageUtils::PNGCompressImageArray(Size.X,Size.Y,Pixels,Bytes);
        return FFileHelper::SaveArrayToFile(Bytes,*Path);
    }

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
    const auto Initial=AuthoringSnapshot::Export(*Source,URoomProfile::LoadDefault());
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
    Click(TEXT("案件关系"));
    Click(TEXT("练习 · 纸边压痕"));
    TestTrue(TEXT("Exercise selects return call"),C.Case.Row=="Union" && C.Case.Clue=="PaperMargin");
    Click(TEXT("添加印证"));
    TestTrue(TEXT("Inspector edited correct row"),C.Data()->Clue("PaperMargin") && C.Data()->Clue("PaperMargin")->Supports.Contains("Aaron"));
    Click(TEXT("撤销"));
    Click(TEXT("查看玩家所见   →"));
    Click(TEXT("05:00"));
    TestTrue(TEXT("Player hour"),C.Case.bPlayer && C.Case.Frame==5);
    Click(TEXT("返回作者视图"));
    Click(TEXT("撤销"));
    TestFalse(TEXT("Reverted whole example"),C.Data()->Clue("PaperMargin")!=nullptr);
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
    Click(TEXT("空间交互"));
    TestTrue(TEXT("Selected physical hotspot"),C.Draft.Room()->FindHotspot(C.HotspotId)!=nullptr);
    Click(TEXT("鼠标中键"));
    TestTrue(TEXT("Physical gesture changed"),C.Draft.Room()->FindHotspot(C.HotspotId)->InputKey=="MiddleMouseButton");
    Click(TEXT("撤销"));
    Click(TEXT("镜头与灯光"));
    Click(TEXT("暗场切换"));
    TestTrue(TEXT("Camera preset"),C.Draft.Room()->FindView("Desk")->BlendSeconds==.36f);
    Click(TEXT("撤销"));
    Click(TEXT("演绎"));
    Click(TEXT("每轮最多一次"));
    TestFalse(TEXT("Cue policy changed"),C.Draft.Room()->Cues.FindRef("PrinterInspection").bOncePerRun);
    Click(TEXT("撤销"));
    TestFalse(TEXT("Room edits reverted"),C.Draft.IsDirty());
    C.SelectEvent("EVT_PRINT_03","TakeSheet");
    Click(TEXT("种子调度"));
    const int32 Preview=C.Seed;
    TestTrue(TEXT("Seed preview is editable"),FindInput(Workbench,"PreviewSeed").IsValid());
    Click(TEXT("换一个种子"));
    TestTrue(TEXT("Exploring a new seed leaves the draft intact"),!C.Draft.IsDirty());
    Click(TEXT("固定使用预览种子"));
    TestTrue(TEXT("Pinning a seed leaves electricity independent"),C.Data()->EventRules.FixedSeed==C.Seed &&
        !C.Data()->EventRules.bRandomSeed && C.Data()->Seed==Source->Seed);
    Click(TEXT("撤销"));
    Click(TEXT("恢复默认"));
    TestEqual(TEXT("Seed preview reset"),C.Seed,Preview);
    Click(TEXT("第 1 段"));
    TestTrue(TEXT("Set a period from the event inspector"),C.Data()->Event("EVT_PRINT_03")->Plan.Periods.Contains(1));
    Click(TEXT("撤销"));
    Click(TEXT("选项"));
    Click(TEXT("+  修改变量   /   Changes"));
    TestEqual(TEXT("Extend a choice effect"),C.Data()->Choice("TakeSheet")->Changes.Num(),Source->Choice("TakeSheet")->Changes.Num()+1);
    Click(TEXT("撤销"));
    Click(TEXT("任务线"));
    Click(TEXT("+  任务线列表   /   Threads"));
    TestEqual(TEXT("Edit a thread"),C.Data()->EventRules.Threads.Num(),Source->EventRules.Threads.Num()+1);
    Click(TEXT("撤销"));
    Click(TEXT("变量"));
    Click(TEXT("+  自定义变量   /   StoryVariables"));
    TestEqual(TEXT("Edit a story variable"),C.Data()->StoryVariables.Num(),Source->StoryVariables.Num()+1);
    Click(TEXT("撤销"));
    TestFalse(TEXT("No seed edits left"),C.Draft.IsDirty());
    C.SelectEvent("CatDoor","CatDismiss");
    C.Memory=EShiftMemory::Operator;
    Click(TEXT("隔离试跑"));
    Click(TEXT("查看本种子的候选顺序  →"));
    TestTrue(TEXT("Inspecting a plan preserves the selected route"),C.OptionId=="CatDismiss" &&
        C.Memory==EShiftMemory::Operator && C.Page==EWorkbenchPage::Seeds);
    Click(TEXT("案件种子"));
    const auto& Rules=Source->CaseRules;
    if (!TestTrue(TEXT("Multiple authored scenes and shared preview"),Rules.Scenes.Num()>=2 &&
        !Rules.Traits.IsEmpty() && C.Seed==Preview && FindInput(Workbench,"PreviewSeed").IsValid())) return false;
    const auto& Scene=Rules.Scenes[0];
    auto CardId=[](FName Id){return FName(*(TEXT("Case.")+Id.ToString()+TEXT(".1")));};
    TestTrue(TEXT("Author sees generated cast"),FindCard(Workbench,CardId(Scene.Id)).IsValid());
    const FName Trait=Rules.Traits[0].Id;
    Click(Scene.Fixed.Contains(Trait)?TEXT("● 固定"):TEXT("○ 固定"));
    const auto& Edited=C.Data()->CaseRules.Scenes[0];
    TestTrue(TEXT("Toggling fixed traits preserves scene membership and excludes the draw pool"),
        Edited.Allowed.Contains(Trait) && Edited.Fixed.Contains(Trait)!=Scene.Fixed.Contains(Trait) &&
        !Edited.Pool.Contains(Trait));
    Click(TEXT("撤销"));
    Click(TEXT("场景规则"));
    TestTrue(TEXT("Edit counts and lead intervals"),FindInput(Workbench,"People").IsValid() &&
        FindInput(Workbench,"RandomCount").IsValid() && FindInput(Workbench,"LeadInterval").IsValid());
    Click(TEXT("公开条件"));
    Click(TEXT("+  另设人物公开条件   /   Appearances"));
    TestEqual(TEXT("Per-slot gates"),C.Data()->CaseRules.Scenes[0].Appearances.Num(),Scene.Appearances.Num()+1);
    Click(TEXT("撤销"));
    Click(TEXT("姓名池"));
    Click(TEXT("+ 新增姓名"));
    TestEqual(TEXT("Shared names"),C.Data()->CaseRules.Names.Num(),Rules.Names.Num()+1);
    Click(TEXT("撤销"));
    Click(TEXT("要素库"));
    Click(TEXT("+ 新建要素"));
    TestEqual(TEXT("Shared traits"),C.Data()->CaseRules.Traits.Num(),Rules.Traits.Num()+1);
    Click(TEXT("撤销"));
    Click(TEXT("+ 新建场景"));
    TestTrue(TEXT("An incomplete scene blocks generation"),C.Data()->CaseRules.Scenes.Num()==Rules.Scenes.Num()+1 &&
        !C.Problems().IsEmpty());
    Click(TEXT("撤销"));
    const auto& Second=Rules.Scenes[1];
    Click(*FString::Printf(TEXT("%s    /    %d 人   %d 间谍"),*Second.Label,Second.People,Second.Spies));
    TestTrue(TEXT("Inspect hidden second scene without changing the draft or event route"),
        FindCard(Workbench,CardId(Second.Id)).IsValid() && !C.Draft.IsDirty() && C.OptionId=="CatDismiss");
    Click(TEXT("种子调度"));
    C.SelectEvent("EVT_PRINT_03","TakeSheet");
    Click(TEXT("事件"));
    Click(TEXT("事件流程"));
    TestEqual(TEXT("Source unchanged"),AuthoringSnapshot::Export(*Source,URoomProfile::LoadDefault()),Initial);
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
            TestTrue(TEXT("Render Slate"),SaveShot(Workbench,Dir/TEXT("Workbench.png")));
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
            Workbench->OpenCase("Events","EVT_PRINT_03","TakeSheet");
            Workbench->Refresh();
        },1.0f));
        ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this,Window,Workbench,Dir]{
            TestTrue(TEXT("Render graph"),SaveShot(Workbench,Dir/TEXT("CaseGraph.png")));
            auto& Controller=Workbench->C;
            const auto Slice=Controller.CaseSlice(AuthoringCase::Build(*Controller.Data()));
            const int32 Paper=Slice.Clues.IndexOfByKey("Third");
            const int32 Person=Controller.Data()->Characters->GetRowNames().IndexOfByKey("Aaron");
            const int32 Leave=Slice.Ports.IndexOfByPredicate([](const auto& Port){return Port.Option=="Leave";});
            TestTrue(TEXT("Slate drag to a suspect"),TestDrop(Workbench,Paper,2,Person) &&
                Controller.Data()->Clue("Third")->MatchPersonIds.Contains("Aaron"));
            Controller.History(false);
            TestTrue(TEXT("Slate drag to a vacant branch"),TestDrop(Workbench,Paper,0,Leave) &&
                Controller.Data()->Choice("Leave")->GrantClue=="Third");
            Controller.History(false);
            TestFalse(TEXT("No persistent edits after drops"),Controller.Draft.IsDirty());
            TestTrue(TEXT("Real playback"),Controller.PlayerPreview());
            Controller.Case.Frame=3;
            Workbench->Refresh();
        },.6f));
        ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this,Window,Workbench,Dir]{
            TestTrue(TEXT("Render player frame"),SaveShot(Workbench,Dir/TEXT("CasePlayer.png")));
            Workbench->Show(EWorkbenchPage::Space);
            Workbench->Refresh();
        },.6f));
        ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this,Window,Workbench,Dir]{
            TestTrue(TEXT("Render room"),SaveShot(Workbench,Dir/TEXT("RoomSpace.png")));
            Workbench->Show(EWorkbenchPage::Camera);
            Workbench->Refresh();
        },.6f));
        ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this,Window,Workbench,Dir]{
            TestTrue(TEXT("Render cameras"),SaveShot(Workbench,Dir/TEXT("RoomCamera.png")));
            Workbench->Show(EWorkbenchPage::Cues);
            Workbench->Refresh();
        },.6f));
        ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this,Window,Workbench,Dir]{
            TestTrue(TEXT("Render cues"),SaveShot(Workbench,Dir/TEXT("RoomCues.png")));
            Workbench->C.SelectTable("Settings");
            Workbench->Show(EWorkbenchPage::Library);
            Workbench->Refresh();
        },.6f));
        ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this,Window,Workbench,Dir]{
            TestTrue(TEXT("Render resource settings"),SaveShot(Workbench,Dir/TEXT("Resources.png")));
            const auto Field=FindInput(Workbench,"HourlyCost.Water");
            if (TestTrue(TEXT("Water step input"),Field.IsValid()))
            {
                auto& Editor=Workbench->C;
                auto Fill=[&](const TCHAR* Text){
                    FSlateApplication::Get().SetKeyboardFocus(Field,EFocusCause::SetDirectly);
                    Field->SetText(FText::FromString(Text));
                    FSlateApplication::Get().ClearKeyboardFocus();
                };
                const float OriginalValue=Editor.Data()->HourlyCost.Water;
                Fill(TEXT("0.25"));
                TestTrue(TEXT("Quarter units are rejected"),Editor.bError && !Editor.Draft.IsDirty());
                const float Next=OriginalValue==1.5f ? .5f : 1.5f;
                Fill(Next==1.5f ? TEXT("1.5") : TEXT("0.5"));
                TestEqual(TEXT("Half units round-trip through the input"),Editor.Data()->HourlyCost.Water,Next);
                Editor.History(false);
                TestFalse(TEXT("Undo water cost"),Editor.Draft.IsDirty());
            }
            Workbench->OpenSeedEvent(Workbench->C.Data()->Event("CatDoor") ? FName("CatDoor") : FName("EVT_PRINT_03"));
            Workbench->Refresh();
        },.6f));
        ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this,Window,Workbench,Dir]{
            TestTrue(TEXT("Render complete authored seed plan"),SaveShot(Workbench,Dir/TEXT("SeedPlan.png")));
            Workbench->SceneIndex=0;
            Workbench->CaseTab=SAuthoringWorkbench::ECaseTab::Matrix;
            Workbench->Show(EWorkbenchPage::CaseSeeds);
            Workbench->Refresh();
        },.6f));
        ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this,Window,Workbench,Dir]{
            TestTrue(TEXT("Render generated cases"),SaveShot(Workbench,Dir/TEXT("CaseSeeds.png")));
            Window->RequestDestroyWindow();
        },.6f));
    }
    return true;
}
#endif
