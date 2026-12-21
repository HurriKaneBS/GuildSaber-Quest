#include "GS_RankedMap.hpp"
#include "GS_Assets.hpp"
#include "GS_Config.hpp"

#include <CP_SDK_BS/Game/Levels.hpp>
#include <CP_SDK_BS/Game/Logic.hpp>
#include <CP_SDK/Unity/MTCoroutineStarter.hpp>
#include <CP_SDK/XUI/Templates.hpp>
#include <CP_SDK/UI/Components/CImage.hpp>
#include <CP_SDK/UI/Components/CText.hpp>

#include <custom-types/shared/coroutine.hpp>
#include <custom-types/shared/delegate.hpp>

#include <GlobalNamespace/BeatmapCharacteristicSO.hpp>
#include <GlobalNamespace/BeatmapDifficulty.hpp>
#include <GlobalNamespace/LevelCompletionResults.hpp>
#include <HMUI/ImageView.hpp>
#include <System/Action.hpp>
#include <System/Action_1.hpp>
#include <System/Action_2.hpp>
#include <UnityEngine/UI/ContentSizeFitter.hpp>
#include <UnityEngine/GameObject.hpp>
#include <UnityEngine/Object.hpp>
#include <UnityEngine/RectTransform.hpp>
#include <UnityEngine/Resources.hpp>
#include <UnityEngine/Sprite.hpp>
#include <UnityEngine/Texture2D.hpp>
#include <UnityEngine/Transform.hpp>
#include <UnityEngine/UI/Button.hpp>
#include <UnityEngine/UI/LayoutElement.hpp>
#include <UnityEngine/WaitForSecondsRealtime.hpp>
#include <UnityEngine/Vector2.hpp>
#include <UnityEngine/TextAnchor.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>
#include <vector>

using namespace CP_SDK::XUI;
using namespace CP_SDK::UI::Components;
using UnityEngine::Color;
using UnityEngine::TextAnchor;

namespace GS {

    namespace {

        bool BeatmapKeyEquals(const GlobalNamespace::BeatmapKey& p_A, const GlobalNamespace::BeatmapKey& p_B)
        {
            if (p_A.difficulty.value__ != p_B.difficulty.value__)
                return false;
            if (p_A.beatmapCharacteristic.unsafePtr() != p_B.beatmapCharacteristic.unsafePtr())
                return false;
            return std::string(p_A.levelId) == std::string(p_B.levelId);
        }

        std::string DifficultyName(const GlobalNamespace::BeatmapDifficulty& p_Difficulty)
        {
            using D = GlobalNamespace::BeatmapDifficulty;
            if (p_Difficulty.value__ == D::Easy.value__)       return "Easy";
            if (p_Difficulty.value__ == D::Normal.value__)     return "Normal";
            if (p_Difficulty.value__ == D::Hard.value__)       return "Hard";
            if (p_Difficulty.value__ == D::Expert.value__)     return "Expert";
            if (p_Difficulty.value__ == D::ExpertPlus.value__) return "ExpertPlus";
            return "";
        }

        bool TryGetSongHash(GlobalNamespace::BeatmapLevel* p_Beatmap, std::string& p_Out)
        {
            if (!p_Beatmap)
                return false;

            std::u16string l_LevelId = p_Beatmap->levelID;
            const std::string l_Id = S(l_LevelId);
            if (l_Id.rfind("custom_level_", 0) != 0)
                return false;

            std::string l_Str = l_Id.substr(13, 40);
            if (l_Str.size() != 40)
                return false;
            for (char& l_C : l_Str)
            {
                if (l_C >= 'a' && l_C <= 'z')
                    l_C = static_cast<char>(l_C - 'a' + 'A');
            }
            for (char l_C : l_Str)
            {
                if (!((l_C >= '0' && l_C <= '9') || (l_C >= 'A' && l_C <= 'F')))
                    return false;
            }

            p_Out = l_Str;
            return true;
        }

