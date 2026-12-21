#include "GS_PlayerCard.hpp"
#include "GS_UIStyle.hpp"
#include "GS_Assets.hpp"
#include "GS_Api.hpp"
#include "GS_Settings.hpp"
#include "GS_Playlists.hpp"

#include <CP_SDK/UI/UISystem.hpp>
#include <CP_SDK/UI/Components/CSecondaryButton.hpp>
#include <CP_SDK/UI/Components/CIconButton.hpp>
#include <CP_SDK/UI/Components/CText.hpp>
#include <CP_SDK/UI/Components/CImage.hpp>
#include <CP_SDK/UI/Components/CHLayout.hpp>
#include <CP_SDK/UI/Components/CVLayout.hpp>
#include <CP_SDK/UI/Components/CDropdown.hpp>
#include <CP_SDK/UI/Components/CVScrollView.hpp>
#include <CP_SDK_BS/Game/Logic.hpp>
#include <CP_SDK_BS/UI/HMUIUIUtils.hpp>
#include <CP_SDK/CPConfig.hpp>
#include <CP_SDK/ChatPlexSDK.hpp>

#include <GlobalNamespace/LoadingControl.hpp>
#include <GlobalNamespace/StandardLevelDetailView.hpp>
#include <HMUI/ImageView.hpp>
#include <TMPro/TextMeshProUGUI.hpp>
#include <UnityEngine/Color.hpp>
#include <UnityEngine/UI/ContentSizeFitter.hpp>
#include <UnityEngine/SceneManagement/SceneManager.hpp>
#include <UnityEngine/GameObject.hpp>
#include <UnityEngine/Object.hpp>
#include <UnityEngine/Quaternion.hpp>
#include <UnityEngine/RectTransform.hpp>
#include <UnityEngine/Resources.hpp>
#include <UnityEngine/Sprite.hpp>
#include <UnityEngine/Time.hpp>
#include <UnityEngine/Transform.hpp>
#include <UnityEngine/UI/Image.hpp>
#include <UnityEngine/UI/LayoutElement.hpp>
#include <UnityEngine/Vector2.hpp>
#include <UnityEngine/Vector3.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <ctime>
#include <string>
#include <utility>
#include <vector>

using namespace CP_SDK::XUI;
using namespace CP_SDK::UI::Components;
using UnityEngine::Color;
using UnityEngine::Vector2;
using UnityEngine::Vector3;
using TMPro::TextAlignmentOptions;
using TMPro::FontStyles;
using GS::PlayerCardActionMessage;

namespace GS {

    ////////////////////////////////////////////////////////////////////////////
    // Local helpers
    ////////////////////////////////////////////////////////////////////////////

    static Color BotGold()
    {
        return Col(1.0f, 215.0f / 255.0f, 0.0f, 1.0f);
    }

    static Color Yellow()
    {
        return Col(1.0f, 1.0f, 0.0f, 1.0f);
    }

    static Color RedAccent()
    {
        return Col(1.0f, 0.5f, 0.0f, 1.0f);
    }

    template<class t_Functor>
    static XUISecondaryButton::Ptr MakeGSButton(std::u16string_view p_Label, float p_Width, float p_Height, const t_Functor& p_OnClick)
    {
        auto l_Button = XUISecondaryButton::Make(p_Label, p_OnClick);
        l_Button->SetWidth(p_Width)->SetHeight(p_Height);
        l_Button->OnReady([p_Width, p_Height](CSecondaryButton* x) -> void {
            ApplySecondaryButtonStyle(x, p_Width, p_Height);
        });
        return l_Button;
    }

    static XUISecondaryButton::Ptr MakeGSButton(std::u16string_view p_Label, float p_Width, float p_Height)
    {
        auto l_Button = XUISecondaryButton::Make(p_Label);
        l_Button->SetWidth(p_Width)->SetHeight(p_Height);
        l_Button->OnReady([p_Width, p_Height](CSecondaryButton* x) -> void {
            ApplySecondaryButtonStyle(x, p_Width, p_Height);
        });
        return l_Button;
    }

    static PlayerCardActionMessage MakeAction(PlayerCardActionMessage::EKind p_Kind)
    {
        PlayerCardActionMessage l_Msg;
        l_Msg.kind = p_Kind;
        return l_Msg;
    }

    static bool TryGetBorderAssets(UnityEngine::Sprite*& p_Sprite, UnityEngine::Material*& p_Material)
    {
        p_Sprite = nullptr;
        p_Material = nullptr;

        auto l_Views = UnityEngine::Resources::FindObjectsOfTypeAll<GlobalNamespace::StandardLevelDetailView*>();
        if (l_Views)
        {
            auto* l_View = l_Views->FirstOrDefault([](GlobalNamespace::StandardLevelDetailView* p_Item) -> bool {
                return p_Item && p_Item->get_actionButton() != nullptr;
            });
            if (l_View)
            {
                auto* l_Button = l_View->get_actionButton().unsafePtr();
                if (l_Button)
                {
                    auto l_BorderT = l_Button->get_transform()->Find(u"Border");
                    if (l_BorderT)
                    {
                        auto* l_Image = l_BorderT->GetComponent<HMUI::ImageView*>();
                        if (l_Image)
                            p_Sprite = l_Image->get_sprite();
                    }

                    auto l_BGT = l_Button->get_transform()->Find(u"BG");
                    if (l_BGT)
                    {
                        auto* l_Image = l_BGT->GetComponent<HMUI::ImageView*>();
                        if (l_Image)
                            p_Material = l_Image->get_material();
                    }
                }
            }
        }

        if (!p_Sprite)
            p_Sprite = CP_SDK::UI::UISystem::GetUIRoundSmoothFrameSprite().Ptr();
        if (!p_Material)
            p_Material = CP_SDK::UI::UISystem::Override_GetUIMaterial();

        return p_Sprite != nullptr || p_Material != nullptr;
    }

    ////////////////////////////////////////////////////////////////////////////
    // PlayerCardView
    ////////////////////////////////////////////////////////////////////////////

    CP_SDK_IL2CPP_INHERIT_INIT(PlayerCardView);

    CP_SDK_IL2CPP_DECLARE_CTOR_IMPL(PlayerCardView)
    {
        OnViewCreation    = [this]() -> void { OnViewCreation_Impl(); };
        OnViewDestruction = [this]() -> void { OnViewDestruction_Impl(); };
    }

    CP_SDK_IL2CPP_DECLARE_DTOR_MONOBEHAVIOUR_IMPL(PlayerCardView)
    {
    }

    void PlayerCardView::OnViewDestruction_Impl()
    {
        m_Ready = false;
    }

    void PlayerCardView::Send(PlayerCardActionMessage p_Message)
    {
        if (OnAction)
            OnAction(p_Message);
    }

    void PlayerCardView::Render(const PlayerCardViewState& p_State)
    {
        if (!m_Ready)
        {
            m_Pending = p_State;
            m_HasPending = true;
            return;
        }

        ApplyState(p_State);
    }

    void PlayerCardView::RenderTimer(int p_Hours, int p_Minutes, int p_Seconds)
    {
        if (!m_Ready || !m_Time)
            return;

        char l_Buf[16];
        snprintf(l_Buf, sizeof(l_Buf), "%02d:%02d:%02d", p_Hours, p_Minutes, p_Seconds);
        m_Time->SetText(U(l_Buf));
    }

    void PlayerCardView::SetPlayTimeVisible(bool p_Visible)
    {
        if (!m_Ready || !m_Time)
            return;

        m_Time->SetActive(p_Visible);
    }

    void PlayerCardView::ApplyState(const PlayerCardViewState& p_State)
    {
        const bool l_IsReady    = p_State.kind == PlayerCardViewState::EKind::Ready;
        const bool l_IsActions  = p_State.kind == PlayerCardViewState::EKind::Actions;
        const bool l_IsLoading  = p_State.kind == PlayerCardViewState::EKind::Loading;
        const bool l_IsMessage  = p_State.kind == PlayerCardViewState::EKind::Unavailable;

        if (m_Root)         m_Root->SetActive(l_IsReady);
        if (m_BorderLayout) m_BorderLayout->SetActive(l_IsReady);
        if (m_Actions)      m_Actions->SetActive(l_IsActions);
        if (m_Loading)      m_Loading->SetActive(l_IsLoading);
        if (m_Message)      m_Message->SetActive(l_IsMessage);

        if (l_IsReady && m_PlayerImage && m_PlayerImage->Element())
        {
            m_PlayerImage->Element().Ptr()->IconImageC().Ptr()->get_rectTransform()->set_localScale(Vector3::get_one());
        }

        switch (p_State.kind)
        {
            case PlayerCardViewState::EKind::Loading:
                if (OnRequestSize) OnRequestSize(Vector2(50.0f, 20.0f));
                break;
            case PlayerCardViewState::EKind::Unavailable:
                if (m_MessageText) m_MessageText->SetText(U(p_State.message));
                if (m_Retry)       m_Retry->SetActive(p_State.canRetry);
                if (OnRequestSize) OnRequestSize(Vector2(55.0f, 36.0f));
                break;
            case PlayerCardViewState::EKind::Ready:
            {
                RenderReady(p_State);
                const float l_Height = p_State.ready.showProgress ? 45.0f : 36.0f;
                if (OnRequestSize) OnRequestSize(Vector2(88.0f, l_Height));
                break;
            }
            case PlayerCardViewState::EKind::Actions:
                RenderActions(p_State.actions);
                if (OnRequestSize) OnRequestSize(Vector2(55.0f, 42.0f));
                break;
        }
    }

