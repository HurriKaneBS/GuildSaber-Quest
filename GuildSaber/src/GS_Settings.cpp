#include "GS_Settings.hpp"
#include "GS_Config.hpp"
#include "GS_Runtime.hpp"
#include "GS_RankedMap.hpp"

#include <CP_SDK/XUI/Templates.hpp>
#include <CP_SDK/UI/Components/CText.hpp>
#include <CP_SDK/UI/Components/CToggle.hpp>
#include <CP_SDK/UI/Components/CDropdown.hpp>
#include <CP_SDK/UI/Components/CColorInput.hpp>
#include <CP_SDK_BS/UI/HMUIUIUtils.hpp>
#include <CP_SDK_BS/Game/Logic.hpp>

#include <string>
#include <vector>

using namespace CP_SDK::XUI;
using namespace CP_SDK::UI::Components;
using GS::PlayerCardSettingsMessage;

namespace GS {

    ////////////////////////////////////////////////////////////////////////////
    // PlayerCardSettingsState
    ////////////////////////////////////////////////////////////////////////////

    PlayerCardSettingsState PlayerCardSettingsState::Create(const PlayerCardConfigCfg& p_Config, bool p_CanCustomize)
    {
        PlayerCardSettingsState l_State;
        l_State.enabled       = p_Config.enabled;
        l_State.showProgress  = p_Config.categoryLevelViewEnabled;
        l_State.showHandle    = p_Config.showHandle;
        l_State.canCustomize  = p_CanCustomize;
        l_State.colorMode     = p_Config.colorMode;
        l_State.mainColor     = p_Config.colorSettings.mainCardColor;
        l_State.gradientStart = p_Config.colorSettings.gradientColor0;
        l_State.gradientEnd   = p_Config.colorSettings.gradientColor1;
        return l_State;
    }

    ////////////////////////////////////////////////////////////////////////////
    // PlayerCardSettingsView
    ////////////////////////////////////////////////////////////////////////////

    CP_SDK_IL2CPP_INHERIT_INIT(PlayerCardSettingsView);

    CP_SDK_IL2CPP_DECLARE_CTOR_IMPL(PlayerCardSettingsView)
    {
        OnViewCreation = [this]() -> void { OnViewCreation_Impl(); };
    }

    CP_SDK_IL2CPP_DECLARE_DTOR_MONOBEHAVIOUR_IMPL(PlayerCardSettingsView)
    {
    }

    void PlayerCardSettingsView::Send(const PlayerCardSettingsMessage& p_Message)
    {
        if (OnMessageSent)
            OnMessageSent(p_Message);
    }

    std::shared_ptr<XUIHLayout> PlayerCardSettingsView::MakeToggleRow(std::u16string_view p_Label, std::shared_ptr<XUIToggle>& p_Toggle,
        std::function<PlayerCardSettingsMessage(bool)> p_Message)
    {
        auto l_Toggle = XUIToggle::Make();
        l_Toggle->Bind(&p_Toggle);
        l_Toggle->OnValueChanged([this, p_Message](bool p_Value) -> void {
            Send(p_Message(p_Value));
        });

        return XUIHLayout::Make({
            XUIText::Make(p_Label),
            l_Toggle,
        });
    }

