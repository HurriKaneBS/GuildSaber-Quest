#pragma once

#include "GS_PlayerCard.hpp"

#include <CP_SDK/XUI/XUI.hpp>
#include <CP_SDK_BS/UI/HMUIViewFlowCoordinator.hpp>
#include <CP_SDK_BS/UI/ViewController.hpp>

#include <functional>
#include <memory>

namespace GS {

    ////////////////////////////////////////////////////////////////////////////
    // Player card settings
    ////////////////////////////////////////////////////////////////////////////

    struct PlayerCardSettingsState
    {
        bool                    enabled = true;
        bool                    showProgress = true;
        bool                    showHandle = false;
        bool                    canCustomize = false;
        EPlayerCardColorMode    colorMode = EPlayerCardColorMode::Automatic;
        UnityEngine::Color      mainColor;
        UnityEngine::Color      gradientStart;
        UnityEngine::Color      gradientEnd;

        static PlayerCardSettingsState Create(const PlayerCardConfigCfg& p_Config, bool p_CanCustomize);
    };

    class PlayerCardSettingsView : public CP_SDK_BS::UI::ViewController
    {
        CP_SDK_IL2CPP_INHERIT("GuildSaber", PlayerCardSettingsView, CP_SDK_BS::UI::ViewController);
        CP_SDK_IL2CPP_DECLARE_CTOR_CHILD(PlayerCardSettingsView);
        CP_SDK_IL2CPP_DECLARE_DTOR_MONOBEHAVIOUR_CHILD(PlayerCardSettingsView);

        public:

            void Render(const PlayerCardSettingsState& p_State);
            void Send(const PlayerCardSettingsMessage& p_Message);

            std::function<void(const PlayerCardSettingsMessage&)> OnMessageSent;

        private:
            void OnViewCreation_Impl();
            std::shared_ptr<CP_SDK::XUI::XUIHLayout> MakeToggleRow(std::u16string_view p_Label, std::shared_ptr<CP_SDK::XUI::XUIToggle>& p_Toggle,
                std::function<PlayerCardSettingsMessage(bool)> p_Message);

            bool                                                m_IsReady = false;
            bool                                                m_HasPending = false;
            PlayerCardSettingsState                             m_Pending;

            std::shared_ptr<CP_SDK::XUI::XUIToggle>              m_Enabled;
            std::shared_ptr<CP_SDK::XUI::XUIToggle>              m_ShowProgress;
            std::shared_ptr<CP_SDK::XUI::XUIToggle>              m_ShowHandle;
            std::shared_ptr<CP_SDK::XUI::XUIHLayout>             m_ColorModeLayout;
            std::shared_ptr<CP_SDK::XUI::XUIDropdown>            m_ColorMode;
            std::shared_ptr<CP_SDK::XUI::XUIHLayout>             m_MainColorLayout;
            std::shared_ptr<CP_SDK::XUI::XUIColorInput>          m_MainColor;
            std::shared_ptr<CP_SDK::XUI::XUIHLayout>             m_GradientColorsLayout;
            std::shared_ptr<CP_SDK::XUI::XUIColorInput>          m_GradientStart;
            std::shared_ptr<CP_SDK::XUI::XUIColorInput>          m_GradientEnd;
    };


    class PlayerCardSettingsFlowCoordinator : public CP_SDK_BS::UI::HMUIViewFlowCoordinator
    {
        CP_SDK_IL2CPP_INHERIT("GuildSaber", PlayerCardSettingsFlowCoordinator, CP_SDK_BS::UI::HMUIViewFlowCoordinator);
        CP_SDK_IL2CPP_DECLARE_CTOR_CHILD(PlayerCardSettingsFlowCoordinator);
        CP_SDK_IL2CPP_DECLARE_DTOR_MONOBEHAVIOUR_CHILD(PlayerCardSettingsFlowCoordinator);

        public:
            static PlayerCardSettingsFlowCoordinator* Instance();

            void Render(const PlayerCardSettingsState& p_State);
            void Send(const PlayerCardSettingsMessage& p_Message);

            std::function<void(const PlayerCardSettingsMessage&)> OnSettingsChanged;

        private:
            CP_SDK::Utils::MonoPtr<PlayerCardSettingsView> m_View;
    };


    ////////////////////////////////////////////////////////////////////////////
    // GuildSaber settings (main menu button)
    ////////////////////////////////////////////////////////////////////////////

    class GuildSaberSettingsView : public CP_SDK_BS::UI::ViewController
    {
        CP_SDK_IL2CPP_INHERIT("GuildSaber", GuildSaberSettingsView, CP_SDK_BS::UI::ViewController);
        CP_SDK_IL2CPP_DECLARE_CTOR_CHILD(GuildSaberSettingsView);
        CP_SDK_IL2CPP_DECLARE_DTOR_MONOBEHAVIOUR_CHILD(GuildSaberSettingsView);

        public:

            void UpdateValues();

        private:
            void OnViewCreation_Impl();
            void OnApiEnvChanged(int p_Index, std::u16string_view p_Value);
            void OnDisplayMapRankedStatsChanged(bool p_Value);

            std::shared_ptr<CP_SDK::XUI::XUIDropdown>   m_ApiDropdown;
            std::shared_ptr<CP_SDK::XUI::XUIToggle>     m_DisplayMapRankedStatsToggle;
    };


    class GuildSaberSettingsFlowCoordinator : public CP_SDK_BS::UI::HMUIViewFlowCoordinator
    {
        CP_SDK_IL2CPP_INHERIT("GuildSaber", GuildSaberSettingsFlowCoordinator, CP_SDK_BS::UI::HMUIViewFlowCoordinator);
        CP_SDK_IL2CPP_DECLARE_CTOR_CHILD(GuildSaberSettingsFlowCoordinator);
        CP_SDK_IL2CPP_DECLARE_DTOR_MONOBEHAVIOUR_CHILD(GuildSaberSettingsFlowCoordinator);

        public:
            static GuildSaberSettingsFlowCoordinator* Instance();

        private:
            CP_SDK::Utils::MonoPtr<GuildSaberSettingsView> m_View;
    };


}

CP_SDK_IL2CPP_INHERIT_HELPERS(GS::PlayerCardSettingsView);
CP_SDK_IL2CPP_INHERIT_HELPERS(GS::PlayerCardSettingsFlowCoordinator);
CP_SDK_IL2CPP_INHERIT_HELPERS(GS::GuildSaberSettingsView);
CP_SDK_IL2CPP_INHERIT_HELPERS(GS::GuildSaberSettingsFlowCoordinator);