        uint32_t ToEModifier(GlobalNamespace::GameplayModifiers* p_Modifiers)
        {
            if (!p_Modifiers)
                return 0;

            using GM = GlobalNamespace::GameplayModifiers;
            uint32_t l_Result = 0;

            if (p_Modifiers->get_instaFail())          l_Result |= (1u << 5);
            if (p_Modifiers->get_noFailOn0Energy())    l_Result |= (1u << 4);
            if (p_Modifiers->get_noBombs())            l_Result |= (1u << 1);
            if (p_Modifiers->get_enabledObstacleType().value__ != GM::EnabledObstacleType::All.value__)
                l_Result |= (1u << 0);
            if (p_Modifiers->get_noArrows())           l_Result |= (1u << 12);
            if (p_Modifiers->get_ghostNotes())         l_Result |= (1u << 11);
            if (p_Modifiers->get_disappearingArrows()) l_Result |= (1u << 10);
            if (p_Modifiers->get_smallCubes())         l_Result |= (1u << 6);
            if (p_Modifiers->get_proMode())            l_Result |= (1u << 7);
            if (p_Modifiers->get_strictAngles())       l_Result |= (1u << 9);
            if (p_Modifiers->get_zenMode())            l_Result |= (1u << 30);

            const int32_t l_Speed = p_Modifiers->get_songSpeed().value__;
            if (l_Speed == GM::SongSpeed::Slower.value__)
                l_Result |= (1u << 3);
            else if (l_Speed == GM::SongSpeed::Faster.value__)
                l_Result |= (1u << 8);
            else if (l_Speed == GM::SongSpeed::SuperFast.value__)
                l_Result |= (1u << 13);

            return l_Result;
        }

        custom_types::Helpers::Coroutine CoRefreshAfterDelay()
        {
            co_yield UnityEngine::WaitForSecondsRealtime::New_ctor(5.0f)->i___System__Collections__IEnumerator();
            RankedMapManager::Instance().RefreshAfterCurrentRankedMapPass();
            co_return;
        }

    }

    ////////////////////////////////////////////////////////////////////////////
    // RankedMapStats
    ////////////////////////////////////////////////////////////////////////////

    void RankedMapStats::SetActive(bool p_Active)
    {
        RankedMapManager::Instance().SetStatsActive(p_Active);
    }

    ////////////////////////////////////////////////////////////////////////////
    // RankedMapManager
    ////////////////////////////////////////////////////////////////////////////

    RankedMapManager& RankedMapManager::Instance()
    {
        static RankedMapManager s_Instance;
        return s_Instance;
    }

    void RankedMapManager::Initialize()
    {
        if (m_Initialized)
            return;
        m_Initialized = true;

        LogI("Initializing ranked map manager...");

        TryGuarded("RankedMap.AddListeners", [this]() -> void {
            GuildSaberManager::Instance().AddListener([this](const RuntimeState& p_State) -> void {
                OnRuntimeStateChanged(p_State);
            });
            CP_SDK_BS::Game::Logic::OnLevelEnded += [this](const CP_SDK_BS::Game::LevelCompletionData::Ptr& p_Data) -> void {
                TryGuarded("RankedMap.OnLevelEnded", [this, p_Data]() -> void { OnLevelEnded(p_Data); });
            };
        });

        TryGuarded("RankedMap.InitialState", [this]() -> void {
            OnRuntimeStateChanged(GuildSaberManager::Instance().State());
        });
        TryGuarded("RankedMap.BindSceneObjects", [this]() -> void {
            BindSceneObjects();
        });

        LogI("Ranked map manager initialized.");
    }

