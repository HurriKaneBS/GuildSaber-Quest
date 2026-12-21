#pragma once

#include "GS_Utils.hpp"
#include "GS_Config.hpp"
#include "GS_Runtime.hpp"

#include <CP_SDK/UI/Components/CFloatingPanel.hpp>
#include <CP_SDK/UI/ViewController.hpp>
#include <CP_SDK/XUI/XUI.hpp>
#include <CP_SDK_BS/Game/Logic.hpp>
#include <CP_SDK_BS/UI/HMUIViewFlowCoordinator.hpp>
#include <CP_SDK_BS/UI/ViewController.hpp>

#include <HMUI/ImageView.hpp>
#include <UnityEngine/Texture2D.hpp>

#include <array>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace GS {

    ////////////////////////////////////////////////////////////////////////////
    // Messages
    ////////////////////////////////////////////////////////////////////////////

    struct PlayerCardActionMessage
    {
        enum class EKind
        {
            OpenActions,
            CloseActions,
            SelectGuild,
            SelectContext,
            OpenSettings,
            OpenPlaylists,
            OpenWebsite,
            Retry,
        };

        EKind kind = EKind::OpenActions;
        int   guildId = 0;
        int   contextId = 0;
    };

    struct PlayerCardSettingsMessage
    {
        enum class EKind
        {
            SetEnabled,
            SetShowProgress,
            SetShowHandle,
            SetColorMode,
            SetMainColor,
            SetGradientStart,
            SetGradientEnd,
            ResetTimer,
            ResetMenuPosition,
            ResetGameplayPosition,
        };

        EKind                   kind = EKind::SetEnabled;
        bool                    boolValue = false;
        EPlayerCardColorMode    colorMode = EPlayerCardColorMode::Automatic;
        UnityEngine::Color      color;
    };

    ////////////////////////////////////////////////////////////////////////////
    // PlayerCardViewState
    ////////////////////////////////////////////////////////////////////////////

    struct PlayerCardViewState
    {
        enum class EKind
        {
            Loading,
            Unavailable,
            Ready,
            Actions,
        };

        EKind                       kind = EKind::Loading;
        std::string                 message;
        bool                        canRetry = true;
        PlayerCardReady             ready;
        PlayerCardActionData        actions;
        UnityEngine::Texture2D*     avatar = nullptr;
        UnityEngine::Texture2D*     guildIcon = nullptr;
    };

    ////////////////////////////////////////////////////////////////////////////
    // PlayerCardView (floating card, Classic layout from the PCVR version)
    ////////////////////////////////////////////////////////////////////////////

    class PlayerCardView : public CP_SDK::UI::ViewController
    {
        CP_SDK_IL2CPP_INHERIT("GuildSaber", PlayerCardView, CP_SDK::UI::ViewController);
        CP_SDK_IL2CPP_DECLARE_CTOR_CHILD(PlayerCardView);
        CP_SDK_IL2CPP_DECLARE_DTOR_MONOBEHAVIOUR_CHILD(PlayerCardView);

        public:

            void Render(const PlayerCardViewState& p_State);
            void RenderTimer(int p_Hours, int p_Minutes, int p_Seconds);
            void SetPlayTimeVisible(bool p_Visible);

            std::function<void(PlayerCardActionMessage)>        OnAction;
            std::function<void(UnityEngine::Vector2)>          OnRequestSize;

        private:
            void OnViewCreation_Impl();
            void OnViewDestruction_Impl();

            void ApplyState(const PlayerCardViewState& p_State);
            void RenderReady(const PlayerCardViewState& p_State);
            void RenderActions(const PlayerCardActionData& p_Data);
            void RenderPoints(const std::vector<PlayerCardPoint>& p_Points);
            void RenderCategoriesPage();
            void ApplyPalette(HMUI::ImageView* p_Image, const PlayerCardPalette& p_Palette);
            void Send(PlayerCardActionMessage p_Message);

            std::shared_ptr<CP_SDK::XUI::XUIHLayout> BuildHeader();
            void BuildTrophies();
            void BuildCategories();
            void BuildActions();
            void BuildMessage();
            void BuildLoading();

            bool                        m_Ready = false;
            bool                        m_HasPending = false;
            PlayerCardViewState         m_Pending;

            // Classic layout
            std::shared_ptr<CP_SDK::XUI::XUIVLayout>        m_Root;
            std::shared_ptr<CP_SDK::XUI::XUIVLayout>        m_BorderLayout;
            CP_SDK::Utils::MonoPtr<HMUI::ImageView>         m_Border;
            CP_SDK::Utils::MonoPtr<HMUI::ImageView>         m_Divider;

            std::shared_ptr<CP_SDK::XUI::XUIIconButton>     m_PlayerImage;
            std::shared_ptr<CP_SDK::XUI::XUIText>           m_Time;
            std::shared_ptr<CP_SDK::XUI::XUIText>           m_PlayerName;
            std::shared_ptr<CP_SDK::XUI::XUIText>           m_PlayerPasses;
            std::shared_ptr<CP_SDK::XUI::XUIText>           m_Level;
            std::shared_ptr<CP_SDK::XUI::XUIImage>          m_GuildImage;
            std::shared_ptr<CP_SDK::XUI::XUIHLayout>        m_Points;
            std::vector<std::shared_ptr<CP_SDK::XUI::XUIText>> m_PointTexts;

            // Trophies
            std::shared_ptr<CP_SDK::XUI::XUIHLayout>        m_Trophies;
            std::array<std::shared_ptr<CP_SDK::XUI::XUIText>, 5> m_TrophyTexts;

            // Categories
            std::shared_ptr<CP_SDK::XUI::XUIVLayout>        m_Categories;
            std::shared_ptr<CP_SDK::XUI::XUIHLayout>        m_Pager;
            std::shared_ptr<CP_SDK::XUI::XUISecondaryButton> m_PageLeft;
            std::shared_ptr<CP_SDK::XUI::XUISecondaryButton> m_PageRight;
            std::shared_ptr<CP_SDK::XUI::XUIText>           m_AvgText;
            std::shared_ptr<CP_SDK::XUI::XUIText>           m_BalanceDots;
            std::shared_ptr<CP_SDK::XUI::XUIText>           m_BalanceValue;
            std::array<std::shared_ptr<CP_SDK::XUI::XUIText>, 6> m_CategoryNames;
            std::array<std::shared_ptr<CP_SDK::XUI::XUIText>, 6> m_CategoryLevels;

            std::vector<PlayerCardCategoryLevel>            m_CategoriesData;
            UnityEngine::Color                              m_CategoryAccent;
            int                                             m_Page = 0;

            // Actions
            std::shared_ptr<CP_SDK::XUI::XUIVLayout>        m_Actions;
            std::shared_ptr<CP_SDK::XUI::XUIHLayout>        m_GuildSelector;
            std::array<std::shared_ptr<CP_SDK::XUI::XUIIconButton>, 6> m_GuildButtons;
            std::array<int, 6>                              m_GuildButtonIds = { -1, -1, -1, -1, -1, -1 };
            std::shared_ptr<CP_SDK::XUI::XUIDropdown>       m_ContextDropdown;
            bool                                            m_RenderingActions = false;
            PlayerCardActionData                            m_ActionData;

            // Message (unavailable)
            std::shared_ptr<CP_SDK::XUI::XUIVLayout>        m_Message;
            std::shared_ptr<CP_SDK::XUI::XUIText>           m_MessageText;
            std::shared_ptr<CP_SDK::XUI::XUISecondaryButton> m_Retry;

            // Loading
            std::shared_ptr<CP_SDK::XUI::XUIVLayout>        m_Loading;
            CP_SDK::Utils::MonoPtr<UnityEngine::GameObject> m_LoadingControlGO;
    };


    ////////////////////////////////////////////////////////////////////////////
    // Guild picker
    ////////////////////////////////////////////////////////////////////////////

    class GuildPickerView : public CP_SDK_BS::UI::ViewController
    {
        CP_SDK_IL2CPP_INHERIT("GuildSaber", GuildPickerView, CP_SDK_BS::UI::ViewController);
        CP_SDK_IL2CPP_DECLARE_CTOR_CHILD(GuildPickerView);
        CP_SDK_IL2CPP_DECLARE_DTOR_MONOBEHAVIOUR_CHILD(GuildPickerView);

        public:

            void Render(const std::vector<PlayerCardGuild>& p_Guilds);

            std::function<void(int)> OnGuildSelected;

        private:
            void OnViewCreation_Impl();
            void RenderGuilds();

            struct ButtonEntry
            {
                std::shared_ptr<CP_SDK::XUI::XUISecondaryButton>    button;
                std::shared_ptr<CP_SDK::XUI::XUIIconButton>         icon;
                std::shared_ptr<CP_SDK::XUI::XUIText>               name;
                int                                                 guildId = 0;
            };

            std::shared_ptr<CP_SDK::XUI::XUIVScrollView> m_GuildList;
            std::vector<ButtonEntry>                    m_Buttons;
            std::vector<PlayerCardGuild>                m_Guilds;
            bool                                        m_IsReady = false;
    };


    class GuildPickerFlowCoordinator : public CP_SDK_BS::UI::HMUIViewFlowCoordinator
    {
        CP_SDK_IL2CPP_INHERIT("GuildSaber", GuildPickerFlowCoordinator, CP_SDK_BS::UI::HMUIViewFlowCoordinator);
        CP_SDK_IL2CPP_DECLARE_CTOR_CHILD(GuildPickerFlowCoordinator);
        CP_SDK_IL2CPP_DECLARE_DTOR_MONOBEHAVIOUR_CHILD(GuildPickerFlowCoordinator);

        public:
            static GuildPickerFlowCoordinator* Instance();

            void Show(const std::vector<PlayerCardGuild>& p_Guilds, std::function<void(int)> p_Selected);

        private:
            CP_SDK::Utils::MonoPtr<GuildPickerView> m_View;
            std::function<void(int)>                m_Selected;
    };


    ////////////////////////////////////////////////////////////////////////////
    // PlayerCardManager
    ////////////////////////////////////////////////////////////////////////////

    enum class EPlayerCardPlacement
    {
        Inactive,
        Menu,
        GameplayRunning,
        GameplayPaused,
    };

    class PlayerCardManager
    {
        public:
            static PlayerCardManager& Instance();

            void Initialize();
            void SetPaused(bool p_Paused);
            void OnSceneChanged(CP_SDK_BS::Game::Logic::ESceneType p_Scene);
            void MoveToActiveScene();

            void TickPlayTime();
            int  GetPlayTimeHours() const;
            int  GetPlayTimeMinutes() const;
            int  GetPlayTimeSeconds() const;

        private:
            enum class EPage
            {
                Ready,
                Actions,
            };

            struct Session
            {
                bool                        active = false;
                uint64_t                    id = 0;
                std::shared_ptr<Snapshot>   snapshot;
                EPage                       page = EPage::Ready;
                UnityEngine::Texture2D*     avatar = nullptr;
                UnityEngine::Texture2D*     guildIcon = nullptr;
                bool                        guildIconsRequested = false;
            };

            void OnRuntimeStateChanged(const RuntimeState& p_State);
            void OnActionRequested(const PlayerCardActionMessage& p_Message);
            void OnSettingsChanged(const PlayerCardSettingsMessage& p_Message);
            void OnTransformChanged(const CardTransformCfg& p_Transform);
            void OnPanelSizeRequested(UnityEngine::Vector2 p_Size);

            void SetPageAndRender(EPage p_Page);
            void RenderSession();
            void RenderSettings();
            void LoadReadyAssets(uint64_t p_SessionId);
            void LoadGuildIcons(uint64_t p_SessionId);

            void ApplyVisibility();
            void SetTransform(const CardTransformCfg& p_Transform);

            void InitPlayTime();
            void ResetPlayTime();
            void SavePlayTime(bool p_SaveConfig);

            bool                        m_Initialized = false;
            EPlayerCardPlacement        m_Placement = EPlayerCardPlacement::Inactive;
            Session                     m_Session;
            uint64_t                    m_NextSessionId = 1;

            CP_SDK::Utils::MonoPtr<UnityEngine::GameObject>                         m_PanelRoot;
            CP_SDK::Utils::MonoPtr<CP_SDK::UI::Components::CFloatingPanel>          m_Panel;
            CP_SDK::Utils::MonoPtr<PlayerCardView>                                  m_View;

            float                       m_PlayTimeAdded = 0.0f;
            float                       m_PlayTimeLast = 0.0f;
            float                       m_PlayTimeSaveAccumulator = 0.0f;
            int                         m_PlayTimeDay = -1;
    };

}

CP_SDK_IL2CPP_INHERIT_HELPERS(GS::PlayerCardView);
CP_SDK_IL2CPP_INHERIT_HELPERS(GS::GuildPickerView);
CP_SDK_IL2CPP_INHERIT_HELPERS(GS::GuildPickerFlowCoordinator);