    void PlayerCardSettingsView::OnViewCreation_Impl()
    {
        std::vector<std::u16string> l_ColorModes = { u"Automatic", u"Solid", u"Gradient" };

        auto l_EnabledRow = MakeToggleRow(u"Enable player card: ", m_Enabled, [](bool p_Value) -> PlayerCardSettingsMessage {
            PlayerCardSettingsMessage l_Msg;
            l_Msg.kind = PlayerCardSettingsMessage::EKind::SetEnabled;
            l_Msg.boolValue = p_Value;
            return l_Msg;
        });
        auto l_ShowProgressRow = MakeToggleRow(u"Display skill profile: ", m_ShowProgress, [](bool p_Value) -> PlayerCardSettingsMessage {
            PlayerCardSettingsMessage l_Msg;
            l_Msg.kind = PlayerCardSettingsMessage::EKind::SetShowProgress;
            l_Msg.boolValue = p_Value;
            return l_Msg;
        });

        auto l_ShowHandleRow = MakeToggleRow(u"Show handle: ", m_ShowHandle, [](bool p_Value) -> PlayerCardSettingsMessage {
            PlayerCardSettingsMessage l_Msg;
            l_Msg.kind = PlayerCardSettingsMessage::EKind::SetShowHandle;
            l_Msg.boolValue = p_Value;
            return l_Msg;
        });

        // Color mode
        m_ColorMode = XUIDropdown::Make();
        m_ColorMode->Bind(&m_ColorMode)->SetOptions(l_ColorModes);
        m_ColorMode->OnValueChanged([this](int p_Index, std::u16string_view) -> void {
            PlayerCardSettingsMessage l_Msg;
            l_Msg.kind = PlayerCardSettingsMessage::EKind::SetColorMode;
            l_Msg.colorMode = static_cast<EPlayerCardColorMode>(p_Index);
            Send(l_Msg);
        });

        m_ColorModeLayout = XUIHLayout::Make({
            XUIText::Make(u"Color mode: "),
            m_ColorMode,
        });
        m_ColorModeLayout->Bind(&m_ColorModeLayout);

        // Main color
        m_MainColor = XUIColorInput::Make();
        m_MainColor->Bind(&m_MainColor);
        m_MainColor->OnValueChanged([this](UnityEngine::Color p_Value) -> void {
            PlayerCardSettingsMessage l_Msg;
            l_Msg.kind = PlayerCardSettingsMessage::EKind::SetMainColor;
            l_Msg.color = p_Value;
            Send(l_Msg);
        });

        m_MainColorLayout = XUIHLayout::Make({
            XUIText::Make(u"Accent color: "),
            m_MainColor,
        });
        m_MainColorLayout->Bind(&m_MainColorLayout);

        // Gradient colors
        m_GradientStart = XUIColorInput::Make();
        m_GradientStart->Bind(&m_GradientStart);
        m_GradientStart->OnValueChanged([this](UnityEngine::Color p_Value) -> void {
            PlayerCardSettingsMessage l_Msg;
            l_Msg.kind = PlayerCardSettingsMessage::EKind::SetGradientStart;
            l_Msg.color = p_Value;
            Send(l_Msg);
        });

        m_GradientEnd = XUIColorInput::Make();
        m_GradientEnd->Bind(&m_GradientEnd);
        m_GradientEnd->OnValueChanged([this](UnityEngine::Color p_Value) -> void {
            PlayerCardSettingsMessage l_Msg;
            l_Msg.kind = PlayerCardSettingsMessage::EKind::SetGradientEnd;
            l_Msg.color = p_Value;
            Send(l_Msg);
        });

        m_GradientColorsLayout = XUIHLayout::Make({
            XUIText::Make(u"Gradient start: "),
            m_GradientStart,
            XUIText::Make(u"Gradient end: "),
            m_GradientEnd,
        });
        m_GradientColorsLayout->Bind(&m_GradientColorsLayout);

        auto l_ResetTimer = XUISecondaryButton::Make(u"Reset timer", [this]() -> void {
            Send(PlayerCardSettingsMessage{ PlayerCardSettingsMessage::EKind::ResetTimer });
        });
        l_ResetTimer->SetWidth(40.0f)->SetHeight(5.0f);

        auto l_ResetMenu = XUISecondaryButton::Make(u"Reset menu position", [this]() -> void {
            Send(PlayerCardSettingsMessage{ PlayerCardSettingsMessage::EKind::ResetMenuPosition });
        });
        l_ResetMenu->SetWidth(40.0f)->SetHeight(5.0f);

        auto l_ResetInSong = XUISecondaryButton::Make(u"Reset in-song position", [this]() -> void {
            Send(PlayerCardSettingsMessage{ PlayerCardSettingsMessage::EKind::ResetGameplayPosition });
        });
        l_ResetInSong->SetWidth(40.0f)->SetHeight(5.0f);

        Templates::FullRectLayoutMainView({
            XUIHLayout::Make({ l_EnabledRow, l_ShowProgressRow }),
            l_ShowHandleRow,
            m_ColorModeLayout,
            m_MainColorLayout,
            m_GradientColorsLayout,
            l_ResetTimer,
            XUIHLayout::Make({ l_ResetMenu, l_ResetInSong }),
        })->BuildUI(get_transform());

        m_IsReady = true;
        if (m_HasPending)
        {
            m_HasPending = false;
            Render(m_Pending);
        }
    }