    void PlayerCardView::ApplyPalette(HMUI::ImageView* p_Image, const PlayerCardPalette& p_Palette)
    {
        if (!p_Image)
            return;

        if (!p_Palette.isGradient)
        {
            p_Image->set_gradient(false);
            p_Image->set_color(p_Palette.color);
            p_Image->set_color0(p_Palette.color);
            p_Image->set_color1(p_Palette.color);
        }
        else
        {
            p_Image->set_gradient(true);
            p_Image->set_color(Col(1.0f, 1.0f, 1.0f, 1.0f));
            p_Image->set_color0(p_Palette.color0);
            p_Image->set_color1(p_Palette.color1);
        }
    }

    void PlayerCardView::RenderReady(const PlayerCardViewState& p_State)
    {
        const auto& l_Ready = p_State.ready;

        auto* l_AvatarTex = p_State.avatar ? p_State.avatar : Resources::Instance().WhiteLogo();
        auto* l_GuildTex  = p_State.guildIcon ? p_State.guildIcon : Resources::Instance().WhiteLogo();
        if (m_PlayerImage) m_PlayerImage->SetSprite(GetSpriteForTexture(l_AvatarTex));
        if (m_GuildImage)  m_GuildImage->SetSprite(GetSpriteForTexture(l_GuildTex));

        if (m_PlayerName)   m_PlayerName->SetText(U(Truncate(l_Ready.playerName, 20)))->SetColor(l_Ready.palette.accent);
        if (m_PlayerPasses) m_PlayerPasses->SetText(U(l_Ready.passes))->SetColor(BotGold());
        if (m_Level)        m_Level->SetText(U(l_Ready.levelName))->SetColor(l_Ready.palette.accent);

        RenderPoints(l_Ready.points);

        if (m_Categories)
        {
            m_Categories->SetActive(l_Ready.showProgress);

            // Balance
            const auto& l_Progress = l_Ready.progress;
            int l_Filled = static_cast<int>(std::nearbyint(l_Progress.equilibrium / 20.0));
            l_Filled = std::clamp(l_Filled, 0, 5);

            const std::string l_FilledHex = ColorToHexRGBA(l_Ready.palette.accent);
            const std::string l_EmptyHex  = ColorToHexRGBA(Col(1.0f, 1.0f, 1.0f, 0.25f));
            std::string l_Dots;
            for (int l_I = 0; l_I < 5; ++l_I)
            {
                if (l_I > 0)
                    l_Dots += " ";
                l_Dots += "<color=#" + (l_I < l_Filled ? l_FilledHex : l_EmptyHex) + ">\xE2\x97\x8F</color>";
            }
            if (m_BalanceDots)  m_BalanceDots->SetText(U(l_Dots));
            if (m_BalanceValue) m_BalanceValue->SetText(U("(" + FormatNumber2(l_Progress.equilibrium) + "%)"))->SetColor(l_Ready.palette.accent);
            if (m_AvgText)      m_AvgText->SetText(U("Avg " + FormatNumber2(l_Progress.averageCategoryLevel)))->SetColor(l_Progress.averageCategoryLevelColor);

            m_CategoriesData = l_Progress.categories;
            m_CategoryAccent = l_Ready.palette.accent;
            RenderCategoriesPage();
        }

        // Trophies
        const auto& l_Trophies = l_Ready.trophies;
        const int l_TrophyValues[5] = { l_Trophies.plastic, l_Trophies.silver, l_Trophies.gold, l_Trophies.diamond, l_Trophies.ruby };
        for (int l_I = 0; l_I < 5; ++l_I)
        {
            if (m_TrophyTexts[l_I])
                m_TrophyTexts[l_I]->SetText(U(std::to_string(l_TrophyValues[l_I])));
        }

        ApplyPalette(m_Divider.Ptr(), l_Ready.palette);
        ApplyPalette(m_Border.Ptr(), l_Ready.palette);
    }

    void PlayerCardView::RenderPoints(const std::vector<PlayerCardPoint>& p_Points)
    {
        while (m_PointTexts.size() < p_Points.size())
        {
            auto l_Text = XUIText::Make(u"");
            l_Text->SetFontSize(4.0f);
            l_Text->SetAlign(TextAlignmentOptions::MidlineLeft);
            l_Text->SetWrapping(false);
            l_Text->BuildUI(m_Points->Element().Ptr()->get_transform());
            m_PointTexts.push_back(l_Text);
        }

        for (size_t l_I = 0; l_I < m_PointTexts.size(); ++l_I)
        {
            const bool l_Active = l_I < p_Points.size();
            m_PointTexts[l_I]->SetActive(l_Active);
            if (!l_Active)
                continue;

            auto* l_LElement = m_PointTexts[l_I]->Element().Ptr()->LElement().Ptr();
            l_LElement->set_preferredWidth(p_Points.size() > 1 ? 22.0f : 45.0f);
            l_LElement->set_flexibleWidth(0.0f);
            m_PointTexts[l_I]
                ->SetFontSize(p_Points.size() > 1 ? 3.3f : 4.0f)
                ->SetText(U(p_Points[l_I].text))
                ->SetColor(BotGold());
        }
    }

    void PlayerCardView::RenderCategoriesPage()
    {
        const int l_Total = static_cast<int>(m_CategoriesData.size());
        const int l_LastPage = l_Total > 0 ? (l_Total - 1) / 6 : 0;
        m_Page = std::clamp(m_Page, 0, l_LastPage);

        static const int s_DisplayOrder[6] = { 0, 2, 4, 1, 3, 5 };
        const int l_Start = m_Page * 6;

        for (int l_I = 0; l_I < 6; ++l_I)
        {
            const int l_Index = l_Start + s_DisplayOrder[l_I];
            if (l_Index < l_Total)
            {
                const auto& l_Cat = m_CategoriesData[l_Index];
                m_CategoryNames[l_I]->SetText(U(l_Cat.categoryName + ":"));
                m_CategoryLevels[l_I]->SetText(U(l_Cat.levelName))->SetColor(l_Cat.color);
            }
            else
            {
                m_CategoryNames[l_I]->SetText(u"");
                m_CategoryLevels[l_I]->SetText(u"")->SetColor(Col(1.0f, 1.0f, 1.0f, 1.0f));
            }
        }

        if (m_Pager)
            m_Pager->SetActive(l_LastPage > 0);

        const Color l_White = Col(1.0f, 1.0f, 1.0f, 1.0f);
        if (m_PageLeft)
        {
            const bool l_Avail = m_Page > 0;
            m_PageLeft->SetColor(l_Avail ? m_CategoryAccent : WithAlpha(l_White, 0.25f));
            m_PageLeft->SetInteractable(l_Avail);
        }
        if (m_PageRight)
        {
            const bool l_Avail = m_Page < l_LastPage;
            m_PageRight->SetColor(l_Avail ? m_CategoryAccent : WithAlpha(l_White, 0.25f));
            m_PageRight->SetInteractable(l_Avail);
        }
    }

    void PlayerCardView::RenderActions(const PlayerCardActionData& p_Data)
    {
        m_ActionData = p_Data;

        // Guild selector icons
        auto* l_Placeholder = Resources::Instance().WhiteLogo();
        for (int l_I = 0; l_I < 6; ++l_I)
        {
            const bool l_Has = l_I < static_cast<int>(p_Data.guilds.size());
            if (m_GuildButtons[l_I])
                m_GuildButtons[l_I]->SetActive(l_Has);
            if (!l_Has)
            {
                m_GuildButtonIds[l_I] = -1;
                continue;
            }

            const int l_Id = p_Data.guilds[l_I].id;
            m_GuildButtonIds[l_I] = l_Id;
            auto* l_Tex = GetCachedImage(GuildIconKey(l_Id));
            if (!l_Tex)
                l_Tex = l_Placeholder;
            if (m_GuildButtons[l_I])
            {
                m_GuildButtons[l_I]->SetSprite(GetSpriteForTexture(l_Tex));
                m_GuildButtons[l_I]->SetWidth(8.0f)->SetHeight(8.0f);
            }
        }

        // Context dropdown
        if (m_ContextDropdown)
        {
            std::vector<std::u16string> l_Options;
            l_Options.reserve(p_Data.contexts.size());
            for (const auto& l_Ctx : p_Data.contexts)
                l_Options.push_back(U(l_Ctx.name));

            std::u16string l_Selected;
            bool l_Found = false;
            for (const auto& l_Ctx : p_Data.contexts)
            {
                if (l_Ctx.id == p_Data.currentContextId)
                {
                    l_Selected = U(l_Ctx.name);
                    l_Found = true;
                    break;
                }
            }
            if (!l_Found && !p_Data.contexts.empty())
                l_Selected = U(p_Data.contexts.front().name);

            m_RenderingActions = true;
            try
            {
                m_ContextDropdown->SetOptions(l_Options, false);
                m_ContextDropdown->SetValue(l_Selected, false);
            }
            catch (...)
            {
            }
            m_RenderingActions = false;
        }
    }

