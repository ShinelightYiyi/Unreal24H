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
#include "Widgets/Layout/SScrollBox.h"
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
    TestTrue(TEXT("Generated links are read-only"),FindCard(Workbench,"Case.1.0").IsValid());
    Click(TEXT("查看玩家所见   →"));
    Click(TEXT("05:00"));
    TestTrue(TEXT("Player hour"),C.Case.bPlayer && C.Case.Frame==5);
    Click(TEXT("返回作者视图"));
    Click(TEXT("撤销"));
    TestFalse(TEXT("Preview did not edit content"),C.Draft.IsDirty());
    Click(TEXT("事件流程"));
    C.Edit([](UShiftSettings& Data){Data.Options->FindRow<FDeskChoiceRow>("TakeSheet",TEXT("Test"))->FollowHour=2;});
    TestTrue(TEXT("Invalid callback refused"),!C.Problems().IsEmpty() && !C.Simulate());
    C.History(false);
    TestTrue(TEXT("Duplicate independent branch"),C.Duplicate("TestPaper_Copy",false) && C.Data()->Choice("TestPaper_Copy")->Action=="TestPaper_Copy");
    TestTrue(TEXT("Reorder"),C.Reorder(-1));
    TestTrue(TEXT("Unlink and relink"),C.Unlink() && C.Link("TestPaper_Copy"));
    TestTrue(TEXT("Clone event"),C.Duplicate("TestEvent_Copy",true) && C.Data()->Event("TestEvent_Copy")->Chance==0);
    TestTrue(TEXT("Reject duplicate"),!C.Duplicate("TestEvent_Copy",true));
    Click(TEXT("内容库"));
    TestTrue(TEXT("Start with survival only"),FindInput(Workbench,"HourlyCost.Water").IsValid() &&
        !FindInput(Workbench,"Seed") && !FindInput(Workbench,"BackupRosterHour"));
    Click(TEXT("电力与调压"));
    TestTrue(TEXT("Electrical seed belongs to power"),FindInput(Workbench,"Seed").IsValid() && !FindInput(Workbench,"EndHour"));
    Click(TEXT("调查与举报"));
    TestTrue(TEXT("Investigation owns the pin reward"),FindInput(Workbench,"MatchSanity").IsValid() && !FindInput(Workbench,"Seed"));
    Click(TEXT("班次与存档"));
    TestTrue(TEXT("Shift length only here"),FindInput(Workbench,"EndHour").IsValid() && !FindInput(Workbench,"MatchSanity"));
    Click(TEXT("演播室抢答"));
    TestTrue(TEXT("Quiz without shift fields"),FindInput(Workbench,"CorrectIndex").IsValid() && !FindInput(Workbench,"EndHour"));
    Click(TEXT("基础行动"));
    const auto Actions=C.LibraryRows();
    for (FName Id:C.Data()->Actions->GetRowNames())
        TestEqual(TEXT("Branch actions only appear with their options"),Actions.Contains(Id),C.Data()->Action(Id)->Verb!=EDeskVerb::Option);
    C.SelectLibrary("Actions","Pin");
    Workbench->Refresh();
    TestTrue(TEXT("Mandatory free action hides invalid overrides"),!FindInput(Workbench,"Hours") &&
        !FindInput(Workbench,"MinTrust") && !FindInput(Workbench,"Cost.Water"));
    C.Edit([](UShiftSettings& D){
        auto* A=D.Actions->FindRow<FDeskActionRow>("Pin",TEXT("OldDraft"));
        A->Hours=1;
        A->MinTrust=10;
    });
    Workbench->Refresh();
    TestTrue(TEXT("A broken fixed action can be repaired"),FindInput(Workbench,"Hours").IsValid() && FindInput(Workbench,"MinTrust").IsValid());
    Click(TEXT("撤销"));
    C.SelectLibrary("Actions","Search");
    Workbench->Refresh();
    TestTrue(TEXT("Fixed duration with editable requirements"),!FindInput(Workbench,"Hours") &&
        FindInput(Workbench,"MinTrust").IsValid() && FindInput(Workbench,"Cost.Water").IsValid());
    Click(TEXT("物资与设备"));
    C.SelectLibrary("Items","MindGauge");
    Workbench->Refresh();
    TestFalse(TEXT("Passive item has no use controls"),FindInput(Workbench,"Restore.Water").IsValid());
    C.Edit([](UShiftSettings& D){D.Items->FindRow<FSupplyRow>("MindGauge",TEXT("OldDraft"))->Restore.Water=1.f;});
    Workbench->Refresh();
    TestTrue(TEXT("A conflicting passive restore remains editable"),FindInput(Workbench,"Restore.Water").IsValid());
    Click(TEXT("撤销"));
    C.SelectLibrary("Items","Bottle");
    Workbench->Refresh();
    const auto SupplyCaption=Workbench->ReferenceLabel("Items","Bottle");
    TestTrue(TEXT("Show the readable name and stable id together"),SupplyCaption.Contains(C.Data()->Item("Bottle")->Label) && SupplyCaption.Contains(TEXT("Bottle")));
    Workbench->PendingIds.Add("Items",TEXT("TestBottle_Copy"));
    Click(TEXT("复制当前物资"));
    const auto* Item=C.Data()->Item("TestBottle_Copy");
    TestTrue(TEXT("New stock starts empty"),Item && !Item->Initial && !Item->InBag && C.LibraryRow=="TestBottle_Copy" &&
        FindInput(Workbench,"Restore.Water").IsValid());
    Click(TEXT("人物与场景  →"));
    TestTrue(TEXT("Generated cases have a separate destination"),C.Page==EWorkbenchPage::CaseSeeds);
    Click(TEXT("内容库"));
    Click(TEXT("地点关键词与行为  →"));
    TestTrue(TEXT("Lead editor"),C.Page==EWorkbenchPage::CaseSeeds && FindInput(Workbench,"LeadCount").IsValid() &&
        FindInput(Workbench,"SuspectPercent").IsValid() && FindInput(Workbench,"FalsePercent").IsValid() &&
        FindInput(Workbench,"LeadInterval").IsValid());
    const auto Count=C.Data()->CaseRules.Scenes[0].Activities.Num();
    Click(TEXT("+ 新建行为"));
    TestEqual(TEXT("Add one activity"),C.Data()->CaseRules.Scenes[0].Activities.Num(),Count+1);
    Click(TEXT("撤销"));
    TestEqual(TEXT("Undo activity"),C.Data()->CaseRules.Scenes[0].Activities.Num(),Count);
    Click(TEXT("内容库"));
    C.SelectEvent("Union");
    Click(TEXT("事件与选项  →"));
    TestTrue(TEXT("Callbacks have no lottery"),!FindInput(Workbench,"Chance") && !FindInput(Workbench,"Priority"));
    Click(TEXT("内容库"));
    Click(TEXT("触发条件与变量  →"));
    TestTrue(TEXT("Keep callback focus while inspecting the trigger"),C.Page==EWorkbenchPage::Seeds && C.EventId=="Union" &&
        !Press(Workbench,TEXT("+  前置数据条件   /   Conditions")));
    Workbench->bRoot=false;
    Workbench->Show(EWorkbenchPage::Review);
    Workbench->Refresh();
    C.SelectEvent("EVT_PRINT_03","TakeSheet");
    TestTrue(TEXT("Discard and reopen"),C.Reload() && !C.Draft.IsDirty());
    C.Simulate();
    Workbench->Show(EWorkbenchPage::Simulate);
    Workbench->Refresh();
    C.SelectLibrary("Survival");
    C.Reload();
    Workbench->Show(EWorkbenchPage::Flow);
    Workbench->Refresh();
    C.SelectEvent("EVT_PRINT_03","Leave");
    Workbench->Refresh();
    TestTrue(TEXT("Only a scheduled reply has a follow-up time"),!FindInput(Workbench,"FollowHour") && FindInput(Workbench,"Hours").IsValid());
    C.SelectEvent("EVT_PRINT_03","TakeSheet");
    Click(TEXT("空间交互"));
    auto Selected=[&](FName View,EDeskStation Station){
        const auto* H=C.Draft.Room()->FindHotspot(C.HotspotId);
        return H && H->FromZone==View && H->TargetZone.IsNone() && H->Station==Station &&
            C.ViewId==View && C.RoomPanel==Station;
    };
    Click(TEXT("配电箱"));
    TestTrue(TEXT("Power uses the door view"),Selected("Door",EDeskStation::Power));
    Click(TEXT("伏案休息"));
    TestTrue(TEXT("Rest stays at desk"),Selected("Desk",EDeskStation::Rest));
    Click(TEXT("食物与饮水"));
    if (!TestTrue(TEXT("Food and water use the supplies panel at desk"),Selected("Desk",EDeskStation::Supplies))) return false;
    Click(TEXT("鼠标中键"));
    TestTrue(TEXT("Physical gesture changed"),C.Draft.Room()->FindHotspot(C.HotspotId)->InputKey=="MiddleMouseButton");
    Click(TEXT("撤销"));
    Click(TEXT("镜头与灯光"));
    Click(TEXT("门口    /    Door"));
    TestTrue(TEXT("Camera chooser can rehearse door"),C.ViewId=="Door");
    auto PointsRight=[&](FName Id){return C.Draft.Room()->FindView(Id)->Arrow.IsRight(Id);};
    TestTrue(TEXT("Each default arrow is on its own side"),!PointsRight("Desk") && PointsRight("Door"));
    Click(TEXT("左侧"));
    TestTrue(TEXT("Editing the displayed arrow does not change the destination or its arrow"),
        !PointsRight("Door") && !PointsRight("Desk") && C.Draft.Room()->FindView("Door")->ReturnView=="Desk");
    Click(TEXT("撤销"));
    TestTrue(TEXT("Undo restores the door arrow"),PointsRight("Door") && !C.Draft.IsDirty());
    Click(TEXT("主桌面    /    Desk"));
    TestTrue(TEXT("Camera chooser can rehearse desk"),C.ViewId=="Desk");
    for (FName Destination:TArray<FName>{"Door","Desk"})
    {
        const auto Button=FindCard(Workbench,"RoomTurnArrow");
        if (!TestTrue(TEXT("Preview contains the shared arrow"),Button.IsValid())) return false;
        StaticCastSharedPtr<SButton>(Button)->SimulateClick();
        Workbench->Refresh();
        TestTrue(TEXT("Preview turns without editing the draft"),C.ViewId==Destination && !C.Draft.IsDirty());
    }
    Click(TEXT("右侧"));
    TestTrue(TEXT("Desk arrow can move to the right"),PointsRight("Desk"));
    Click(TEXT("还原当前视角箭头"));
    TestFalse(TEXT("Reset desk arrow"),PointsRight("Desk"));
    Click(TEXT("撤销"));
    TestTrue(TEXT("Reset is reversible"),PointsRight("Desk"));
    Click(TEXT("撤销"));
    Click(TEXT("转头手感"));
    auto Arrival=[&](){return C.Draft.Room()->FindView("Desk");};
    Click(TEXT("播放预览"));
    Click(TEXT("慢放 × 0.25"));
    TestFalse(TEXT("Turn previews do not write the draft"),C.Draft.IsDirty());
    Click(TEXT("先快后慢"));
    TestTrue(TEXT("Changing the arrival curve only affects one direction"),
        Arrival()->Curve.Evaluate(.5f)>.5f && FMath::IsNearlyEqual(C.Draft.Room()->FindView("Door")->Curve.Evaluate(.5f),.5f));
    Click(TEXT("撤销"));
    const auto Graph=FindCard(Workbench,"RoomTurnCurve");
    if (!TestTrue(TEXT("Turn chart is visible"),Graph.IsValid())) return false;
    {
        // In an 800 x 320 canvas the plot spans (48,282) to (546,30). Drag the lower handle.
        const auto G=FGeometry::MakeRoot(FVector2f(800,320),FSlateLayoutTransform());
        TSet<FKey> Keys{EKeys::LeftMouseButton};
        auto Pointer=[&](FVector2D P,FKey Key){return FPointerEvent(0,P,P,Keys,Key,0,FModifierKeysState());};
        Graph->OnMouseButtonDown(G,Pointer({214,282},EKeys::LeftMouseButton));
        Graph->OnMouseMove(G,Pointer({357,263},EKeys::Invalid));
        Graph->OnMouseMove(G,Pointer({297,219},EKeys::Invalid));
        TestFalse(TEXT("Dragging is local until release"),C.Draft.IsDirty());
        Keys.Reset();
        Graph->OnMouseButtonUp(G,Pointer({297,219},EKeys::LeftMouseButton));
        TestTrue(TEXT("Moving the first control handle edits both axes"),Arrival()->Curve.X1==.5f && Arrival()->Curve.Y1==.25f);
        Workbench->Refresh();
    }
    Click(TEXT("撤销"));
    TestFalse(TEXT("One undo reverts a full drag"),C.Draft.IsDirty());
    Click(TEXT("硬切"));
    TestTrue(TEXT("Hard cut skips turning and fading"),Arrival()->BlendSeconds==0 && Arrival()->FadeSeconds==0);
    Click(TEXT("平滑转头"));
    TestTrue(TEXT("Restore smooth defaults"),Arrival()->BlendSeconds==.45f && !C.Draft.IsDirty());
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
    Click(TEXT("要素分配"));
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
        FindInput(Workbench,"RandomCount").IsValid() && !FindInput(Workbench,"LeadInterval"));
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
            Workbench->SceneIndex=0;
            Workbench->OpenCase();
            Workbench->Refresh();
        },1.0f));
        ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this,Window,Workbench,Dir]{
            TestTrue(TEXT("Render graph"),SaveShot(Workbench,Dir/TEXT("CaseGraph.png")));
            auto& Controller=Workbench->C;
            TestTrue(TEXT("Generated links are visible"),FindCard(Workbench,"Case.1.0").IsValid());
            TestFalse(TEXT("Inspecting a lead leaves source unchanged"),Controller.Draft.IsDirty());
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
            TestTrue(TEXT("Show edge arrow settings"),Press(Workbench,TEXT("边缘箭头")));
            Workbench->Refresh();
        },.6f));
        ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this,Window,Workbench,Dir]{
            TestTrue(TEXT("Render arrow and projected click points"),SaveShot(Workbench,Dir/TEXT("RoomArrow.png")));
            TestTrue(TEXT("Show incoming turn settings"),Press(Workbench,TEXT("转头手感")));
            Workbench->Refresh();
        },.6f));
        ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this,Window,Workbench,Dir]{
            TestTrue(TEXT("Render turn chart and preview"),SaveShot(Workbench,Dir/TEXT("RoomTurn.png")));
            const auto Duration=FindInput(Workbench->Columns[1].ToSharedRef(),NAME_None);
            if (TestTrue(TEXT("Turn duration input"),Duration.IsValid()))
            {
                auto& Editor=Workbench->C;
                FSlateApplication::Get().SetKeyboardFocus(Duration,EFocusCause::SetDirectly);
                Duration->SetText(FText::FromString(TEXT("0.78")));
                FSlateApplication::Get().ClearKeyboardFocus();
                TestEqual(TEXT("Speed dial edits duration"),Editor.Draft.Room()->FindView(Editor.ViewId)->BlendSeconds,.78f);
                Editor.History(false);
                TestFalse(TEXT("Undo turn duration"),Editor.Draft.IsDirty());
            }
            TestTrue(TEXT("Show camera settings"),Press(Workbench,TEXT("机位与转场")));
            Workbench->Refresh();
        },.6f));
        ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this,Window,Workbench,Dir]{
            TestTrue(TEXT("Render cameras"),SaveShot(Workbench,Dir/TEXT("RoomCamera.png")));
            const auto Duration=FindInput(Workbench,"HourDisplaySeconds");
            if (TestTrue(TEXT("Hour display and sound delay inputs"),Duration.IsValid() && FindInput(Workbench,"EventSoundDelay").IsValid()))
            {
                auto& Editor=Workbench->C;
                const float Delay=Editor.Draft.Room()->EventSoundDelay;
                FSlateApplication::Get().SetKeyboardFocus(Duration,EFocusCause::SetDirectly);
                Duration->SetText(FText::FromString(TEXT("0.25")));
                FSlateApplication::Get().ClearKeyboardFocus();
                TestEqual(TEXT("Shorten the hour display"),Editor.Draft.Room()->HourDisplaySeconds,.25f);
                TestEqual(TEXT("The sound still starts before fade-in"),Editor.Draft.Room()->EventSoundDelay,FMath::Min(.2f,Delay));
                Editor.History(false);
                TestFalse(TEXT("Undo the timing edit as a single change"),Editor.Draft.IsDirty());
            }
            Workbench->Show(EWorkbenchPage::Cues);
            Workbench->Refresh();
        },.6f));
        ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this,Window,Workbench,Dir]{
            TestTrue(TEXT("Render cues"),SaveShot(Workbench,Dir/TEXT("RoomCues.png")));
            Workbench->C.Reload();
            Workbench->C.SelectLibrary("Survival");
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
            Workbench->C.Reload();
            Workbench->ActivityIndex=0;
            Workbench->CaseTab=SAuthoringWorkbench::ECaseTab::Activities;
            Workbench->Show(EWorkbenchPage::CaseSeeds);
            Workbench->Refresh();
        },.6f));
        ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this,Window,Workbench,Dir]{
            TestTrue(TEXT("Render generated case activities"),SaveShot(Workbench,Dir/TEXT("CaseActivities.png")));
            Window->RequestDestroyWindow();
        },.6f));
    }
    return true;
}
#endif
