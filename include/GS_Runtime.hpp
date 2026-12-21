#pragma once

#include "GS_Utils.hpp"
#include "GS_Api.hpp"
#include "GS_Config.hpp"

#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace GS {

    ////////////////////////////////////////////////////////////////////////////
    // Snapshot / runtime state
    ////////////////////////////////////////////////////////////////////////////

    struct Snapshot
    {
        PlayerExtended                playerExtended;
        std::vector<GuildExtended>    availableGuilds;
        int                           currentGuildIndex = 0;
        int                           currentContextId = -1;
        std::vector<MemberLevelStat>  levelStats;
        MemberContextStat             contextStats;

        const GuildExtended& CurrentGuild() const { return availableGuilds[currentGuildIndex]; }
        int PlayerId() const { return playerExtended.player.id; }
    };

    enum class EStateKind
    {
        Loading,
        AccountRequired,
        NoGuilds,
        Ready,
        Failed,
    };

    struct RuntimeState
    {
        EStateKind                  kind = EStateKind::Loading;
        uint64_t                    beatLeaderId = 0;
        std::string                 message;
        bool                        canRetry = true;
        std::shared_ptr<Snapshot>   snapshot;
    };

    ////////////////////////////////////////////////////////////////////////////
    // Player card DTOs (computed from a Snapshot)
    ////////////////////////////////////////////////////////////////////////////

    struct PlayerCardPoint
    {
        std::string        text;
        UnityEngine::Color color;
    };

    struct PlayerCardCategoryLevel
    {
        std::string        categoryName;
        std::string        levelName;
        uint32_t           levelOrder = 0;
        UnityEngine::Color color;
    };

    struct PlayerCardPalette
    {
        bool                isGradient = false;
        UnityEngine::Color  accent;
        UnityEngine::Color  color;
        UnityEngine::Color  color0;
        UnityEngine::Color  color1;
    };

    struct PlayerCardProgress
    {
        double                                  averageCategoryLevel = 0.0;
        UnityEngine::Color                      averageCategoryLevelColor;
        double                                  equilibrium = 100.0;
        std::vector<PlayerCardCategoryLevel>    categories;
    };

    struct PlayerCardTrophies
    {
        int plastic = 0;
        int silver = 0;
        int gold = 0;
        int diamond = 0;
        int ruby = 0;
    };

    struct PlayerCardReady
    {
        std::string                     playerName;
        std::string                     levelName;
        std::string                     passes;
        std::vector<PlayerCardPoint>    points;
        PlayerCardTrophies              trophies;
        PlayerCardProgress              progress;
        PlayerCardPalette               palette;
        bool                            showProgress = false;
    };

    struct PlayerCardGuild
    {
        int         id = 0;
        std::string name;
    };

    struct PlayerCardContext
    {
        int         id = 0;
        std::string name;
    };

    struct PlayerCardActionData
    {
        std::vector<PlayerCardGuild>   guilds;
        std::vector<PlayerCardContext> contexts;
        int                            currentContextId = -1;
    };

    bool              CanCustomize(const Snapshot& p_Snapshot);
    PlayerCardReady   BuildPlayerCardReady(const Snapshot& p_Snapshot, const PlayerCardConfigCfg& p_Config);
    PlayerCardActionData BuildPlayerCardActionData(const Snapshot& p_Snapshot);

    ////////////////////////////////////////////////////////////////////////////
    // GuildSaberManager
    ////////////////////////////////////////////////////////////////////////////

    class GuildSaberManager
    {
        public:
            static GuildSaberManager& Instance();

            void ReInitializeAsync();
            void PollIdentity();
            void SelectGuildAsync(int p_GuildId, int p_ContextId);
            void SelectGuildByIndex(int p_GuildIndex);
            void RefreshCurrentMemberStatsAsync(std::function<void(bool)> p_Callback = nullptr);

            const RuntimeState& State() const { return m_State; }
            std::shared_ptr<Snapshot> ReadySnapshot() const { return m_State.kind == EStateKind::Ready ? m_State.snapshot : nullptr; }

            void AddListener(std::function<void(const RuntimeState&)> p_Listener);

        private:
            void RunTransition(std::function<void(uint64_t)> p_Transition);
            void LoadInitialState(uint64_t p_Gen);
            void LoadGuildContextSelection(uint64_t p_Gen, int p_GuildId, int p_ContextId);
            void FetchMemberStats(int p_PlayerId, int p_ContextId,
                std::function<void(bool, const std::string&, std::vector<MemberLevelStat>, MemberContextStat)> p_Callback);
            void Publish(const RuntimeState& p_State);

            uint64_t                                    m_Generation = 0;
            bool                                        m_WaitingForIdentity = false;
            int                                         m_IdentityRetries = 0;
            std::chrono::steady_clock::time_point       m_NextIdentityPoll{};
            RuntimeState                                m_State;
            std::shared_ptr<PlayerExtended>             m_PlayerExtended;
            std::vector<GuildExtended>                  m_AvailableGuilds;
            std::vector<std::function<void(const RuntimeState&)>> m_Listeners;
    };

}