    std::shared_ptr<XUIHLayout> PlayerCardView::BuildHeader()
    {
        // Player image button
        m_PlayerImage = XUIIconButton::Make([this]() -> void { Send(MakeAction(PlayerCardActionMessage::EKind::OpenActions)); });
        m_PlayerImage->SetWidth(16.0f)->SetHeight(16.0f)->Bind(&m_PlayerImage);

        auto l_Time = XUIText::Make(u"00:00:00");
        l_Time->Bind(&m_Time);
        l_Time->SetFontSize(3.2f)->SetAlign(TextAlignmentOptions::Center)->SetWrapping(false);
        l_Time->OnReady([](CText* x) -> void {
            x->LElement().Ptr()->set_preferredWidth(16.0f);
            x->LElement().Ptr()->set_preferredHeight(5.5f);
        });

        auto l_LeftCol = XUIVLayout::Make({ m_PlayerImage, l_Time });
        l_LeftCol->SetSpacing(-0.5f);
        l_LeftCol->OnReady([](CVLayout* x) -> void {
            x->LElement().Ptr()->set_flexibleHeight(0.0f);
            x->HOrVLayoutGroup().Ptr()->set_childAlignment(UnityEngine::TextAnchor::MiddleLeft);
        });
        l_LeftCol->SetPadding(2, 0, 0, 1)->SetWidth(21.0f);

        // Right column
        m_PlayerName = XUIText::Make(u"");
        m_PlayerName->Bind(&m_PlayerName);
        m_PlayerName->SetStyle(FontStyles::Bold)->SetFontSize(6.5f)->SetAlign(TextAlignmentOptions::MidlineLeft)
            ->SetWrapping(false)->SetMargins(0, 2, 0, 0);
        m_PlayerName->OnReady([](CText* x) -> void {
            x->LElement().Ptr()->set_preferredWidth(53.0f);
            x->LElement().Ptr()->set_flexibleWidth(0.0f);
        });

        m_GuildImage = XUIImage::Make();
        m_GuildImage->Bind(&m_GuildImage)->SetWidth(9.0f)->SetHeight(9.0f);
        auto l_GuildCol = XUIVLayout::Make({ m_GuildImage });
        l_GuildCol->OnReady([](CVLayout* x) -> void {
            x->LElement().Ptr()->set_flexibleHeight(0.0f);
            x->HOrVLayoutGroup().Ptr()->set_childAlignment(UnityEngine::TextAnchor::UpperRight);
        });
        l_GuildCol->SetWidth(10.0f)->SetHeight(9.0f)->SetPadding(1, 0, 0, 0);

        auto l_TopRow = XUIHLayout::Make({ m_PlayerName, l_GuildCol });
        l_TopRow->OnReady([](CHLayout* x) -> void {
            x->LElement().Ptr()->set_flexibleHeight(0.0f);
            x->HOrVLayoutGroup().Ptr()->set_childForceExpandWidth(false);
            x->HOrVLayoutGroup().Ptr()->set_childAlignment(UnityEngine::TextAnchor::UpperLeft);
        });
        l_TopRow->SetWidth(64.0f)->SetHeight(9.0f)->SetPadding(0)->SetSpacing(1.0f);

        // Points row
        m_Points = XUIHLayout::Make();
        m_Points->Bind(&m_Points);
        m_Points->OnReady([](CHLayout* x) -> void {
            x->LElement().Ptr()->set_flexibleHeight(0.0f);
            x->HOrVLayoutGroup().Ptr()->set_childForceExpandWidth(false);
            x->HOrVLayoutGroup().Ptr()->set_childAlignment(UnityEngine::TextAnchor::MiddleLeft);
        });
        m_Points->SetWidth(45.0f)->SetHeight(5.5f)->SetPadding(0)->SetSpacing(1.0f);

        m_PlayerPasses = XUIText::Make(u"");
        m_PlayerPasses->Bind(&m_PlayerPasses)->SetFontSize(4.0f)->SetAlign(TextAlignmentOptions::MidlineLeft)->SetWrapping(false);
        m_PlayerPasses->OnReady([](CText* x) -> void {
            x->LElement().Ptr()->set_preferredWidth(45.0f);
            x->LElement().Ptr()->set_preferredHeight(6.5f);
            x->LElement().Ptr()->set_flexibleWidth(0.0f);
            x->LElement().Ptr()->set_flexibleHeight(0.0f);
        });

        auto l_PointsCol = XUIVLayout::Make({ m_Points, m_PlayerPasses });
        l_PointsCol->OnReady([](CVLayout* x) -> void {
            x->LElement().Ptr()->set_flexibleHeight(0.0f);
            x->HOrVLayoutGroup().Ptr()->set_childForceExpandHeight(false);
            x->HOrVLayoutGroup().Ptr()->set_childAlignment(UnityEngine::TextAnchor::UpperLeft);
        });
        l_PointsCol->SetWidth(45.0f)->SetHeight(10.9f)->SetPadding(0)->SetSpacing(-1.1f);

        m_Level = XUIText::Make(u"");
        m_Level->Bind(&m_Level)->SetStyle(BoldItalicStyle())->SetFontSize(7.4f)->SetAlign(TextAlignmentOptions::Center)
            ->SetMargins(0, 3, 0, 0)->SetWrapping(false);

        auto l_LevelCol = XUIVLayout::Make({ m_Level });
        l_LevelCol->OnReady([](CVLayout* x) -> void {
            x->LElement().Ptr()->set_flexibleHeight(0.0f);
            x->HOrVLayoutGroup().Ptr()->set_childForceExpandHeight(false);
            x->HOrVLayoutGroup().Ptr()->set_childAlignment(UnityEngine::TextAnchor::UpperRight);
        });

        auto l_BottomRow = XUIHLayout::Make({ l_PointsCol, l_LevelCol });
        l_BottomRow->OnReady([](CHLayout* x) -> void {
            x->LElement().Ptr()->set_flexibleHeight(0.0f);
            x->HOrVLayoutGroup().Ptr()->set_childForceExpandWidth(false);
            x->HOrVLayoutGroup().Ptr()->set_childAlignment(UnityEngine::TextAnchor::MiddleCenter);
        });
        l_BottomRow->SetWidth(64.0f)->SetHeight(10.9f)->SetPadding(0, 2, 0, 0)->SetSpacing(1.0f);

        auto l_RightCol = XUIVLayout::Make({ l_TopRow, l_BottomRow });
        l_RightCol->OnReady([](CVLayout* x) -> void {
            x->LElement().Ptr()->set_flexibleHeight(0.0f);
            x->HOrVLayoutGroup().Ptr()->set_childForceExpandHeight(false);
            x->HOrVLayoutGroup().Ptr()->set_childAlignment(UnityEngine::TextAnchor::UpperLeft);
        });
        l_RightCol->SetWidth(64.0f)->SetHeight(23.0f)->SetPadding(0)->SetSpacing(0.75f);

        auto l_Header = XUIHLayout::Make({ l_LeftCol, l_RightCol });
        l_Header->OnReady([](CHLayout* x) -> void {
            x->LElement().Ptr()->set_flexibleHeight(0.0f);
            x->HOrVLayoutGroup().Ptr()->set_childForceExpandHeight(false);
            x->HOrVLayoutGroup().Ptr()->set_childForceExpandWidth(false);
            x->HOrVLayoutGroup().Ptr()->set_childAlignment(UnityEngine::TextAnchor::UpperLeft);
        });
        l_Header->SetWidth(86.0f)->SetHeight(23.0f)->SetPadding(0)->SetSpacing(2.0f);

        return l_Header;
    }

    void PlayerCardView::BuildTrophies()
    {
        m_Trophies = XUIHLayout::Make();
        m_Trophies->SetPadding(1, 0, 0, 0)->SetSpacing(2.0f);
        m_Trophies->OnReady([this](CHLayout* layout) -> void {
            layout->LElement().Ptr()->set_flexibleHeight(0.0f);
            layout->HOrVLayoutGroup().Ptr()->set_childForceExpandHeight(false);
            layout->HOrVLayoutGroup().Ptr()->set_childForceExpandWidth(false);
            layout->HOrVLayoutGroup().Ptr()->set_childAlignment(UnityEngine::TextAnchor::MiddleCenter);

            UnityEngine::Sprite* l_Sprites[5] = {
                Resources::Instance().PlasticSprite(),
                Resources::Instance().SilverSprite(),
                Resources::Instance().GoldSprite(),
                Resources::Instance().DiamondSprite(),
                Resources::Instance().RubySprite(),
            };

            for (int l_I = 0; l_I < 5; ++l_I)
            {
                auto l_Trophy = XUIHLayout::Make();
                l_Trophy->SetWidth(15.6f)->SetPadding(0);
                auto* l_Sprite = l_Sprites[l_I];
                l_Trophy->OnReady([this, l_I, l_Sprite](CHLayout* x) -> void {
                    auto l_Image = XUIImage::Make(l_Sprite);
                    l_Image->SetWidth(3.6f)->SetHeight(3.6f);
                    l_Image->BuildUI(x->get_transform());

                    auto l_Text = XUIText::Make(u"");
                    l_Text->Bind(&m_TrophyTexts[l_I])->SetFontSize(3.6f);
                    l_Text->BuildUI(x->get_transform());

                    x->HOrVLayoutGroup().Ptr()->set_childForceExpandHeight(false);
                    x->HOrVLayoutGroup().Ptr()->set_childForceExpandWidth(false);
                    x->HOrVLayoutGroup().Ptr()->set_childAlignment(UnityEngine::TextAnchor::MiddleCenter);
                });
                l_Trophy->BuildUI(layout->get_transform());
            }
        });
    }