    void PlayerCardSettingsView::Render(const PlayerCardSettingsState& p_State)
    {
        if (!m_IsReady)
        {
            m_Pending = p_State;
            m_HasPending = true;
            return;
        }

        static const std::u16string s_ColorModes[3] = { u"Automatic", u"Solid", u"Gradient" };

        m_Enabled->SetValue(p_State.enabled, false);
        m_ShowProgress->SetValue(p_State.showProgress, false);
        m_ShowHandle->SetValue(p_State.showHandle, false);

        const int l_ModeIndex = static_cast<int>(p_State.colorMode);
        if (l_ModeIndex >= 0 && l_ModeIndex < 3)
            m_ColorMode->SetValue(s_ColorModes[l_ModeIndex], false);
        else
            m_ColorMode->SetValue(s_ColorModes[0], false);

        m_MainColor->SetValue(p_State.mainColor, false);
        m_GradientStart->SetValue(p_State.gradientStart, false);
        m_GradientEnd->SetValue(p_State.gradientEnd, false);

        m_ColorModeLayout->SetActive(p_State.canCustomize);
        m_MainColorLayout->SetActive(p_State.canCustomize && p_State.colorMode != EPlayerCardColorMode::Automatic);
        m_GradientColorsLayout->SetActive(p_State.canCustomize && p_State.colorMode == EPlayerCardColorMode::Gradient);
    }

    ////////////////////////////////////////////////////////////////////////////
    // PlayerCardSettingsFlowCoordinator
    ////////////////////////////////////////////////////////////////////////////

    CP_SDK_IL2CPP_INHERIT_INIT(PlayerCardSettingsFlowCoordinator);

    CP_SDK_IL2CPP_DECLARE_CTOR_IMPL(PlayerCardSettingsFlowCoordinator)
    {
        Title = [this]() -> std::u16string_view { return u"Player card settings"; };
        GetInitialViewsController = [this]() -> t_Views {
            if (!m_View)
            {
                m_View = CP_SDK_BS::UI::HMUIUIUtils::CreateViewController<PlayerCardSettingsView*>();
                if (m_View)
                {
                    m_View->OnMessageSent = [this](const PlayerCardSettingsMessage& p_Message) -> void {
                        Send(p_Message);
                    };
                }
            }
            return { m_View.Ptr(false), nullptr, nullptr };
        };
    }

    CP_SDK_IL2CPP_DECLARE_DTOR_MONOBEHAVIOUR_IMPL(PlayerCardSettingsFlowCoordinator)
    {
    }

    PlayerCardSettingsFlowCoordinator* PlayerCardSettingsFlowCoordinator::Instance()
    {
        static CP_SDK::Utils::MonoPtr<PlayerCardSettingsFlowCoordinator> s_Instance;
        if (!s_Instance)
            s_Instance = CP_SDK_BS::UI::HMUIUIUtils::CreateFlowCoordinator<PlayerCardSettingsFlowCoordinator*>();
        return s_Instance.Ptr();
    }

    void PlayerCardSettingsFlowCoordinator::Send(const PlayerCardSettingsMessage& p_Message)
    {
        if (OnSettingsChanged)
            OnSettingsChanged(p_Message);
    }

    void PlayerCardSettingsFlowCoordinator::Render(const PlayerCardSettingsState& p_State)
    {
        if (!m_View)
        {
            m_View = CP_SDK_BS::UI::HMUIUIUtils::CreateViewController<PlayerCardSettingsView*>();
            if (m_View)
            {
                m_View->OnMessageSent = [this](const PlayerCardSettingsMessage& p_Message) -> void {
                    Send(p_Message);
                };
            }
        }
        if (m_View)
            m_View->Render(p_State);
    }

    ////////////////////////////////////////////////////////////////////////////
    // GuildSaberSettingsView
    ////////////////////////////////////////////////////////////////////////////

    CP_SDK_IL2CPP_INHERIT_INIT(GuildSaberSettingsView);

    CP_SDK_IL2CPP_DECLARE_CTOR_IMPL(GuildSaberSettingsView)
    {
        OnViewCreation = [this]() -> void { OnViewCreation_Impl(); };
    }