    void RankedMapManager::BindSceneObjects()
    {
        // Level detail controller
        auto l_Controllers = UnityEngine::Resources::FindObjectsOfTypeAll<GlobalNamespace::StandardLevelDetailViewController*>();
        auto* l_Controller = l_Controllers ? l_Controllers->FirstOrDefault([](GlobalNamespace::StandardLevelDetailViewController* p_Item) -> bool {
            return p_Item != nullptr;
        }) : nullptr;

        if (l_Controller && l_Controller != m_Controller.Ptr(false))
        {
            m_Controller = l_Controller;

            using t_DiffDelegate = System::Action_1<UnityW<GlobalNamespace::StandardLevelDetailViewController>>*;
            m_DifficultyDelegate = custom_types::MakeDelegate<t_DiffDelegate>(
                std::function<void(UnityW<GlobalNamespace::StandardLevelDetailViewController>)>([this](UnityW<GlobalNamespace::StandardLevelDetailViewController> p_Changed) -> void {
                    OnDifficultyChanged(p_Changed);
                }));
            if (m_DifficultyDelegate)
                l_Controller->add_didChangeDifficultyBeatmapEvent(m_DifficultyDelegate.Ptr());

            using t_ContentDelegate = System::Action_2<UnityW<GlobalNamespace::StandardLevelDetailViewController>,
                GlobalNamespace::StandardLevelDetailViewController::ContentType>*;
            m_ContentDelegate = custom_types::MakeDelegate<t_ContentDelegate>(
                std::function<void(UnityW<GlobalNamespace::StandardLevelDetailViewController>, GlobalNamespace::StandardLevelDetailViewController::ContentType)>(
                    [this](UnityW<GlobalNamespace::StandardLevelDetailViewController> p_Changed, GlobalNamespace::StandardLevelDetailViewController::ContentType p_ContentType) -> void {
                        OnContentChanged(p_Changed, p_ContentType);
                    }));
            if (m_ContentDelegate)
                l_Controller->add_didChangeContentEvent(m_ContentDelegate.Ptr());
        }

        // Detail view / stats panel / action button
        GlobalNamespace::StandardLevelDetailView* l_DetailView = nullptr;
        if (m_Controller)
            l_DetailView = m_Controller->_standardLevelDetailView.unsafePtr();
        if (!l_DetailView)
        {
            auto l_Views = UnityEngine::Resources::FindObjectsOfTypeAll<GlobalNamespace::StandardLevelDetailView*>();
            l_DetailView = l_Views ? l_Views->FirstOrDefault([](GlobalNamespace::StandardLevelDetailView* p_Item) -> bool {
                return p_Item && p_Item->_levelParamsPanel && p_Item->get_actionButton();
            }) : nullptr;
        }

        if (l_DetailView)
        {
            m_DetailView = l_DetailView;

            auto* l_Panel = l_DetailView->_levelParamsPanel.unsafePtr();
            if (l_Panel && l_Panel != m_StatsPanel.Ptr(false))
            {
                m_StatsPanel = l_Panel;
                if (m_StatsView)
                {
                    auto* l_RT = m_StatsView->RTransform().Ptr();
                    if (l_RT)
                        UnityEngine::Object::Destroy(l_RT->get_gameObject());
                    m_StatsView = nullptr;
                    m_GuildIcon = nullptr;
                    m_CategoryIcon = nullptr;
                    m_WhiteMarkImage = nullptr;
                    m_MapLevel = nullptr;
                    m_MapCategories = nullptr;
                }
                BuildStatsUI(l_Panel->get_transform());
            }

            auto* l_ActionButton = l_DetailView->get_actionButton().unsafePtr();
            if (l_ActionButton && l_ActionButton != m_ActionButton.Ptr(false))
            {
                m_ActionButton = l_ActionButton;
                m_ActionButtonBaseImages.clear();
                m_ActionButtonRedImages.clear();

                auto l_Images = l_ActionButton->get_gameObject()->GetComponentsInChildren<HMUI::ImageView*>(false);
                for (auto* l_BaseImage : l_Images)
                {
                    if (!l_BaseImage)
                        continue;

                    auto l_BaseGO = l_BaseImage->get_gameObject();
                    const std::string l_BaseName = l_BaseGO ? std::string(l_BaseGO->get_name()) : std::string();
                    if (l_BaseName != "BG" && l_BaseName != "Border")
                        continue;

                    auto* l_NewGO = UnityEngine::GameObject::Instantiate(l_BaseGO.unsafePtr(), l_BaseImage->get_transform()->get_parent(), false);
                    if (!l_NewGO)
                        continue;

                    auto* l_NewImage = l_NewGO->GetComponent<HMUI::ImageView*>();
                    l_NewGO->set_name(std::u16string(l_BaseGO->get_name()) + u"_red");
                    if (l_NewImage)
                    {
                        l_NewImage->set_color(Col(1.0f, 1.0f, 1.0f, 1.0f));
                        l_NewImage->set_color0(Col(1.0f, 0.0f, 0.0f, 1.0f));
                        l_NewImage->set_color1(Col(1.0f, 0.3f, 0.0f, 1.0f));
                        l_NewGO->SetActive(false);
                        l_NewGO->get_transform()->SetSiblingIndex(l_BaseGO->get_transform()->GetSiblingIndex() + 1);
                    }

                    m_ActionButtonBaseImages.push_back(l_BaseImage);
                    m_ActionButtonRedImages.push_back(l_NewImage);
                }

                UpdateEligibility(m_ModifiersPanel ? m_ModifiersPanel->get_gameplayModifiers() : nullptr);
            }
        }

        // Gameplay modifiers panel
        EnsureModifiersPanel();

        if (m_Controller)
            UpdateSelectionCurrent();
    }

    void RankedMapManager::SetStatsActive(bool p_Active)
    {
        if (m_StatsView)
            m_StatsView->SetActive(p_Active);
    }