    void PlayerCardView::BuildCategories()
    {
        m_Categories = XUIVLayout::Make();
        m_Categories->SetPadding(0)->SetSpacing(0);
        m_Categories->OnReady([this](CVLayout* layout) -> void {
            layout->LElement().Ptr()->set_flexibleHeight(0.0f);
            layout->HOrVLayoutGroup().Ptr()->set_childForceExpandHeight(false);
            layout->HOrVLayoutGroup().Ptr()->set_childAlignment(UnityEngine::TextAnchor::MiddleCenter);

            // Balance
            auto l_Dots = XUIText::Make(u"");
            l_Dots->Bind(&m_BalanceDots);
            auto l_Val = XUIText::Make(u"");
            l_Val->Bind(&m_BalanceValue);
            auto l_Balance = XUIVLayout::Make({ l_Dots, l_Val });
            l_Balance->SetPadding(0)->SetSpacing(-1.5f);
            auto l_BalancePtr = l_Balance;
            l_Balance->OnReady([](CVLayout* x) -> void {
                x->LElement().Ptr()->set_flexibleHeight(0.0f);
                x->HOrVLayoutGroup().Ptr()->set_childForceExpandHeight(false);
                x->HOrVLayoutGroup().Ptr()->set_childForceExpandWidth(false);
                x->HOrVLayoutGroup().Ptr()->set_childAlignment(UnityEngine::TextAnchor::MiddleCenter);
            });

            m_AvgText = XUIText::Make(u"");
            m_AvgText->Bind(&m_AvgText)->SetFontSize(3.8f)->SetStyle(BoldItalicStyle())->SetWrapping(false);

            auto l_CenterCol = XUIVLayout::Make({ m_AvgText, l_BalancePtr });
            l_CenterCol->OnReady([](CVLayout* x) -> void {
                x->LElement().Ptr()->set_flexibleHeight(0.0f);
                x->HOrVLayoutGroup().Ptr()->set_childForceExpandHeight(false);
                x->HOrVLayoutGroup().Ptr()->set_childAlignment(UnityEngine::TextAnchor::MiddleCenter);
            });
            l_CenterCol->SetWidth(24.0f)->SetPadding(0)->SetSpacing(-1.0f);

            // Category columns (2 columns x 3 cells)
            auto l_MakeCell = [this](int p_CellIndex, CVLayout* p_Parent) -> void {
                auto l_Cell = XUIHLayout::Make();
                l_Cell->SetWidth(30.0f)->SetPadding(0)->SetSpacing(0.6f);
                l_Cell->OnReady([this, p_CellIndex](CHLayout* cell) -> void {
                    cell->HOrVLayoutGroup().Ptr()->set_childForceExpandHeight(false);
                    cell->HOrVLayoutGroup().Ptr()->set_childForceExpandWidth(false);
                    cell->HOrVLayoutGroup().Ptr()->set_childAlignment(UnityEngine::TextAnchor::MiddleCenter);

                    auto l_Name = XUIText::Make(u"");
                    l_Name->Bind(&m_CategoryNames[p_CellIndex])->SetFontSize(3.6f)->SetAlign(TextAlignmentOptions::MidlineRight)->SetWrapping(false);
                    l_Name->BuildUI(cell->get_transform());

                    auto l_Level = XUIText::Make(u"");
                    l_Level->Bind(&m_CategoryLevels[p_CellIndex])->SetFontSize(3.6f)->SetStyle(FontStyles::Bold)
                        ->SetAlign(TextAlignmentOptions::MidlineLeft)->SetWrapping(false);
                    l_Level->BuildUI(cell->get_transform());
                });
                l_Cell->BuildUI(p_Parent->get_transform());
            };

            // Explicit construction (matches Classic: colLeft cells 0..2, colRight cells 3..5)
            auto l_ColLeft = XUIVLayout::Make();
            auto l_ColRight = XUIVLayout::Make();
            l_ColLeft->OnReady([this, l_MakeCell](CVLayout* x) -> void {
                x->LElement().Ptr()->set_flexibleHeight(0.0f);
                x->HOrVLayoutGroup().Ptr()->set_childForceExpandHeight(false);
                x->HOrVLayoutGroup().Ptr()->set_childAlignment(UnityEngine::TextAnchor::MiddleCenter);
                for (int l_I = 0; l_I < 3; ++l_I)
                    l_MakeCell(l_I, x);
            });
            l_ColRight->OnReady([this, l_MakeCell](CVLayout* x) -> void {
                x->LElement().Ptr()->set_flexibleHeight(0.0f);
                x->HOrVLayoutGroup().Ptr()->set_childForceExpandHeight(false);
                x->HOrVLayoutGroup().Ptr()->set_childAlignment(UnityEngine::TextAnchor::MiddleCenter);
                for (int l_I = 0; l_I < 3; ++l_I)
                    l_MakeCell(3 + l_I, x);
            });

            auto l_Row = XUIHLayout::Make({ l_ColLeft, l_CenterCol, l_ColRight });
            l_Row->OnReady([](CHLayout* x) -> void {
                x->LElement().Ptr()->set_flexibleHeight(0.0f);
                x->HOrVLayoutGroup().Ptr()->set_childForceExpandHeight(false);
                x->HOrVLayoutGroup().Ptr()->set_childForceExpandWidth(false);
                x->HOrVLayoutGroup().Ptr()->set_childAlignment(UnityEngine::TextAnchor::MiddleCenter);
            });
            l_Row->SetWidth(86.0f)->SetHeight(16.5f)->SetPadding(0)->SetSpacing(1.0f);
            l_Row->BuildUI(layout->get_transform());

            // Pager
            m_PageLeft = XUISecondaryButton::Make(u"<", [this]() -> void {
                m_Page--;
                RenderCategoriesPage();
            });
            m_PageLeft->Bind(&m_PageLeft)->SetWidth(5.0f)->SetHeight(3.0f)->SetColor(Col(1.0f, 1.0f, 1.0f, 1.0f));
            m_PageLeft->OnReady([](CSecondaryButton* x) -> void { ApplySecondaryButtonStyle(x, 5.0f, 3.0f); });

            m_PageRight = XUISecondaryButton::Make(u">", [this]() -> void {
                m_Page++;
                RenderCategoriesPage();
            });
            m_PageRight->Bind(&m_PageRight)->SetWidth(5.0f)->SetHeight(3.0f)->SetColor(Col(1.0f, 1.0f, 1.0f, 1.0f));
            m_PageRight->OnReady([](CSecondaryButton* x) -> void { ApplySecondaryButtonStyle(x, 5.0f, 3.0f); });

            m_Pager = XUIHLayout::Make({ m_PageLeft, m_PageRight });
            m_Pager->Bind(&m_Pager)->OnReady([](CHLayout* x) -> void {
                x->LElement().Ptr()->set_flexibleHeight(0.0f);
            });
            m_Pager->SetHeight(3.0f)->SetPadding(0)->SetSpacing(16.0f);
            m_Pager->BuildUI(layout->get_transform());
        });
    }

