#include "main.hpp"

#include "GS_Config.hpp"
#include "GS_Playlists.hpp"
#include "GS_PlayerCard.hpp"
#include "GS_RankedMap.hpp"
#include "GS_Runtime.hpp"
#include "GS_Settings.hpp"
#include "GS_Utils.hpp"

#include <CP_SDK_BS/Game/Logic.hpp>
#include <CP_SDK/Unity/MTCoroutineStarter.hpp>

#include <bsml/shared/BSML.hpp>
#include <custom-types/shared/coroutine.hpp>
#include <custom-types/shared/register.hpp>

#include <GlobalNamespace/GamePause.hpp>
#include <GlobalNamespace/MenuTransitionsHelper.hpp>
#include <System/Action_1.hpp>
#include <Zenject/DiContainer.hpp>

#include "scotland2/shared/modloader.h"

static modloader::ModInfo modInfo{MOD_ID, VERSION, 0};
// Stores the ID and version of our mod, and is sent to
// the modloader upon startup

// Loads the config from disk using our modInfo, then returns it for use
// other config tools such as config-utils don't use this config, so it can be
// removed if those are in use
Configuration& getConfig()
{
    static Configuration config(modInfo);
    return config;
}

// Called at the early stages of game loading
MOD_EXTERN_FUNC void setup(CModInfo* info) noexcept
{
    *info = modInfo.to_c();

    getConfig().Load();

    // File logging
    Paper::Logger::RegisterFileContextId(PaperLogger.tag);

    PaperLogger.info("Completed setup!");
}

//////////////////////////////////////////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

MAKE_HOOK_MATCH(GamePause_Pause, &GlobalNamespace::GamePause::Pause, void, GlobalNamespace::GamePause* self)
{
    GS::PlayerCardManager::Instance().SetPaused(true);
    GamePause_Pause(self);
}

MAKE_HOOK_MATCH(GamePause_WillResume, &GlobalNamespace::GamePause::WillResume, void, GlobalNamespace::GamePause* self)
{
    GS::PlayerCardManager::Instance().SetPaused(false);
    GamePause_WillResume(self);
}

MAKE_HOOK_MATCH(MenuTransitionsHelper_RestartGame, &GlobalNamespace::MenuTransitionsHelper::RestartGame, void,
    GlobalNamespace::MenuTransitionsHelper* self, System::Action_1<Zenject::DiContainer*>* finishCallback)
{
    GS::PlayerCardManager::Instance().MoveToActiveScene();
    MenuTransitionsHelper_RestartGame(self, finishCallback);
}

//////////////////////////////////////////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static custom_types::Helpers::Coroutine CoPlayTimeTick()
{
    while (true)
    {
        GS::TryGuarded("PlayTimeTick", []() -> void {
            GS::PlayerCardManager::Instance().TickPlayTime();
        });
        GS::TryGuarded("PollIdentity", []() -> void {
            GS::GuildSaberManager::Instance().PollIdentity();
        });
        GS::TryGuarded("PumpHttpResults", []() -> void {
            GS::PumpHttpResults();
        });
        co_yield nullptr;
    }
    co_return;
}

static bool s_MenuInitialized = false;
static bool s_MenuSceneLoadedFresh = false;

static void OnMenuSceneLoaded()
{
    s_MenuSceneLoadedFresh = true;
}

static void OnSceneChange(CP_SDK_BS::Game::Logic::ESceneType p_Scene)
{
    if (p_Scene != CP_SDK_BS::Game::Logic::ESceneType::Menu)
        return;

    if (!s_MenuInitialized)
    {
        // The first Menu event fires while the MainMenu scene is still activating.
        // Wait for OnMenuSceneLoaded so that UI templates and scene objects exist.
        if (!s_MenuSceneLoadedFresh)
            return;

        s_MenuSceneLoadedFresh = false;
        s_MenuInitialized = true;

        GS::LogI("Menu scene loaded, initializing GuildSaber...");

        GS::TryGuarded("PlayerCardManager.Initialize", []() -> void {
            GS::PlayerCardManager::Instance().Initialize();
        });

        GS::TryGuarded("BSML.RegisterMenuButton", []() -> void {
            BSML::Register::RegisterMenuButton("Guild Saber", "", []() -> void {
                GS::TryGuarded("GuildSaberSettings.Present", []() -> void {
                    GS::GuildSaberSettingsFlowCoordinator::Instance()->Present(false);
                });
            });
        });

        GS::TryGuarded("StartPlayTimeTick", []() -> void {
            CP_SDK::Unity::MTCoroutineStarter::Start(custom_types::Helpers::CoroutineHelper::New(CoPlayTimeTick()));
        });

        GS::TryGuarded("RankedMapManager.Initialize", []() -> void {
            GS::RankedMapManager::Instance().Initialize();
        });

        GS::TryGuarded("GuildSaberManager.ReInitializeAsync", []() -> void {
            GS::GuildSaberManager::Instance().ReInitializeAsync();
        });

        GS::LogI("GuildSaber menu init finished.");
        return;
    }

    GS::TryGuarded("RankedMapManager.BindSceneObjects", []() -> void {
        GS::RankedMapManager::Instance().BindSceneObjects();
    });

    GS::TryGuarded("GuildSaberManager.PollIdentity", []() -> void {
        GS::GuildSaberManager::Instance().PollIdentity();
    });
}

// Called later on in the game loading - a good time to install function hooks
MOD_EXTERN_FUNC void late_load() noexcept
{
    il2cpp_functions::Init();

    GS::ConfigLoad();

    GS::TryGuarded("PlaylistFolderManager.ResyncActive", []() -> void {
        GS::PlaylistFolderManager::Instance().ResyncActive();
    });

    PaperLogger.info("Installing hooks...");
    INSTALL_HOOK(PaperLogger, GamePause_Pause);
    INSTALL_HOOK(PaperLogger, GamePause_WillResume);
    INSTALL_HOOK(PaperLogger, MenuTransitionsHelper_RestartGame);
    PaperLogger.info("Installed all hooks!");

    custom_types::Register::AutoRegister();

    CP_SDK_BS::Game::Logic::OnMenuSceneLoaded += []() -> void {
        OnMenuSceneLoaded();
    };
    CP_SDK_BS::Game::Logic::OnSceneChange += [](CP_SDK_BS::Game::Logic::ESceneType p_Scene) -> void {
        OnSceneChange(p_Scene);
    };
}
