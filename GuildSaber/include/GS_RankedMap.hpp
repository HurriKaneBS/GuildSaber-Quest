#pragma once

#include "GS_PlayerCard.hpp"

#include <CP_SDK/XUI/XUI.hpp>
#include <CP_SDK/Utils/MonoPtr.hpp>
#include <CP_SDK_BS/Game/LevelCompletionData.hpp>

#include <GlobalNamespace/BeatmapKey.hpp>
#include <GlobalNamespace/BeatmapLevel.hpp>
#include <GlobalNamespace/GameplayModifiers.hpp>
#include <GlobalNamespace/GameplayModifiersPanelController.hpp>
#include <GlobalNamespace/LevelParamsPanel.hpp>
#include <GlobalNamespace/StandardLevelDetailView.hpp>
#include <GlobalNamespace/StandardLevelDetailViewController.hpp>
#include <HMUI/ImageView.hpp>
#include <System/Action.hpp>
#include <System/Action_1.hpp>
#include <System/Action_2.hpp>
#include <UnityEngine/UI/Button.hpp>

#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace GS {

    // PCVR RankedMapStats.SetActive entry point (used by the settings view)
    class RankedMapStats
    {
        public:
            static void SetActive(bool p_Active);
    };

    class RankedMapManager
    {
        public:
            static RankedMapManager& Instance();

            void Initialize();
            void BindSceneObjects();
            void SetStatsActive(bool p_Active);
            void RemoveCachedRankedMaps(int p_ContextId, const std::string& pHash);
            void RefreshAfterCurrentRankedMapPass();

        private:
            struct SelectionEvent
            {
                GlobalNamespace::BeatmapKey             beatmapKey;
                bool                                    hasHash = false;
                std::string                             hash;
                bool                                    hasRankedMap = false;
                RankedMapWithScores                     rankedMapWithScores;
                std::shared_ptr<Snapshot>               snapshot;
            };

            struct CacheEntry
            {
                std::vector<RankedMapWithScores>                    maps;
                std::chrono::steady_clock::time_point               expiresAt;
            };

            void OnRuntimeStateChanged(const RuntimeState& p_State);
            void OnDifficultyChanged(UnityW<GlobalNamespace::StandardLevelDetailViewController> p_Controller);
            void OnContentChanged(UnityW<GlobalNamespace::StandardLevelDetailViewController> p_Controller,
                GlobalNamespace::StandardLevelDetailViewController::ContentType p_ContentType);
            void OnModifiersChanged();
            void OnLevelEnded(const CP_SDK_BS::Game::LevelCompletionData::Ptr& p_Data);

            void UpdateSelectionCurrent();
            void UpdateSelection(GlobalNamespace::BeatmapKey p_BeatmapKey, GlobalNamespace::BeatmapLevel* p_Beatmap);
            void UpdateSelectionVersioned(GlobalNamespace::BeatmapKey p_BeatmapKey, GlobalNamespace::BeatmapLevel* p_Beatmap, int p_Version);
            void FetchRankedMaps(int p_ContextId, int p_PlayerId, const std::string& pHash,
                std::function<void(bool, std::vector<RankedMapWithScores>)> p_Callback);
            void PublishSelection(const SelectionEvent& p_Event);
            void OnMapSelected(const SelectionEvent& p_Event);
            bool IsCurrentSelectedRankedMap(const GlobalNamespace::BeatmapKey& p_BeatmapKey, const std::string& pHash) const;

            void BuildStatsUI(UnityEngine::Transform* p_Parent);
            void UpdateStatsUI(const RankedMapWithScores& p_MapWithScores, const std::shared_ptr<Snapshot>& p_Snapshot, int p_Version);
            void FinishStatsUI(const RankedMapInfo& p_RankedMap, const std::vector<std::string>& p_ScoreTypes, UnityEngine::Texture2D* p_GuildTexture);
            void UpdateEligibility(GlobalNamespace::GameplayModifiers* p_Modifiers);
            void EnsureModifiersPanel();

            bool                                        m_Initialized = false;
            int                                         m_SelectionVersion = 0;
            std::shared_ptr<Snapshot>                   m_Snapshot;
            bool                                        m_HasCurrentSelection = false;
            SelectionEvent                              m_CurrentSelection;
            std::map<std::string, CacheEntry>           m_Cache;

            CP_SDK::Utils::MonoPtr<GlobalNamespace::StandardLevelDetailViewController>                                                                   m_Controller;
            CP_SDK::Utils::MonoPtr<System::Action_1<UnityW<GlobalNamespace::StandardLevelDetailViewController>>>                                         m_DifficultyDelegate;
            CP_SDK::Utils::MonoPtr<System::Action_2<UnityW<GlobalNamespace::StandardLevelDetailViewController>, GlobalNamespace::StandardLevelDetailViewController::ContentType>> m_ContentDelegate;
            CP_SDK::Utils::MonoPtr<GlobalNamespace::GameplayModifiersPanelController>                                                                    m_ModifiersPanel;
            CP_SDK::Utils::MonoPtr<System::Action>                                                                                                        m_ModifiersDelegate;
            CP_SDK::Utils::MonoPtr<GlobalNamespace::StandardLevelDetailView>                                                                             m_DetailView;

            // Ranked map stats UI
            std::shared_ptr<CP_SDK::XUI::XUIVLayout>    m_StatsView;
            std::shared_ptr<CP_SDK::XUI::XUIImage>      m_GuildIcon;
            std::shared_ptr<CP_SDK::XUI::XUIImage>      m_CategoryIcon;
            std::shared_ptr<CP_SDK::XUI::XUIImage>      m_WhiteMarkImage;
            std::shared_ptr<CP_SDK::XUI::XUIText>       m_MapLevel;
            std::shared_ptr<CP_SDK::XUI::XUIText>       m_MapCategories;
            CP_SDK::Utils::MonoPtr<GlobalNamespace::LevelParamsPanel> m_StatsPanel;
            int                                         m_RenderVersion = 0;

            // Play button requirements
            CP_SDK::Utils::MonoPtr<UnityEngine::UI::Button>                          m_ActionButton;
            std::vector<CP_SDK::Utils::MonoPtr<HMUI::ImageView>>                     m_ActionButtonBaseImages;
            std::vector<CP_SDK::Utils::MonoPtr<HMUI::ImageView>>                     m_ActionButtonRedImages;
    };

}