    void PlayerCardView::BuildActions()
    {
        m_Actions = XUIVLayout::Make(u"PlayerCardActions", {});
        m_Actions->OnReady([this](CVLayout* layout) -> void {
            // Guild selector
            m_GuildSelector = XUIHLayout::Make(u"GuildSelector", {});
            m_GuildSelector->OnReady([this](CHLayout* element) -> void {
                std::vector<std::shared_ptr<IXUIElement>> l_Childs;
                for (int l_I = 0; l_I < 6; ++l_I)
                {
                    auto l_Button = XUIIconButton::Make([this, l_I]() -> void {
                        const int l_Id = m_GuildButtonIds[l_I];
                        if (l_Id >= 0)
                        {
                            PlayerCardActionMessage l_Msg;
                            l_Msg.kind = PlayerCardActionMessage::EKind::SelectGuild;
                            l_Msg.guildId = l_Id;
                            Send(l_Msg);
                        }
                    });
                    l_Button->Bind(&m_GuildButtons[l_I]);
                    l_Childs.push_back(l_Button);
                }

                auto l_Arrow = XUIIconButton::Make([this]() -> void {
                    if (m_ActionData.guilds.empty())
                        return;
                    GuildPickerFlowCoordinator::Instance()->Show(m_ActionData.guilds, [this](int p_GuildId) -> void {
                        PlayerCardActionMessage l_Msg;
                        l_Msg.kind = PlayerCardActionMessage::EKind::SelectGuild;
                        l_Msg.guildId = p_GuildId;
                        Send(l_Msg);
                    });
                });
                l_Arrow->SetSprite(Resources::Instance().DownArrowSprite())->SetWidth(10.0f)->SetHeight(10.0f);
                l_Arrow->OnReady([](CIconButton* x) -> void {
                    x->get_transform()->set_localRotation(UnityEngine::Quaternion::Euler(0.0f, 0.0f, 90.0f));
                });
                l_Childs.push_back(l_Arrow);

                XUIHLayout::Make(l_Childs)->BuildUI(element->get_transform());
                element->SetBackgroundColor(WithAlpha(Col(0.0f, 0.0f, 0.0f, 1.0f), 1.0f));
            });

            auto l_Label = XUIText::Make(u"Select a guild or context");
            l_Label->SetColor(Yellow());

            auto l_SettingsBtn = MakeGSButton(u"Card settings", 24.0f, 5.0f, [this]() -> void {
                Send(MakeAction(PlayerCardActionMessage::EKind::OpenSettings));
            });
            auto l_PlaylistsBtn = MakeGSButton(u"Playlists", 20.0f, 5.0f, [this]() -> void {
                Send(MakeAction(PlayerCardActionMessage::EKind::OpenPlaylists));
            });

            m_ContextDropdown = XUIDropdown::Make();
            m_ContextDropdown->Bind(&m_ContextDropdown);
            m_ContextDropdown->OnValueChanged([this](int p_Index, std::u16string_view) -> void {
                if (m_RenderingActions || p_Index < 0 || p_Index >= static_cast<int>(m_ActionData.contexts.size()))
                    return;
                PlayerCardActionMessage l_Msg;
                l_Msg.kind = PlayerCardActionMessage::EKind::SelectContext;
                l_Msg.contextId = m_ActionData.contexts[p_Index].id;
                Send(l_Msg);
            });
            m_ContextDropdown->OnReady([](CDropdown* x) -> void { ApplyDropdownStyle(x); });

            XUIVLayout::Make({
                l_Label,
                m_GuildSelector,
                XUIHLayout::Make({ l_SettingsBtn, l_PlaylistsBtn }),
                m_ContextDropdown,
            })->BuildUI(layout->get_transform());
        });
        m_Actions->Bind(&m_Actions)->BuildUI(get_transform());
    }

    void PlayerCardView::BuildMessage()
    {
        m_MessageText = XUIText::Make(u"");
        m_MessageText->Bind(&m_MessageText)->SetColor(RedAccent());

        auto l_Browser = MakeGSButton(u"Open in browser", 30.0f, 4.0f, [this]() -> void {
            Send(MakeAction(PlayerCardActionMessage::EKind::OpenWebsite));
        });
        m_Retry = MakeGSButton(u"Retry", 20.0f, 4.0f, [this]() -> void {
            Send(MakeAction(PlayerCardActionMessage::EKind::Retry));
        });
        m_Retry->Bind(&m_Retry);

        m_Message = XUIVLayout::Make({
            m_MessageText,
            XUIHLayout::Make({ l_Browser, m_Retry }),
        });
        m_Message->Bind(&m_Message)->BuildUI(get_transform());
    }

    void PlayerCardView::BuildLoading()
    {
        m_Loading = XUIVLayout::Make({});
        m_Loading->OnReady([this](CVLayout* layout) -> void {
            auto l_Templates = UnityEngine::Resources::FindObjectsOfTypeAll<GlobalNamespace::LoadingControl*>();
            auto* l_Template = l_Templates ? l_Templates->FirstOrDefault([](GlobalNamespace::LoadingControl* p_Item) -> bool { return p_Item != nullptr; }) : nullptr;
            if (l_Template)
            {
                auto l_Instance = UnityEngine::GameObject::Instantiate(l_Template->get_gameObject(), layout->get_transform(), false);
                if (l_Instance)
                {
                    l_Instance->set_name(u"GuildSaberLoadingIndicator");
                    m_LoadingControlGO = l_Instance.unsafePtr();
                    auto* l_LoadingControl = l_Instance->GetComponent<GlobalNamespace::LoadingControl*>();
                    if (l_LoadingControl)
                        l_LoadingControl->ShowLoading(u"");
                    return;
                }
            }

            auto l_Fallback = XUIText::Make(u"Loading...");
            l_Fallback->SetFontSize(4.0f);
            l_Fallback->BuildUI(layout->get_transform());
        });
        m_Loading->Bind(&m_Loading)->BuildUI(get_transform());
    }

    void PlayerCardView::OnViewCreation_Impl()
    {
        Resources::Instance().EnsureLoaded();

        BuildTrophies();
        BuildCategories();

        auto l_Header = BuildHeader();

        auto l_Divider = XUIImage::Make();
        l_Divider->OnReady([this](CImage* x) -> void {
            x->LElement().Ptr()->set_flexibleHeight(0.0f);
            x->ImageC().Ptr()->set_preserveAspect(false);
            m_Divider = x->ImageC().Ptr()->get_gameObject()->GetComponent<HMUI::ImageView*>();
        });
        l_Divider->SetWidth(86.0f)->SetHeight(0.35f);

        m_Root = XUIVLayout::Make({ l_Header, l_Divider, m_Trophies, m_Categories });
        m_Root->SetBackground(true)->SetBackground(true, WithAlpha(Col(0.0f, 0.0f, 0.0f, 1.0f), 0.8f));
        m_Root->OnReady([](CVLayout* x) -> void {
            x->CSizeFitter().Ptr()->set_horizontalFit(UnityEngine::UI::ContentSizeFitter::FitMode::Unconstrained);
            x->CSizeFitter().Ptr()->set_verticalFit(UnityEngine::UI::ContentSizeFitter::FitMode::Unconstrained);
            x->HOrVLayoutGroup().Ptr()->set_childForceExpandHeight(false);
            x->HOrVLayoutGroup().Ptr()->set_childAlignment(UnityEngine::TextAnchor::UpperCenter);
        });
        m_Root->SetPadding(1)->SetSpacing(0);
        m_Root->Bind(&m_Root)->BuildUI(get_transform());

        UnityEngine::Sprite* l_BorderSprite = nullptr;
        UnityEngine::Material* l_BorderMaterial = nullptr;
        TryGetBorderAssets(l_BorderSprite, l_BorderMaterial);

        m_BorderLayout = XUIVLayout::Make();
        m_BorderLayout->SetBackground(true)->Bind(&m_BorderLayout);
        m_BorderLayout->OnReady([this, l_BorderSprite, l_BorderMaterial](CVLayout* x) -> void {
            m_Border = x->get_gameObject()->GetComponent<HMUI::ImageView*>();
            if (m_Border)
            {
                if (l_BorderMaterial) m_Border->set_material(l_BorderMaterial);
                if (l_BorderSprite)   m_Border->set_sprite(l_BorderSprite);
            }
            x->CSizeFitter().Ptr()->set_verticalFit(UnityEngine::UI::ContentSizeFitter::FitMode::Unconstrained);
            x->CSizeFitter().Ptr()->set_horizontalFit(UnityEngine::UI::ContentSizeFitter::FitMode::Unconstrained);
        });
        m_BorderLayout->BuildUI(get_transform());

        BuildActions();
        BuildMessage();
        BuildLoading();

        if (ModalContainerRTransform().Ptr())
        {
            auto* l_ModalRT = ModalContainerRTransform().Ptr();
            const auto l_Scale = l_ModalRT->get_localScale();
            l_ModalRT->set_localScale(Vector3(l_Scale.x * 0.6f, l_Scale.y * 0.6f, l_Scale.z * 0.6f));
        }

        m_Ready = true;
        if (m_HasPending)
        {
            m_HasPending = false;
            ApplyState(m_Pending);
        }
    }

    ////////////////////////////////////////////////////////////////////////////
    // GuildPickerView
    ////////////////////////////////////////////////////////////////////////////

    CP_SDK_IL2CPP_INHERIT_INIT(GuildPickerView);

    CP_SDK_IL2CPP_DECLARE_CTOR_IMPL(GuildPickerView)
    {
        OnViewCreation = [this]() -> void { OnViewCreation_Impl(); };
    }

    CP_SDK_IL2CPP_DECLARE_DTOR_MONOBEHAVIOUR_IMPL(GuildPickerView)
    {
    }

    void GuildPickerView::OnViewCreation_Impl()
    {
        Resources::Instance().EnsureLoaded();

        auto l_Scroll = XUIVScrollView::Make();
        l_Scroll->Bind(&m_GuildList);

        auto l_Row = XUIHLayout::Make({ l_Scroll });
        l_Row->SetHeight(80.0f);
        l_Row->OnReady([](CHLayout* x) -> void {
            x->CSizeFitter().Ptr()->set_verticalFit(UnityEngine::UI::ContentSizeFitter::FitMode::Unconstrained);
            x->CSizeFitter().Ptr()->set_horizontalFit(UnityEngine::UI::ContentSizeFitter::FitMode::Unconstrained);
            x->HOrVLayoutGroup().Ptr()->set_childForceExpandHeight(true);
            x->HOrVLayoutGroup().Ptr()->set_childForceExpandWidth(true);
        });

        auto l_Root = XUIVLayout::Make({ l_Row });
        l_Root->SetWidth(100.0f)->SetHeight(80.0f)->SetBackground(true, Col(0.0f, 0.0f, 0.0f, 0.0f));
        l_Root->OnReady([this](CVLayout*) -> void {
            m_IsReady = true;
            RenderGuilds();
        });
        l_Root->BuildUI(get_transform());
    }