    void RankedMapManager::RemoveCachedRankedMaps(int p_ContextId, const std::string& pHash)
    {
        m_Cache.erase("ranked-maps:" + std::to_string(p_ContextId) + ":" + pHash);
    }

    void RankedMapManager::OnRuntimeStateChanged(const RuntimeState& p_State)
    {
        auto l_Previous = m_Snapshot;
        m_Snapshot = p_State.kind == EStateKind::Ready ? p_State.snapshot : nullptr;

        if (l_Previous && m_Snapshot
            && l_Previous->PlayerId() == m_Snapshot->PlayerId()
            && l_Previous->CurrentGuild().id == m_Snapshot->CurrentGuild().id
            && l_Previous->currentContextId == m_Snapshot->currentContextId)
        {
            return;
        }

        UpdateSelectionCurrent();
    }

    void RankedMapManager::OnDifficultyChanged(UnityW<GlobalNamespace::StandardLevelDetailViewController> p_Controller)
    {
        auto* l_Controller = p_Controller.unsafePtr();
        TryGuarded("RankedMap.OnDifficultyChanged", [this, l_Controller]() -> void {
            if (!l_Controller)
                return;
            UpdateSelection(l_Controller->get_beatmapKey(), l_Controller->get_beatmapLevel());
        });
    }

    void RankedMapManager::OnContentChanged(UnityW<GlobalNamespace::StandardLevelDetailViewController> p_Controller,
        GlobalNamespace::StandardLevelDetailViewController::ContentType p_ContentType)
    {
        auto* l_Controller = p_Controller.unsafePtr();
        TryGuarded("RankedMap.OnContentChanged", [this, l_Controller, p_ContentType]() -> void {
            if (p_ContentType.value__ != GlobalNamespace::StandardLevelDetailViewController::ContentType::OwnedAndReady.value__)
                return;
            if (!l_Controller)
                return;
            UpdateSelection(l_Controller->get_beatmapKey(), l_Controller->get_beatmapLevel());
        });
    }

    void RankedMapManager::OnModifiersChanged()
    {
        TryGuarded("RankedMap.OnModifiersChanged", [this]() -> void {
            UpdateEligibility(m_ModifiersPanel ? m_ModifiersPanel->get_gameplayModifiers() : nullptr);
        });
    }

    void RankedMapManager::OnLevelEnded(const CP_SDK_BS::Game::LevelCompletionData::Ptr& p_Data)
    {
        if (!p_Data || !p_Data->Results)
            return;

        auto* l_Results = p_Data->Results.Ptr();
        if (!l_Results)
            return;

        if (l_Results->levelEndStateType.value__ != GlobalNamespace::LevelCompletionResults::LevelEndStateType::Cleared.value__)
            return;

        LogI("Refreshing ranked map data after level completion...");
        CP_SDK::Unity::MTCoroutineStarter::Start(custom_types::Helpers::CoroutineHelper::New(CoRefreshAfterDelay()));
    }

    void RankedMapManager::UpdateSelectionCurrent()
    {
        if (m_Controller)
        {
            UpdateSelection(m_Controller->get_beatmapKey(), m_Controller->get_beatmapLevel());
            return;
        }

        GlobalNamespace::BeatmapKey l_EmptyKey{};
        UpdateSelection(l_EmptyKey, nullptr);
    }

    void RankedMapManager::UpdateSelection(GlobalNamespace::BeatmapKey p_BeatmapKey, GlobalNamespace::BeatmapLevel* p_Beatmap)
    {
        UpdateSelectionVersioned(p_BeatmapKey, p_Beatmap, ++m_SelectionVersion);
    }

