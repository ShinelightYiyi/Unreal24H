#include "SAuthoringWorkbench.h"
#include "Framework/Docking/TabManager.h"
#include "Misc/CoreDelegates.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"

namespace
{
    const FName TabId("SurvivorAuthoring");
    FText Title() { return FText::FromString(TEXT("24 小时 · 玩法工作台")); }
    void OpenWorkbench() { FGlobalTabmanager::Get()->TryInvokeTab(TabId); }
}

class FSurvivorEditorModule final : public IModuleInterface
{
public:
    void StartupModule() override
    {
        if (!GIsEditor || IsRunningCommandlet() || IsRunningGame()) return;
        bRegistered = true;
        FGlobalTabmanager::Get()->RegisterNomadTabSpawner(TabId,FOnSpawnTab::CreateRaw(this,&FSurvivorEditorModule::Spawn))
            .SetDisplayName(Title()).SetMenuType(ETabSpawnerMenuType::Hidden);
        UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this,&FSurvivorEditorModule::Menu));
        if (FParse::Param(FCommandLine::Get(),TEXT("SurvivorAuthoring")))
            Startup = FCoreDelegates::OnFEngineLoopInitComplete.AddStatic(&OpenWorkbench);
    }

    void ShutdownModule() override
    {
        if (!bRegistered) return;
        FCoreDelegates::OnFEngineLoopInitComplete.Remove(Startup);
        UToolMenus::UnRegisterStartupCallback(this);
        UToolMenus::UnregisterOwner(this);
        FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(TabId);
    }

private:
    bool bRegistered = false;
    FDelegateHandle Startup;
    void Menu()
    {
        FToolMenuOwnerScoped Owner(this);
        UToolMenu* Tools = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools");
        Tools->FindOrAddSection("Survivor").AddMenuEntry(TabId,Title(),
            FText::FromString(TEXT("编辑密室事件、内容和班次，试跑并检查草稿")),FSlateIcon(),
            FUIAction(FExecuteAction::CreateStatic(&OpenWorkbench)));
    }
    TSharedRef<SDockTab> Spawn(const FSpawnTabArgs&)
    {
        auto Workbench = SNew(SAuthoringWorkbench);
        return SNew(SDockTab).TabRole(ETabRole::NomadTab)
            .OnCanCloseTab(SDockTab::FCanCloseTab::CreateSP(Workbench,&SAuthoringWorkbench::CanClose))
            [Workbench];
    }
};

IMPLEMENT_MODULE(FSurvivorEditorModule, SurvivorEditor)