    void GuildPickerView::Render(const std::vector<PlayerCardGuild>& p_Guilds)
    {
        m_Guilds = p_Guilds;
        if (m_IsReady)
            RenderGuilds();
    }

    void GuildPickerView::RenderGuilds()
    {
        if (!m_GuildList)
            return;

        while (m_Buttons.size() < m_Guilds.size())
        {
            const int l_Index = static_cast<int>(m_Buttons.size());

            auto l_Icon = XUIIconButton::Make();
            auto l_Name = XUIText::Make(u"");
            l_Name->SetMargins(0, 1, 0, 0);
            l_Name->OnReady([](CText* x) -> void {
                x->LElement().Ptr()->set_ignoreLayout(true);
                auto* l_RT = x->RTransform().Ptr();
                l_RT->set_sizeDelta(Vector2::get_zero());
                l_RT->set_anchorMin(Vector2::get_zero());
                l_RT->set_anchorMax(Vector2::get_one());
            });

            auto l_IconCol = XUIVLayout::Make({ l_Icon });
            l_IconCol->SetMinWidth(8.0f);
            auto l_NameRow = XUIHLayout::Make({ l_Name });
            l_NameRow->SetMinWidth(50.0f);
            auto l_Inner = XUIHLayout::Make({ l_IconCol, l_NameRow });

            auto l_Button = XUISecondaryButton::Make(u"");
            l_Button->SetWidth(70.0f)->SetHeight(10.0f);
            l_Button->OnReady([l_Inner](CSecondaryButton* element) -> void {
                l_Inner->SetHeight(10.0f)->SetMinHeight(8.0f);
                l_Inner->BuildUI(element->get_transform());
                ApplySecondaryButtonStyle(element, 70.0f, 10.0f);
            });
            l_Button->OnClick([this, l_Index]() -> void {
                if (l_Index < static_cast<int>(m_Buttons.size()) && OnGuildSelected)
                    OnGuildSelected(m_Buttons[l_Index].guildId);
            });

            ButtonEntry l_Entry;
            l_Entry.button = l_Button;
            l_Entry.icon = l_Icon;
            l_Entry.name = l_Name;
            l_Entry.guildId = 0;
            m_Buttons.push_back(l_Entry);

            l_Button->BuildUI(m_GuildList->Element().Ptr()->Container().Ptr());
        }

        auto* l_Placeholder = Resources::Instance().WhiteLogo();
        for (size_t l_I = 0; l_I < m_Buttons.size(); ++l_I)
        {
            const bool l_Active = l_I < m_Guilds.size();
            m_Buttons[l_I].button->SetActive(l_Active);
            if (!l_Active)
                continue;

            const auto& l_Guild = m_Guilds[l_I];
            m_Buttons[l_I].guildId = l_Guild.id;

            auto* l_Tex = GetCachedImage(GuildIconKey(l_Guild.id));
            if (!l_Tex)
                l_Tex = l_Placeholder;
            m_Buttons[l_I].icon->SetSprite(GetSpriteForTexture(l_Tex));
            m_Buttons[l_I].icon->SetWidth(8.0f)->SetHeight(8.0f);

            const std::string l_Name = l_Guild.name.size() > 32 ? (l_Guild.name.substr(0, 30) + "...") : l_Guild.name;
            m_Buttons[l_I].name->SetText(U(l_Name));
        }
    }

    ////////////////////////////////////////////////////////////////////////////
    // GuildPickerFlowCoordinator
    ////////////////////////////////////////////////////////////////////////////

    CP_SDK_IL2CPP_INHERIT_INIT(GuildPickerFlowCoordinator);

    CP_SDK_IL2CPP_DECLARE_CTOR_IMPL(GuildPickerFlowCoordinator)
    {
        Title = [this]() -> std::u16string_view { return u"Select guild"; };
        GetInitialViewsController = [this]() -> t_Views {
            if (!m_View)
            {
                m_View = CP_SDK_BS::UI::HMUIUIUtils::CreateViewController<GuildPickerView*>();
                if (m_View)
                {
                    m_View->OnGuildSelected = [this](int p_GuildId) -> void {
                        auto l_Selected = m_Selected;
                        Dismiss();
                        if (l_Selected)
                            l_Selected(p_GuildId);
                    };
                }
            }
            return { m_View.Ptr(false), nullptr, nullptr };
        };
    }

    CP_SDK_IL2CPP_DECLARE_DTOR_MONOBEHAVIOUR_IMPL(GuildPickerFlowCoordinator)
    {
    }

    GuildPickerFlowCoordinator* GuildPickerFlowCoordinator::Instance()
    {
        static CP_SDK::Utils::MonoPtr<GuildPickerFlowCoordinator> s_Instance;
        if (!s_Instance)
            s_Instance = CP_SDK_BS::UI::HMUIUIUtils::CreateFlowCoordinator<GuildPickerFlowCoordinator*>();
        return s_Instance.Ptr();
    }

    void GuildPickerFlowCoordinator::Show(const std::vector<PlayerCardGuild>& p_Guilds, std::function<void(int)> p_Selected)
    {
        m_Selected = std::move(p_Selected);
        if (!m_View)
        {
            m_View = CP_SDK_BS::UI::HMUIUIUtils::CreateViewController<GuildPickerView*>();
            if (m_View)
            {
                m_View->OnGuildSelected = [this](int p_GuildId) -> void {
                    auto l_Selected = m_Selected;
                    Dismiss();
                    if (l_Selected)
                        l_Selected(p_GuildId);
                };
            }
        }
        if (m_View)
            m_View->Render(p_Guilds);
        Present(false);
    }

    ////////////////////////////////////////////////////////////////////////////
    // PlayerCardManager
    ////////////////////////////////////////////////////////////////////////////

    namespace
    {
        struct TimeOnlyLite
        {
            int hours = 0;
            int minutes = 0;
            int seconds = 0;
        };

        TimeOnlyLite TimeFromSeconds(float p_Seconds)
        {
            TimeOnlyLite l_Result;
            l_Result.hours   = static_cast<int>(p_Seconds / 3600.0f);
            l_Result.minutes = static_cast<int>(p_Seconds / 60.0f) - l_Result.hours * 60;
            const float l_Secs = p_Seconds - l_Result.hours * 3600.0f - l_Result.minutes * 60.0f;
            l_Result.seconds = static_cast<int>(l_Secs);
            return l_Result;
        }

        int TodayDayOfMonth()
        {
            const std::time_t l_Now = std::time(nullptr);
            std::tm l_Tm{};
            localtime_r(&l_Now, &l_Tm);
            return l_Tm.tm_mday;
        }
    }

    PlayerCardManager& PlayerCardManager::Instance()
    {
        static PlayerCardManager s_Instance;
        return s_Instance;
    }

    void PlayerCardManager::Initialize()
    {
        if (m_Initialized)
            return;
        m_Initialized = true;

        LogI("Initializing player card manager...");

        TryGuarded("PlayerCard.LoadResources", [this]() -> void {
            Resources::Instance().EnsureLoaded();
            g_Config.playerCard.Migrate();
        });

        TryGuarded("PlayerCard.CreateRoot", [this]() -> void {
            m_PanelRoot = UnityEngine::GameObject::New_ctor(u"GuildSaberRoot");
            UnityEngine::Object::DontDestroyOnLoad(m_PanelRoot.Ptr());
        });

        TryGuarded("PlayerCard.CreatePanel", [this]() -> void {
            if (!m_PanelRoot)
                return;

            m_Panel = CP_SDK::UI::UISystem::FloatingPanelFactory->Create(u"PlayerCardFloatingPanel", m_PanelRoot->get_transform());
            if (!m_Panel)
                return;

            UnityEngine::Object::DontDestroyOnLoad(m_Panel->get_gameObject());
            m_Panel->SetAlignWithFloor(false);
            m_Panel->SetBackground(false);
            m_Panel->SetAllowMovement(g_Config.playerCard.showHandle);
            m_Panel->SetRadius(0.0f);
            m_Panel->SetSize(Vector2(50.0f, 20.0f));

            m_Panel->OnRelease([this](const CP_SDK::Utils::MonoPtr<CFloatingPanel>&) -> void {
                if (!m_Panel)
                    return;
                auto* l_RT = m_Panel->RTransform().Ptr();
                if (!l_RT)
                    return;
                CardTransformCfg l_Transform;
                l_Transform.position = l_RT->get_position();
                l_Transform.rotation = l_RT->get_rotation();
                OnTransformChanged(l_Transform);
            });
        });

        TryGuarded("PlayerCard.CreateView", [this]() -> void {
            if (!m_Panel)
                return;

            m_View = CP_SDK::UI::UISystem::CreateViewController<PlayerCardView*>();
            if (m_View)
            {
                m_View->OnAction = [this](PlayerCardActionMessage p_Message) -> void {
                    TryGuarded("PlayerCard.OnAction", [this, p_Message]() -> void { OnActionRequested(p_Message); });
                };
                m_View->OnRequestSize = [this](Vector2 p_Size) -> void {
                    TryGuarded("PlayerCard.OnPanelSize", [this, p_Size]() -> void { OnPanelSizeRequested(p_Size); });
                };
            }
            m_Panel->SetViewController(m_View.Ptr(false));
        });

        TryGuarded("PlayerCard.CreateSettings", [this]() -> void {
            auto* l_Settings = PlayerCardSettingsFlowCoordinator::Instance();
            if (!l_Settings)
                return;
            l_Settings->OnSettingsChanged = [this](const PlayerCardSettingsMessage& p_Message) -> void {
                TryGuarded("PlayerCard.OnSettingsChanged", [this, p_Message]() -> void { OnSettingsChanged(p_Message); });
            };
        });

        TryGuarded("PlayerCard.AddListeners", [this]() -> void {
            GuildSaberManager::Instance().AddListener([this](const RuntimeState& p_State) -> void {
                OnRuntimeStateChanged(p_State);
            });
            CP_SDK_BS::Game::Logic::OnSceneChange += [this](CP_SDK_BS::Game::Logic::ESceneType p_Scene) -> void {
                TryGuarded("PlayerCard.OnSceneChanged", [this, p_Scene]() -> void { OnSceneChanged(p_Scene); });
            };
        });

        TryGuarded("PlayerCard.InitPlayTime", [this]() -> void {
            InitPlayTime();

            if (m_View)
            {
                const TimeOnlyLite l_Time = TimeFromSeconds(m_PlayTimeLast);
                m_View->RenderTimer(l_Time.hours, l_Time.minutes, l_Time.seconds);
            }
        });

        TryGuarded("PlayerCard.InitialScene", [this]() -> void {
            OnSceneChanged(CP_SDK_BS::Game::Logic::ActiveScene());
        });

        TryGuarded("PlayerCard.InitialState", [this]() -> void {
            OnRuntimeStateChanged(GuildSaberManager::Instance().State());
        });

        LogI("Player card manager initialized.");
    }