    void RankedMapManager::UpdateSelectionVersioned(GlobalNamespace::BeatmapKey p_BeatmapKey, GlobalNamespace::BeatmapLevel* p_Beatmap, int p_Version)
    {
        auto l_Snapshot = m_Snapshot;

        std::string l_Hash;
        const bool l_HasHash = TryGetSongHash(p_Beatmap, l_Hash);

        if (!l_Snapshot || !p_Beatmap || !l_HasHash)
        {
            if (p_Version == m_SelectionVersion)
            {
                SelectionEvent l_Event;
                l_Event.beatmapKey = p_BeatmapKey;
                l_Event.hasHash = l_HasHash;
                l_Event.hash = l_Hash;
                l_Event.hasRankedMap = false;
                l_Event.snapshot = l_Snapshot;
                PublishSelection(l_Event);
            }
            return;
        }

        std::string l_Mode;
        if (auto* l_Characteristic = p_BeatmapKey.beatmapCharacteristic.unsafePtr())
            l_Mode = std::string(l_Characteristic->get_serializedName());
        const std::string l_Difficulty = DifficultyName(p_BeatmapKey.difficulty);

        const int l_ContextId = l_Snapshot->currentContextId;
        const int l_PlayerId = l_Snapshot->PlayerId();

        FetchRankedMaps(l_ContextId, l_PlayerId, l_Hash,
            [this, p_Version, l_Snapshot, p_BeatmapKey, l_Hash, l_Mode, l_Difficulty](bool p_Ok, std::vector<RankedMapWithScores> p_Maps) -> void {
                if (p_Version != m_SelectionVersion || l_Snapshot != m_Snapshot)
                    return;

                SelectionEvent l_Event;
                l_Event.beatmapKey = p_BeatmapKey;
                l_Event.hasHash = true;
                l_Event.hash = l_Hash;
                l_Event.snapshot = l_Snapshot;
                l_Event.hasRankedMap = false;

                if (p_Ok)
                {
                    const std::string l_ModeLower = ToLowerAscii(l_Mode);
                    const std::string l_DiffLower = ToLowerAscii(l_Difficulty);
                    for (const auto& l_Map : p_Maps)
                    {
                        bool l_Matches = false;
                        for (const auto& l_Version : l_Map.rankedMap.versions)
                        {
                            if (ToLowerAscii(l_Version.gameMode) == l_ModeLower && ToLowerAscii(l_Version.difficulty) == l_DiffLower)
                            {
                                l_Matches = true;
                                break;
                            }
                        }
                        if (l_Matches)
                        {
                            l_Event.hasRankedMap = true;
                            l_Event.rankedMapWithScores = l_Map;
                            break;
                        }
                    }
                }

                PublishSelection(l_Event);
            });
    }

    void RankedMapManager::FetchRankedMaps(int p_ContextId, int p_PlayerId, const std::string& pHash,
        std::function<void(bool, std::vector<RankedMapWithScores>)> p_Callback)
    {
        const std::string l_Key = "ranked-maps:" + std::to_string(p_ContextId) + ":" + pHash;
        const auto l_Now = std::chrono::steady_clock::now();

        auto l_It = m_Cache.find(l_Key);
        if (l_It != m_Cache.end() && l_It->second.expiresAt > l_Now)
        {
            auto l_Maps = l_It->second.maps;
            if (p_Callback)
                p_Callback(true, std::move(l_Maps));
            return;
        }

        ApiGetRankedMapsWithScores(p_ContextId, p_PlayerId, pHash,
            [this, l_Key, p_Callback = std::move(p_Callback)](bool p_Ok, int, const std::string& p_Error, std::vector<RankedMapWithScores> p_Maps) -> void {
                if (!p_Ok)
                {
                    LogE(p_Error);
                    if (p_Callback)
                        p_Callback(false, {});
                    return;
                }

                CacheEntry l_Entry;
                l_Entry.maps = p_Maps;
                l_Entry.expiresAt = std::chrono::steady_clock::now() + std::chrono::minutes(15);
                m_Cache[l_Key] = l_Entry;

                if (p_Callback)
                    p_Callback(true, std::move(p_Maps));
            });
    }

    void RankedMapManager::PublishSelection(const SelectionEvent& p_Event)
    {
        m_CurrentSelection = p_Event;
        m_HasCurrentSelection = true;
        OnMapSelected(p_Event);
    }

    bool RankedMapManager::IsCurrentSelectedRankedMap(const GlobalNamespace::BeatmapKey& p_BeatmapKey, const std::string& pHash) const
    {
        if (!m_HasCurrentSelection || !m_CurrentSelection.hasRankedMap || !m_CurrentSelection.hasHash)
            return false;
        if (!BeatmapKeyEquals(m_CurrentSelection.beatmapKey, p_BeatmapKey))
            return false;
        return m_CurrentSelection.hash == pHash;
    }