    CP_SDK_IL2CPP_DECLARE_DTOR_MONOBEHAVIOUR_IMPL(GuildSaberSettingsView)
    {
    }

    void GuildSaberSettingsView::OnViewCreation_Impl()
    {
        std::vector<std::u16string> l_ApiEnvironments = { u"Prod", u"Dev" };

        m_ApiDropdown = XUIDropdown::Make();
        m_ApiDropdown->Bind(&m_ApiDropdown)->SetOptions(l_ApiEnvironments);
        m_ApiDropdown->OnValueChanged([this](int p_Index, std::u16string_view p_Value) -> void {
            OnApiEnvChanged(p_Index, p_Value);
        });

        m_DisplayMapRankedStatsToggle = XUIToggle::Make();
        m_DisplayMapRankedStatsToggle->OnValueChanged([this](bool p_Value) -> void {
            OnDisplayMapRankedStatsChanged(p_Value);
        });
        m_DisplayMapRankedStatsToggle->Bind(&m_DisplayMapRankedStatsToggle);

        auto l_PlayerCardSettingsBtn = XUISecondaryButton::Make(u"Player card settings", [this]() -> void {
            PlayerCardSettingsFlowCoordinator::Instance()->Present(false);
        });
        l_PlayerCardSettingsBtn->SetWidth(40.0f)->SetHeight(5.0f);

        Templates::FullRectLayoutMainView({
            XUIText::Make(u"Api environment:"),
            m_ApiDropdown,
            XUIText::Make(u"Display RankedMap Stats:"),
            m_DisplayMapRankedStatsToggle,
            l_PlayerCardSettingsBtn,
        })
            ->OnReady([this](CVLayout*) -> void { UpdateValues(); })
            ->BuildUI(get_transform());
    }

    void GuildSaberSettingsView::UpdateValues()
    {
        m_DisplayMapRankedStatsToggle->SetValue(g_Config.rankedMapStatsEnabled, false);

        static const std::u16string s_ApiEnvironments[2] = { u"Prod", u"Dev" };
        const int l_Index = static_cast<int>(g_Config.apiEnv);
        m_ApiDropdown->SetValue(s_ApiEnvironments[(l_Index >= 0 && l_Index < 2) ? l_Index : 0]);
    }

    void GuildSaberSettingsView::OnApiEnvChanged(int p_Index, std::u16string_view)
    {
        if (p_Index < 0 || p_Index > 1)
            return;
        g_Config.apiEnv = static_cast<EApiEnv>(p_Index);
        ConfigSave();
        GuildSaberManager::Instance().SelectGuildAsync(g_Config.guildId, g_Config.contextId);
    }

    void GuildSaberSettingsView::OnDisplayMapRankedStatsChanged(bool p_Value)
    {
        g_Config.rankedMapStatsEnabled = p_Value;
        ConfigSave();
        RankedMapStats::SetActive(p_Value);
    }

    ////////////////////////////////////////////////////////////////////////////
    // GuildSaberSettingsFlowCoordinator
    ////////////////////////////////////////////////////////////////////////////

    CP_SDK_IL2CPP_INHERIT_INIT(GuildSaberSettingsFlowCoordinator);

    CP_SDK_IL2CPP_DECLARE_CTOR_IMPL(GuildSaberSettingsFlowCoordinator)
    {
        Title = [this]() -> std::u16string_view { return u"Guild Saber Settings"; };
        GetInitialViewsController = [this]() -> t_Views {
            if (!m_View)
                m_View = CP_SDK_BS::UI::HMUIUIUtils::CreateViewController<GuildSaberSettingsView*>();
            return { m_View.Ptr(false), nullptr, nullptr };
        };
    }

    CP_SDK_IL2CPP_DECLARE_DTOR_MONOBEHAVIOUR_IMPL(GuildSaberSettingsFlowCoordinator)
    {
    }

    GuildSaberSettingsFlowCoordinator* GuildSaberSettingsFlowCoordinator::Instance()
    {
        static CP_SDK::Utils::MonoPtr<GuildSaberSettingsFlowCoordinator> s_Instance;
        if (!s_Instance)
            s_Instance = CP_SDK_BS::UI::HMUIUIUtils::CreateFlowCoordinator<GuildSaberSettingsFlowCoordinator*>();
        return s_Instance.Ptr();
    }

}