    void PlayerCardManager::SetPaused(bool p_Paused)
    {
        if (CP_SDK_BS::Game::Logic::ActiveScene() != CP_SDK_BS::Game::Logic::ESceneType::Playing)
            return;

        m_Placement = p_Paused ? EPlayerCardPlacement::GameplayPaused : EPlayerCardPlacement::GameplayRunning;
        ApplyVisibility();
    }

    void PlayerCardManager::OnSceneChanged(CP_SDK_BS::Game::Logic::ESceneType p_Scene)
    {
        switch (p_Scene)
        {
            case CP_SDK_BS::Game::Logic::ESceneType::Menu:
                m_Placement = EPlayerCardPlacement::Menu;
                break;
            case CP_SDK_BS::Game::Logic::ESceneType::Playing:
                m_Placement = EPlayerCardPlacement::GameplayRunning;
                break;
            default:
                m_Placement = EPlayerCardPlacement::Inactive;
                break;
        }

        switch (m_Placement)
        {
            case EPlayerCardPlacement::Menu:
                SetTransform(g_Config.playerCard.menuTransform);
                break;
            case EPlayerCardPlacement::GameplayRunning:
                SetTransform(g_Config.playerCard.inSongTransform);
                break;
            default:
                break;
        }

        if (m_View)
            m_View->SetPlayTimeVisible(m_Placement == EPlayerCardPlacement::Menu);
        ApplyVisibility();
    }

    void PlayerCardManager::MoveToActiveScene()
    {
        if (!m_Panel)
            return;
        auto l_PanelGO = m_Panel->get_gameObject();
        UnityEngine::SceneManagement::SceneManager::MoveGameObjectToScene(l_PanelGO.unsafePtr(), UnityEngine::SceneManagement::SceneManager::GetActiveScene());
    }

    void PlayerCardManager::ApplyVisibility()
    {
        if (!m_Panel)
            return;
        const bool l_Visible = g_Config.playerCard.enabled
            && (m_Placement == EPlayerCardPlacement::Menu || m_Placement == EPlayerCardPlacement::GameplayPaused);
        m_Panel->get_gameObject()->SetActive(l_Visible);
    }

    void PlayerCardManager::SetTransform(const CardTransformCfg& p_Transform)
    {
        if (!m_Panel)
            return;
        auto* l_RT = m_Panel->RTransform().Ptr();
        if (!l_RT)
            return;
        l_RT->set_position(p_Transform.position);
        l_RT->set_rotation(p_Transform.rotation);
    }

    void PlayerCardManager::OnPanelSizeRequested(UnityEngine::Vector2 p_Size)
    {
        if (!m_Panel)
            return;
        m_Panel->SetSize(p_Size);
    }

    void PlayerCardManager::OnTransformChanged(const CardTransformCfg& p_Transform)
    {
        switch (m_Placement)
        {
            case EPlayerCardPlacement::Menu:
                g_Config.playerCard.menuTransform = p_Transform;
                break;
            case EPlayerCardPlacement::GameplayRunning:
            case EPlayerCardPlacement::GameplayPaused:
                g_Config.playerCard.inSongTransform = p_Transform;
                break;
            default:
                return;
        }
        ConfigSave();
    }

    void PlayerCardManager::OnRuntimeStateChanged(const RuntimeState& p_State)
    {
        TryGuarded("PlayerCard.OnRuntimeStateChanged", [this, &p_State]() -> void {
        m_Session = Session();

        if (m_View)
        {
            PlayerCardViewState l_ViewState;
            switch (p_State.kind)
            {
                case EStateKind::Loading:
                    l_ViewState.kind = PlayerCardViewState::EKind::Loading;
                    m_View->Render(l_ViewState);
                    break;
                case EStateKind::AccountRequired:
                    l_ViewState.kind = PlayerCardViewState::EKind::Unavailable;
                    l_ViewState.message = "Create or link your GuildSaber account to use the player card.";
                    l_ViewState.canRetry = true;
                    m_View->Render(l_ViewState);
                    break;
                case EStateKind::NoGuilds:
                    l_ViewState.kind = PlayerCardViewState::EKind::Unavailable;
                    l_ViewState.message = "You have not joined a guild yet. Join one on GuildSaber, then retry.";
                    l_ViewState.canRetry = true;
                    m_View->Render(l_ViewState);
                    break;
                case EStateKind::Failed:
                    LogW("GuildSaber runtime error: " + p_State.message);
                    l_ViewState.kind = PlayerCardViewState::EKind::Unavailable;
                    l_ViewState.message = p_State.message;
                    l_ViewState.canRetry = p_State.canRetry;
                    m_View->Render(l_ViewState);
                    break;
                case EStateKind::Ready:
                    m_Session.active = true;
                    m_Session.id = ++m_NextSessionId;
                    m_Session.snapshot = p_State.snapshot;
                    m_Session.page = EPage::Ready;
                    m_Session.avatar = nullptr;
                    m_Session.guildIcon = nullptr;
                    m_Session.guildIconsRequested = false;
                    SetPageAndRender(EPage::Ready);
                    break;
            }
        }

        RenderSettings();
        });
    }

    void PlayerCardManager::OnActionRequested(const PlayerCardActionMessage& p_Message)
    {
        switch (p_Message.kind)
        {
            case PlayerCardActionMessage::EKind::OpenActions:
                SetPageAndRender(EPage::Actions);
                break;
            case PlayerCardActionMessage::EKind::CloseActions:
                SetPageAndRender(EPage::Ready);
                break;
            case PlayerCardActionMessage::EKind::SelectGuild:
            {
                if (!m_Session.active || !m_Session.snapshot)
                    break;
                const auto& l_Guilds = m_Session.snapshot->availableGuilds;
                for (size_t l_I = 0; l_I < l_Guilds.size(); ++l_I)
                {
                    if (l_Guilds[l_I].id == p_Message.guildId)
                    {
                        GuildSaberManager::Instance().SelectGuildByIndex(static_cast<int>(l_I));
                        break;
                    }
                }
                break;
            }
            case PlayerCardActionMessage::EKind::SelectContext:
            {
                if (!m_Session.active || !m_Session.snapshot)
                    break;
                const int l_GuildId = m_Session.snapshot->CurrentGuild().id;
                GuildSaberManager::Instance().SelectGuildAsync(l_GuildId, p_Message.contextId);
                break;
            }
            case PlayerCardActionMessage::EKind::OpenSettings:
                RenderSettings();
                PlayerCardSettingsFlowCoordinator::Instance()->Present(false);
                SetPageAndRender(EPage::Ready);
                break;
            case PlayerCardActionMessage::EKind::OpenPlaylists:
                if (m_Session.active)
                {
                    PlaylistDownloaderFlowCoordinator::Instance()->Show();
                    SetPageAndRender(EPage::Ready);
                }
                break;
            case PlayerCardActionMessage::EKind::OpenWebsite:
                CP_SDK::ChatPlexSDK::OpenURL(U(WebsiteUrl()));
                break;
            case PlayerCardActionMessage::EKind::Retry:
                GuildSaberManager::Instance().ReInitializeAsync();
                break;
        }
    }