    void RankedMapManager::RefreshAfterCurrentRankedMapPass()
    {
        if (!m_Controller)
            return;

        auto* l_Beatmap = m_Controller->get_beatmapLevel();
        if (!l_Beatmap)
            return;

        const auto l_BeatmapKey = m_Controller->get_beatmapKey();
        std::string l_Hash;
        if (!TryGetSongHash(l_Beatmap, l_Hash))
        {
            LogW("Failed to create song hash for current map, cannot refresh after map pass.");
            return;
        }

        if (!IsCurrentSelectedRankedMap(l_BeatmapKey, l_Hash))
            return;

        auto l_Snapshot = m_Snapshot;
        if (!l_Snapshot)
            return;

        RemoveCachedRankedMaps(l_Snapshot->currentContextId, l_Hash);

        const auto l_KeyCopy = l_BeatmapKey;
        GuildSaberManager::Instance().RefreshCurrentMemberStatsAsync([this, l_KeyCopy, l_Beatmap](bool) -> void {
            UpdateSelection(l_KeyCopy, l_Beatmap);
        });
    }

    void RankedMapManager::OnMapSelected(const SelectionEvent& p_Event)
    {
        const int l_Version = ++m_RenderVersion;

        if (!g_Config.rankedMapStatsEnabled || !p_Event.hasRankedMap || !p_Event.snapshot)
        {
            if (m_StatsView)
                m_StatsView->SetActive(false);
        }
        else
        {
            UpdateStatsUI(p_Event.rankedMapWithScores, p_Event.snapshot, l_Version);
        }

        UpdateEligibility(m_ModifiersPanel ? m_ModifiersPanel->get_gameplayModifiers() : nullptr);
    }

    void RankedMapManager::BuildStatsUI(UnityEngine::Transform* p_Parent)
    {
        Resources::Instance().EnsureLoaded();

        m_StatsView = XUIVLayout::Make(u"MapRankedStats", {});
        m_StatsView->OnReady([this](CVLayout* element) -> void {
            auto l_GuildIcon = XUIImage::Make();
            l_GuildIcon->Bind(&m_GuildIcon)->SetActive(false)->SetHeight(6.0f)->SetWidth(6.0f);
            auto l_MapLevel = XUIText::Make(u"");
            l_MapLevel->Bind(&m_MapLevel)->SetFontSize(5.0f)->SetAlpha(0.55f);
            auto l_Row1 = XUIHLayout::Make({ l_GuildIcon, l_MapLevel });
            l_Row1->SetSpacing(2.0f)->BuildUI(element->get_transform());

            auto l_MapCategories = XUIText::Make(u"");
            l_MapCategories->Bind(&m_MapCategories)->SetFontSize(4.0f)->SetAlpha(0.55f)->SetActive(false);
            auto l_CategoryIcon = XUIImage::Make();
            l_CategoryIcon->Bind(&m_CategoryIcon)->SetActive(false)->SetHeight(8.0f)->SetWidth(8.0f);
            auto l_Row2 = XUIHLayout::Make({ l_MapCategories, l_CategoryIcon });
            l_Row2->BuildUI(element->get_transform());

            m_WhiteMarkImage = XUIImage::Make(Resources::Instance().CheckMarkSprite());
            m_WhiteMarkImage->Bind(&m_WhiteMarkImage)->SetWidth(3.0f)->SetHeight(3.0f)->SetActive(false);
            m_WhiteMarkImage->OnReady([](CImage* i) -> void {
                i->LElement().Ptr()->set_ignoreLayout(true);
            });
            m_WhiteMarkImage->BuildUI(element->get_transform());

            element->SetSpacing(2.0f);
            element->VLayoutGroup().Ptr()->set_childAlignment(TextAnchor::MiddleCenter);
            element->CSizeFitter().Ptr()->set_horizontalFit(UnityEngine::UI::ContentSizeFitter::FitMode::PreferredSize);
            element->CSizeFitter().Ptr()->set_verticalFit(UnityEngine::UI::ContentSizeFitter::FitMode::MinSize);
            if (auto* l_RT = element->RTransform().Ptr())
                l_RT->set_offsetMin(UnityEngine::Vector2(80.0f, -5.0f));
        });
        m_StatsView->BuildUI(p_Parent);
    }

    void RankedMapManager::UpdateStatsUI(const RankedMapWithScores& p_MapWithScores, const std::shared_ptr<Snapshot>& p_Snapshot, int p_Version)
    {
        const RankedMapInfo l_RankedMap = p_MapWithScores.rankedMap;
        const std::vector<std::string> l_ScoreTypes = p_MapWithScores.scoreTypes;
        const int l_GuildId = p_Snapshot->CurrentGuild().id;

        GetOrFetchGuildIcon(l_GuildId, [this, p_Version, l_RankedMap, l_ScoreTypes, p_Snapshot](UnityEngine::Texture2D* p_GuildTexture) -> void {
            if (p_Version != m_RenderVersion)
                return;
            if (!m_StatsView)
                return;

            if (l_RankedMap.categoryIds.empty())
            {
                if (m_CategoryIcon)   m_CategoryIcon->SetActive(false);
                if (m_MapCategories)  m_MapCategories->SetActive(false);
                FinishStatsUI(l_RankedMap, l_ScoreTypes, p_GuildTexture);
                return;
            }

            std::vector<Category> l_Categories;
            for (const auto& l_Category : p_Snapshot->CurrentGuild().categories)
            {
                if (std::find(l_RankedMap.categoryIds.begin(), l_RankedMap.categoryIds.end(), l_Category.id) != l_RankedMap.categoryIds.end())
                    l_Categories.push_back(l_Category);
            }

            if (l_Categories.size() == 1)
            {
                const int l_CategoryId = l_Categories[0].id;
                GetOrFetchCategoryIcon(l_CategoryId, [this, p_Version, l_RankedMap, l_ScoreTypes, p_GuildTexture, l_Categories](UnityEngine::Texture2D* p_CategoryTexture) -> void {
                    if (p_Version != m_RenderVersion)
                        return;
                    if (!m_StatsView)
                        return;

                    bool l_HasCategoryIcon = false;
                    if (p_CategoryTexture)
                    {
                        if (m_CategoryIcon)
                            m_CategoryIcon->SetSprite(GetSpriteForTexture(p_CategoryTexture));
                        l_HasCategoryIcon = true;
                    }

                    if (!l_HasCategoryIcon)
                    {
                        std::string l_CategoryNames;
                        for (size_t l_I = 0; l_I < l_Categories.size(); ++l_I)
                        {
                            if (l_I > 0)
                                l_CategoryNames += "\n";
                            l_CategoryNames += l_Categories[l_I].name;
                        }
                        if (m_MapCategories)
                        {
                            m_MapCategories->SetText(U(l_CategoryNames));
                            m_MapCategories->SetActive(!l_CategoryNames.empty());
                        }
                        if (m_CategoryIcon)
                            m_CategoryIcon->SetActive(false);
                    }
                    else
                    {
                        if (m_MapCategories) m_MapCategories->SetActive(false);
                        if (m_CategoryIcon)  m_CategoryIcon->SetActive(true);
                    }

                    FinishStatsUI(l_RankedMap, l_ScoreTypes, p_GuildTexture);
                });
                return;
            }

            std::string l_CategoryNames;
            for (size_t l_I = 0; l_I < l_Categories.size(); ++l_I)
            {
                if (l_I > 0)
                    l_CategoryNames += "\n";
                l_CategoryNames += l_Categories[l_I].name;
            }
            if (m_MapCategories)
            {
                m_MapCategories->SetText(U(l_CategoryNames));
                m_MapCategories->SetActive(!l_CategoryNames.empty());
            }
            if (m_CategoryIcon)
                m_CategoryIcon->SetActive(false);

            FinishStatsUI(l_RankedMap, l_ScoreTypes, p_GuildTexture);
        });
    }

    void RankedMapManager::FinishStatsUI(const RankedMapInfo& p_RankedMap, const std::vector<std::string>& p_ScoreTypes, UnityEngine::Texture2D* p_GuildTexture)
    {
        if (!m_StatsView)
            return;

        auto* l_GuildTexture = p_GuildTexture ? p_GuildTexture : Resources::Instance().WhiteLogo();
        if (m_MapLevel)
            m_MapLevel->SetText(U(std::to_string(static_cast<int>(p_RankedMap.diffStar))));
        if (m_GuildIcon)
        {
            m_GuildIcon->SetSprite(GetSpriteForTexture(l_GuildTexture));
            m_GuildIcon->SetActive(true);
        }

        bool l_IsGivingPoint = false;
        bool l_IsRefused = false;
        bool l_IsPending = false;
        bool l_IsConfirmed = false;
        bool l_IsDenied = false;
        for (const auto& l_Type : p_ScoreTypes)
        {
            if (l_Type == "Valid" || l_Type == "Accepted")
                l_IsGivingPoint = true;
            if (l_Type == "Refused")
                l_IsRefused = true;
            if (l_Type == "Pending")
                l_IsPending = true;
            if (l_Type == "Accepted")
                l_IsConfirmed = true;
            if (l_Type == "Invalid")
                l_IsDenied = true;
        }

        if (m_WhiteMarkImage)
            m_WhiteMarkImage->SetActive(l_IsGivingPoint || l_IsRefused || l_IsPending || l_IsDenied);

        auto& l_Resources = Resources::Instance();
        UnityEngine::Sprite* l_Sprite = nullptr;
        if (l_IsGivingPoint && !l_IsRefused && !l_IsDenied && !l_IsPending && !l_IsConfirmed)
            l_Sprite = l_Resources.CheckMarkSprite();
        else if (!l_IsGivingPoint && !l_IsRefused && l_IsDenied && !l_IsPending && !l_IsConfirmed)
            l_Sprite = l_Resources.DenyMarkSprite();
        else if (!l_IsGivingPoint && !l_IsRefused && !l_IsDenied && l_IsPending && !l_IsConfirmed)
            l_Sprite = l_Resources.QuestionMarkSprite();
        else if (l_IsGivingPoint && !l_IsRefused && !l_IsDenied && !l_IsPending && l_IsConfirmed)
            l_Sprite = l_Resources.CheckShieldSprite();
        else if (!l_IsGivingPoint && l_IsRefused && !l_IsDenied && !l_IsPending && !l_IsConfirmed)
            l_Sprite = l_Resources.DenyShieldSprite();

        if (!l_Sprite)
        {
            if (m_WhiteMarkImage)
                m_WhiteMarkImage->SetActive(false);
            m_StatsView->SetActive(true);
            return;
        }

        if (m_WhiteMarkImage)
            m_WhiteMarkImage->SetSprite(l_Sprite);
        m_StatsView->SetActive(true);
    }