    void PlayerCardManager::OnSettingsChanged(const PlayerCardSettingsMessage& p_Message)
    {
        using EKind = PlayerCardSettingsMessage::EKind;
        switch (p_Message.kind)
        {
            case EKind::SetEnabled:
                g_Config.playerCard.enabled = p_Message.boolValue;
                break;
            case EKind::SetShowProgress:
                g_Config.playerCard.categoryLevelViewEnabled = p_Message.boolValue;
                break;
            case EKind::SetShowHandle:
                g_Config.playerCard.showHandle = p_Message.boolValue;
                break;
            case EKind::SetColorMode:
                g_Config.playerCard.SetColorMode(p_Message.colorMode);
                break;
            case EKind::SetMainColor:
                g_Config.playerCard.colorSettings.mainCardColor = p_Message.color;
                break;
            case EKind::SetGradientStart:
                g_Config.playerCard.colorSettings.gradientColor0 = p_Message.color;
                break;
            case EKind::SetGradientEnd:
                g_Config.playerCard.colorSettings.gradientColor1 = p_Message.color;
                break;
            case EKind::ResetTimer:
                ResetPlayTime();
                break;
            case EKind::ResetMenuPosition:
                g_Config.playerCard.menuTransform = DefaultMenuTransform();
                if (m_Placement == EPlayerCardPlacement::Menu)
                    SetTransform(g_Config.playerCard.menuTransform);
                break;
            case EKind::ResetGameplayPosition:
                g_Config.playerCard.inSongTransform = DefaultInSongTransform();
                if (m_Placement == EPlayerCardPlacement::GameplayRunning || m_Placement == EPlayerCardPlacement::GameplayPaused)
                    SetTransform(g_Config.playerCard.inSongTransform);
                break;
        }

        ConfigSave();

        if (p_Message.kind == EKind::SetEnabled)
            ApplyVisibility();
        if (p_Message.kind == EKind::SetShowHandle && m_Panel)
            m_Panel->SetAllowMovement(p_Message.boolValue);

        if (p_Message.kind == EKind::SetColorMode)
            RenderSettings();

        if (m_Session.active)
            RenderSession();
    }

    void PlayerCardManager::RenderSettings()
    {
        TryGuarded("PlayerCard.RenderSettings", [this]() -> void {
            const bool l_CanCustomize = m_Session.active && m_Session.snapshot && CanCustomize(*m_Session.snapshot);
            const PlayerCardSettingsState l_State = PlayerCardSettingsState::Create(g_Config.playerCard, l_CanCustomize);
            if (auto* l_Settings = PlayerCardSettingsFlowCoordinator::Instance())
                l_Settings->Render(l_State);
        });
    }

    void PlayerCardManager::SetPageAndRender(EPage p_Page)
    {
        if (!m_Session.active || !m_Session.snapshot)
            return;

        m_Session.page = p_Page;
        RenderSession();

        if (p_Page == EPage::Ready)
        {
            if (!m_Session.avatar || !m_Session.guildIcon)
                LoadReadyAssets(m_Session.id);
        }
        else if (p_Page == EPage::Actions)
        {
            if (!m_Session.guildIconsRequested)
                LoadGuildIcons(m_Session.id);
        }
    }

    void PlayerCardManager::RenderSession()
    {
        if (!m_View || !m_Session.active || !m_Session.snapshot)
            return;

        PlayerCardViewState l_State;
        if (m_Session.page == EPage::Ready)
        {
            l_State.kind = PlayerCardViewState::EKind::Ready;
            l_State.ready = BuildPlayerCardReady(*m_Session.snapshot, g_Config.playerCard);
            l_State.avatar = m_Session.avatar;
            l_State.guildIcon = m_Session.guildIcon;
        }
        else
        {
            l_State.kind = PlayerCardViewState::EKind::Actions;
            l_State.actions = BuildPlayerCardActionData(*m_Session.snapshot);
        }
        m_View->Render(l_State);
    }

    void PlayerCardManager::LoadReadyAssets(uint64_t p_SessionId)
    {
        if (!m_Session.active || m_Session.id != p_SessionId || !m_Session.snapshot)
            return;

        auto l_Snapshot = m_Session.snapshot;
        struct LoadState
        {
            int                     pending = 2;
            UnityEngine::Texture2D* avatar = nullptr;
            UnityEngine::Texture2D* guildIcon = nullptr;
        };
        auto l_LoadState = std::make_shared<LoadState>();

        auto l_Complete = [this, p_SessionId, l_LoadState]() -> void {
            if (!m_Session.active || m_Session.id != p_SessionId)
                return;
            m_Session.avatar = l_LoadState->avatar;
            m_Session.guildIcon = l_LoadState->guildIcon;
            RenderSession();
        };

        const int l_PlayerId = l_Snapshot->PlayerId();
        const std::string l_AvatarUrl = l_Snapshot->playerExtended.player.info.avatarUrl;
        const int l_GuildId = l_Snapshot->CurrentGuild().id;

        GetOrFetchPlayerAvatar(l_PlayerId, l_AvatarUrl, [l_LoadState, l_Complete](UnityEngine::Texture2D* p_Texture) -> void {
            l_LoadState->avatar = p_Texture;
            if (--l_LoadState->pending == 0)
                l_Complete();
        });
        GetOrFetchGuildIcon(l_GuildId, [l_LoadState, l_Complete](UnityEngine::Texture2D* p_Texture) -> void {
            l_LoadState->guildIcon = p_Texture;
            if (--l_LoadState->pending == 0)
                l_Complete();
        });
    }

    void PlayerCardManager::LoadGuildIcons(uint64_t p_SessionId)
    {
        if (!m_Session.active || m_Session.id != p_SessionId || !m_Session.snapshot)
            return;

        m_Session.guildIconsRequested = true;

        std::vector<int> l_GuildIds;
        l_GuildIds.reserve(m_Session.snapshot->availableGuilds.size());
        for (const auto& l_Guild : m_Session.snapshot->availableGuilds)
            l_GuildIds.push_back(l_Guild.id);

        if (l_GuildIds.empty())
            return;

        struct LoadState
        {
            int pending = 0;
        };
        auto l_LoadState = std::make_shared<LoadState>();
        l_LoadState->pending = static_cast<int>(l_GuildIds.size());

        for (const int l_GuildId : l_GuildIds)
        {
            GetOrFetchGuildIcon(l_GuildId, [this, p_SessionId, l_LoadState](UnityEngine::Texture2D*) -> void {
                if (!m_Session.active || m_Session.id != p_SessionId)
                    return;
                if (--l_LoadState->pending == 0)
                    RenderSession();
            });
        }
    }

    void PlayerCardManager::InitPlayTime()
    {
        m_PlayTimeLast = UnityEngine::Time::get_realtimeSinceStartup();

        auto& l_Timer = g_Config.playerCard.timerConfig;
        if (l_Timer.day == TodayDayOfMonth())
        {
            const TimeOnlyLite l_Time = TimeFromSeconds(static_cast<float>(l_Timer.playDurationSec) - m_PlayTimeLast);
            m_PlayTimeAdded = static_cast<float>(l_Time.hours * 3600 + l_Time.minutes * 60 + l_Time.seconds);
            return;
        }

        l_Timer.day = TodayDayOfMonth();
        l_Timer.playDurationSec = 0;
    }

    void PlayerCardManager::ResetPlayTime()
    {
        m_PlayTimeAdded = -UnityEngine::Time::get_realtimeSinceStartup();
        m_PlayTimeLast = 0.0f;
        g_Config.playerCard.timerConfig.day = TodayDayOfMonth();
        g_Config.playerCard.timerConfig.playDurationSec = 0;
        ConfigSave();
    }

    void PlayerCardManager::SavePlayTime(bool p_SaveConfig)
    {
        g_Config.playerCard.timerConfig.day = TodayDayOfMonth();
        g_Config.playerCard.timerConfig.playDurationSec = static_cast<long long>(static_cast<int>(m_PlayTimeLast));
        if (p_SaveConfig)
            ConfigSave();
    }

    void PlayerCardManager::TickPlayTime()
    {
        const float l_Time = UnityEngine::Time::get_realtimeSinceStartup() + m_PlayTimeAdded;
        if (l_Time - m_PlayTimeLast < 1.0f)
            return;

        const TimeOnlyLite l_Timer = TimeFromSeconds(l_Time);
        if (m_View)
            m_View->RenderTimer(l_Timer.hours, l_Timer.minutes, l_Timer.seconds);
        m_PlayTimeLast = l_Time;

        m_PlayTimeSaveAccumulator += 1.0f;
        if (m_PlayTimeSaveAccumulator >= 30.0f)
        {
            m_PlayTimeSaveAccumulator = 0.0f;
            SavePlayTime(true);
        }
    }

    int PlayerCardManager::GetPlayTimeHours() const
    {
        return TimeFromSeconds(m_PlayTimeLast).hours;
    }

    int PlayerCardManager::GetPlayTimeMinutes() const
    {
        return TimeFromSeconds(m_PlayTimeLast).minutes;
    }

    int PlayerCardManager::GetPlayTimeSeconds() const
    {
        return TimeFromSeconds(m_PlayTimeLast).seconds;
    }

}