    void RankedMapManager::EnsureModifiersPanel()
    {
        auto l_Panels = UnityEngine::Resources::FindObjectsOfTypeAll<GlobalNamespace::GameplayModifiersPanelController*>();
        if (!l_Panels)
            return;

        auto* l_ModsPanel = l_Panels->FirstOrDefault([](GlobalNamespace::GameplayModifiersPanelController* p_Item) -> bool {
            if (!p_Item || !p_Item->get_gameObject())
                return false;
            return p_Item->get_gameObject()->get_activeInHierarchy() && p_Item->get_gameplayModifiers() != nullptr;
        });
        if (!l_ModsPanel)
        {
            l_ModsPanel = l_Panels->FirstOrDefault([](GlobalNamespace::GameplayModifiersPanelController* p_Item) -> bool {
                return p_Item != nullptr;
            });
        }
        if (!l_ModsPanel || l_ModsPanel == m_ModifiersPanel.Ptr(false))
            return;

        if (auto* l_OldPanel = m_ModifiersPanel.Ptr(false); l_OldPanel && m_ModifiersDelegate)
            l_OldPanel->remove_didChangeGameplayModifiersEvent(m_ModifiersDelegate.Ptr());

        m_ModifiersPanel = l_ModsPanel;
        if (!m_ModifiersDelegate)
        {
            m_ModifiersDelegate = custom_types::MakeDelegate<System::Action*>(std::function<void()>([this]() -> void {
                OnModifiersChanged();
            }));
        }
        if (m_ModifiersDelegate)
            l_ModsPanel->add_didChangeGameplayModifiersEvent(m_ModifiersDelegate.Ptr());
    }

    void RankedMapManager::UpdateEligibility(GlobalNamespace::GameplayModifiers* p_Modifiers)
    {
        EnsureModifiersPanel();
        if (m_ModifiersPanel && m_ModifiersPanel.Ptr(false) != nullptr)
            p_Modifiers = m_ModifiersPanel->get_gameplayModifiers();

        const uint32_t l_Modifiers = ToEModifier(p_Modifiers);
        const bool l_IsInteractable = m_ActionButton ? m_ActionButton->IsInteractable() : false;

        const RankedMapInfo* l_RankedMap = (m_HasCurrentSelection && m_CurrentSelection.hasRankedMap)
            ? &m_CurrentSelection.rankedMapWithScores.rankedMap : nullptr;

        const bool l_IsEligible = !l_RankedMap
            || (((l_Modifiers & l_RankedMap->prohibitedModifiers) == 0)
                && ((l_Modifiers & l_RankedMap->mandatoryModifiers) == l_RankedMap->mandatoryModifiers));

        for (auto& l_Image : m_ActionButtonBaseImages)
        {
            if (l_Image)
                l_Image->get_gameObject()->SetActive(l_IsEligible && l_IsInteractable);
        }
        for (auto& l_Image : m_ActionButtonRedImages)
        {
            if (l_Image)
                l_Image->get_gameObject()->SetActive(!l_IsEligible && l_IsInteractable);
        }
    }

}
