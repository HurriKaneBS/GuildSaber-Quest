#include "GS_Runtime.hpp"

#include <CP_SDK_BS/Game/UserPlatform.hpp>
#include <conditional-dependencies/shared/main.hpp>

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <memory>

namespace GS {

    ////////////////////////////////////////////////////////////////////////////
    // Snapshot utilities
    ////////////////////////////////////////////////////////////////////////////

    static const LevelInfo* GetGlobalLevel(const std::vector<MemberLevelStat>& p_Stats)
    {
        const LevelInfo* l_Found = nullptr;
        for (const auto& l_Stat : p_Stats)
        {
            const auto& l_Level = l_Stat.level;
            if (l_Level.categoryId.has_value() || l_Stat.isLocked || l_Level.type != ELevelType::RankedMapList)
                continue;
            if (l_Stat.isCompleted)
                l_Found = &l_Level;
        }
        return l_Found;
    }

    static const LevelInfo* GetCategoryLevel(const std::vector<MemberLevelStat>& p_Stats, int p_CategoryId)
    {
        const LevelInfo* l_Found = nullptr;
        for (const auto& l_Stat : p_Stats)
        {
            const auto& l_Level = l_Stat.level;
            if (!l_Level.categoryId.has_value() || *l_Level.categoryId != p_CategoryId || l_Stat.isLocked || l_Level.type != ELevelType::RankedMapList)
                continue;
            if (l_Stat.isCompleted)
                l_Found = &l_Level;
        }
        return l_Found;
    }

    static PlayerCardTrophies CalculateTrophies(const std::vector<MemberLevelStat>& p_Stats)
    {
        PlayerCardTrophies l_Out;
        for (const auto& l_Stat : p_Stats)
        {
            if (!l_Stat.isCompleted)
                continue;

            double l_Percent = 0.0;
            if (l_Stat.level.type == ELevelType::RankedMapList && l_Stat.level.totalCount > 0 && l_Stat.passCount.has_value())
                l_Percent = static_cast<float>(*l_Stat.passCount) / static_cast<float>(l_Stat.level.totalCount);

            if (l_Percent == 0.0)
                continue;
            else if (l_Percent <= 0.25)
                l_Out.plastic++;
            else if (l_Percent <= 0.50)
                l_Out.silver++;
            else if (l_Percent <= 0.75)
                l_Out.gold++;
            else if (l_Percent < 1.0)
                l_Out.diamond++;
            else
                l_Out.ruby++;
        }
        return l_Out;
    }

    static double CalculateSkillEquilibrium(const std::vector<MemberLevelStat>& p_Stats, const std::vector<Category>& p_Categories)
    {
        std::vector<double> l_Orders;
        for (const auto& l_Category : p_Categories)
        {
            const auto* l_Level = GetCategoryLevel(p_Stats, l_Category.id);
            l_Orders.push_back(static_cast<double>(l_Level ? l_Level->order : 0u));
        }

        double l_Average = 0.0;
        if (!l_Orders.empty())
        {
            double l_Sum = 0.0;
            for (double l_V : l_Orders)
                l_Sum += l_V;
            l_Average = l_Sum / static_cast<double>(l_Orders.size());
        }

        if (l_Orders.size() <= 1 || l_Average <= 0.0)
            return 100.0;

        double l_Sq = 0.0;
        for (double l_V : l_Orders)
        {
            const double l_Diff = l_V - l_Average;
            l_Sq += l_Diff * l_Diff;
        }
        const double l_StdDev = std::sqrt(l_Sq / static_cast<double>(l_Orders.size() - 1));
        return std::max(0.0, 100.0 - l_StdDev * 100.0 / l_Average);
    }

    static UnityEngine::Color GetAverageLevelColor(const std::vector<MemberLevelStat>& p_Stats, double p_Average)
    {
        std::vector<const LevelInfo*> l_Levels;
        for (const auto& l_Stat : p_Stats)
        {
            if (l_Stat.level.type == ELevelType::RankedMapList && !l_Stat.level.categoryId.has_value())
                l_Levels.push_back(&l_Stat.level);
        }
        std::stable_sort(l_Levels.begin(), l_Levels.end(), [](const LevelInfo* a, const LevelInfo* b) { return a->order < b->order; });

        const LevelInfo* l_Lower = nullptr;
        const LevelInfo* l_Upper = nullptr;
        for (const auto* l_Level : l_Levels)
        {
            if (static_cast<double>(l_Level->order) <= p_Average)
                l_Lower = l_Level;
        }
        for (const auto* l_Level : l_Levels)
        {
            if (static_cast<double>(l_Level->order) >= p_Average)
            {
                l_Upper = l_Level;
                break;
            }
        }

        if (!l_Lower)
            return FromArgb(l_Upper ? l_Upper->color : 0xFFFFFF);
        if (!l_Upper || l_Lower->order == l_Upper->order)
            return FromArgb(l_Lower->color);

        const float l_Blend = static_cast<float>((p_Average - static_cast<double>(l_Lower->order)) / static_cast<double>(l_Upper->order - l_Lower->order));
        return UnityEngine::Color::Lerp(FromArgb(l_Lower->color), FromArgb(l_Upper->color), l_Blend);
    }

    bool CanCustomize(const Snapshot& p_Snapshot)
    {
        const uint64_t l_BlId = p_Snapshot.playerExtended.player.beatLeaderId;
        if (l_BlId == 76561198846350061ULL || l_BlId == 76561198126131670ULL)
            return true;

        constexpr uint32_t l_RequiredLevel = 30;
        const LevelInfo* l_LastCompleted = nullptr;
        for (const auto& l_Stat : p_Snapshot.levelStats)
        {
            if (l_Stat.level.categoryId.has_value() || l_Stat.isLocked)
                continue;
            if (l_Stat.isCompleted)
                l_LastCompleted = &l_Stat.level;
        }

        return l_LastCompleted && l_LastCompleted->order >= l_RequiredLevel;
    }

    PlayerCardReady BuildPlayerCardReady(const Snapshot& p_Snapshot, const PlayerCardConfigCfg& p_Config)
    {
        PlayerCardReady l_Ready;
        const bool l_CanCustomize = CanCustomize(p_Snapshot);

        const LevelInfo* l_GlobalLevel = GetGlobalLevel(p_Snapshot.levelStats);
        const UnityEngine::Color l_AutomaticColor = l_GlobalLevel ? FromArgb(l_GlobalLevel->color) : Col(1, 1, 1, 1);
        const auto& l_Colors = p_Config.colorSettings;

        if (l_CanCustomize && p_Config.colorMode == EPlayerCardColorMode::Solid)
        {
            l_Ready.palette.isGradient = false;
            l_Ready.palette.accent = l_Colors.mainCardColor;
            l_Ready.palette.color = l_Colors.mainCardColor;
            l_Ready.palette.color0 = l_Colors.mainCardColor;
            l_Ready.palette.color1 = l_Colors.mainCardColor;
        }
        else if (l_CanCustomize && p_Config.colorMode == EPlayerCardColorMode::Gradient)
        {
            l_Ready.palette.isGradient = true;
            l_Ready.palette.accent = l_Colors.mainCardColor;
            l_Ready.palette.color = Col(1, 1, 1, 1);
            l_Ready.palette.color0 = l_Colors.gradientColor0;
            l_Ready.palette.color1 = l_Colors.gradientColor1;
        }
        else
        {
            l_Ready.palette.isGradient = false;
            l_Ready.palette.accent = l_AutomaticColor;
            l_Ready.palette.color = l_AutomaticColor;
            l_Ready.palette.color0 = l_AutomaticColor;
            l_Ready.palette.color1 = l_AutomaticColor;
        }

        const PassCountWithRank* l_GlobalPasses = nullptr;
        for (const auto& l_Pass : p_Snapshot.contextStats.passCounts)
        {
            if (!l_Pass.categoryId.has_value())
            {
                l_GlobalPasses = &l_Pass;
                break;
            }
        }
        const int l_PassCount = l_GlobalPasses ? l_GlobalPasses->passCount : 0;
        const int l_PassRank = l_GlobalPasses ? l_GlobalPasses->rank : 0;

        const UnityEngine::Color l_PointColor = (l_CanCustomize && p_Config.colorMode != EPlayerCardColorMode::Automatic)
            ? l_Ready.palette.accent : Col(1, 1, 1, 1);

        const auto& l_Guild = p_Snapshot.CurrentGuild();
        for (const auto& l_Category : l_Guild.categories)
        {
            const LevelInfo* l_Level = GetCategoryLevel(p_Snapshot.levelStats, l_Category.id);
            PlayerCardCategoryLevel l_CatLevel;
            l_CatLevel.categoryName = l_Category.name;
            l_CatLevel.levelName = l_Level ? l_Level->name : "None";
            l_CatLevel.levelOrder = l_Level ? l_Level->order : 0u;
            l_CatLevel.color = FromArgb(l_Level ? l_Level->color : 0xFFFFFF);
            l_Ready.progress.categories.push_back(l_CatLevel);
        }

        double l_Avg = 0.0;
        if (!l_Ready.progress.categories.empty())
        {
            double l_Sum = 0.0;
            for (const auto& l_Cat : l_Ready.progress.categories)
                l_Sum += static_cast<double>(l_Cat.levelOrder);
            l_Avg = l_Sum / static_cast<double>(l_Ready.progress.categories.size());
        }
        l_Ready.progress.averageCategoryLevel = l_Avg;
        l_Ready.progress.averageCategoryLevelColor = GetAverageLevelColor(p_Snapshot.levelStats, l_Avg);

        double l_Equilibrium = CalculateSkillEquilibrium(p_Snapshot.levelStats, l_Guild.categories);
        if (std::isnan(l_Equilibrium) || std::isinf(l_Equilibrium))
            l_Equilibrium = 100.0;
        l_Ready.progress.equilibrium = l_Equilibrium;

        l_Ready.playerName = p_Snapshot.playerExtended.player.info.username;
        l_Ready.levelName = l_GlobalLevel ? l_GlobalLevel->name : "Level none";
        l_Ready.passes = std::to_string(l_PassCount) + " passes (#" + std::to_string(l_PassRank) + ")";

        for (const auto& l_Point : p_Snapshot.contextStats.simplePoints)
        {
            if (l_Point.categoryId.has_value())
                continue;
            PlayerCardPoint l_CardPoint;
            l_CardPoint.text = FormatNumber2(static_cast<double>(l_Point.points)) + " " + l_Point.name + " (#" + std::to_string(l_Point.rank) + ")";
            l_CardPoint.color = l_PointColor;
            l_Ready.points.push_back(std::move(l_CardPoint));
        }

        l_Ready.trophies = CalculateTrophies(p_Snapshot.levelStats);
        l_Ready.showProgress = p_Config.categoryLevelViewEnabled && !l_Ready.progress.categories.empty();
        return l_Ready;
    }

    PlayerCardActionData BuildPlayerCardActionData(const Snapshot& p_Snapshot)
    {
        PlayerCardActionData l_Data;
        for (const auto& l_Guild : p_Snapshot.availableGuilds)
        {
            PlayerCardGuild l_G;
            l_G.id = l_Guild.id;
            l_G.name = l_Guild.info.name;
            l_Data.guilds.push_back(std::move(l_G));
        }
        for (const auto& l_Context : p_Snapshot.CurrentGuild().contexts)
        {
            PlayerCardContext l_C;
            l_C.id = l_Context.id;
            l_C.name = l_Context.name;
            l_Data.contexts.push_back(std::move(l_C));
        }
        l_Data.currentContextId = p_Snapshot.currentContextId;
        return l_Data;
    }

    ////////////////////////////////////////////////////////////////////////////
    // GuildSaberManager
    ////////////////////////////////////////////////////////////////////////////

    GuildSaberManager& GuildSaberManager::Instance()
    {
        static GuildSaberManager s_Instance;
        return s_Instance;
    }

    void GuildSaberManager::AddListener(std::function<void(const RuntimeState&)> p_Listener)
    {
        m_Listeners.push_back(std::move(p_Listener));
    }

    void GuildSaberManager::Publish(const RuntimeState& p_State)
    {
        if (p_State.kind == EStateKind::Failed)
            LogE(p_State.message);
        else if (p_State.kind == EStateKind::Ready)
            LogI("GuildSaber state: Ready");
        else if (p_State.kind == EStateKind::AccountRequired)
            LogW("GuildSaber state: AccountRequired");
        else if (p_State.kind == EStateKind::NoGuilds)
            LogI("GuildSaber state: NoGuilds");

        m_State = p_State;
        for (auto& l_Listener : m_Listeners)
        {
            try
            {
                if (l_Listener)
                    l_Listener(m_State);
            }
            catch (const std::exception& l_Exception)
            {
                LogE(std::string("State listener error: ") + l_Exception.what());
            }
            catch (...)
            {
                LogE("State listener error: unknown exception");
            }
        }
    }

    void GuildSaberManager::RunTransition(std::function<void(uint64_t)> p_Transition)
    {
        const uint64_t l_Gen = ++m_Generation;

        RuntimeState l_Loading;
        l_Loading.kind = EStateKind::Loading;
        Publish(l_Loading);

        try
        {
            p_Transition(l_Gen);
        }
        catch (const std::exception& l_Exception)
        {
            LogE(std::string("Unexpected GuildSaber runtime error: ") + l_Exception.what());
            if (l_Gen == m_Generation)
            {
                RuntimeState l_Failed;
                l_Failed.kind = EStateKind::Failed;
                l_Failed.message = "An unexpected error occurred while loading GuildSaber.";
                l_Failed.canRetry = true;
                Publish(l_Failed);
            }
        }
        catch (...)
        {
            LogE("Unexpected GuildSaber runtime error: unknown exception");
            if (l_Gen == m_Generation)
            {
                RuntimeState l_Failed;
                l_Failed.kind = EStateKind::Failed;
                l_Failed.message = "An unexpected error occurred while loading GuildSaber.";
                l_Failed.canRetry = true;
                Publish(l_Failed);
            }
        }
    }

    void GuildSaberManager::ReInitializeAsync()
    {
        m_WaitingForIdentity = false;
        m_IdentityRetries = 0;
        RunTransition([this](uint64_t p_Gen) { LoadInitialState(p_Gen); });
    }

    static constexpr int kMaxIdentityRetries = 30;

    static std::string ResolveLocalBeatLeaderId(bool& p_BeatLeaderApiAvailable)
    {
        p_BeatLeaderApiAvailable = false;
        try
        {
            static auto l_FindId = CondDeps::Find<std::optional<std::string>>("bl", "LoggedInPlayerId");
            if (l_FindId)
            {
                p_BeatLeaderApiAvailable = true;
                auto l_Id = (*l_FindId)();
                if (l_Id.has_value() && !l_Id->empty())
                    return *l_Id;
                return {};
            }
        }
        catch (const std::exception& l_Exception)
        {
            LogW(std::string("BeatLeader API error: ") + l_Exception.what());
        }
        catch (...)
        {
            LogW("BeatLeader API error: unknown exception");
        }

        try
        {
            return S(CP_SDK_BS::Game::UserPlatform::GetUserID());
        }
        catch (...)
        {
            return {};
        }
    }

    void GuildSaberManager::PollIdentity()
    {
        if (!m_WaitingForIdentity)
            return;

        const auto l_Now = std::chrono::steady_clock::now();
        if (l_Now < m_NextIdentityPoll)
            return;
        m_NextIdentityPoll = l_Now + std::chrono::seconds(1);

        ++m_IdentityRetries;

        bool l_BeatLeaderApi = false;
        const std::string l_UserId = ResolveLocalBeatLeaderId(l_BeatLeaderApi);
        if (!l_UserId.empty())
        {
            LogI(std::string("Resolved BeatLeader id from ") + (l_BeatLeaderApi ? "BeatLeader mod: " : "platform user id: ") + l_UserId);
            m_WaitingForIdentity = false;
            ReInitializeAsync();
            return;
        }

        if (m_IdentityRetries >= kMaxIdentityRetries)
        {
            m_WaitingForIdentity = false;
            LogW("Timed out waiting for the BeatLeader player id.");
            RuntimeState l_Failed;
            l_Failed.kind = EStateKind::Failed;
            l_Failed.message = l_BeatLeaderApi
                ? "Could not read your BeatLeader player. Sign in to the BeatLeader mod, then press Retry."
                : "Could not read your platform user ID. Make sure you are signed in, then press Retry.";
            l_Failed.canRetry = true;
            Publish(l_Failed);
        }
    }

    static bool ParseBeatLeaderId(const std::string& p_From, uint64_t& p_Out, std::string& p_Error)
    {
        if (p_From.empty() || p_From[0] == '-')
        {
            p_Error = "Invalid BeatLeaderId: " + p_From + ". It must be a valid unsigned long integer.";
            return false;
        }

        errno = 0;
        char* l_End = nullptr;
        const unsigned long long l_Value = std::strtoull(p_From.c_str(), &l_End, 10);
        if (errno != 0 || !l_End || *l_End != '\0' || l_End == p_From.c_str())
        {
            p_Error = "Invalid BeatLeaderId: " + p_From + ". It must be a valid unsigned long integer.";
            return false;
        }

        const bool l_Steam = l_Value >= 10000000000000000ULL && l_Value <= 99999999999999999ULL;
        const bool l_MetaPC = l_Value >= 100000000000000ULL && l_Value <= 9999999999999999ULL;
        const bool l_Native = l_Value < 100000000ULL;
        if (l_Steam || l_MetaPC || l_Native)
        {
            p_Out = static_cast<uint64_t>(l_Value);
            return true;
        }

        p_Error = "BLNativeId must be less than 100000000.";
        return false;
    }

    void GuildSaberManager::LoadInitialState(uint64_t p_Gen)
    {
        LogI("Initializing GuildSaber runtime...");

        if (p_Gen != m_Generation)
            return;

        bool l_BeatLeaderApi = false;
        const std::string l_UserId = ResolveLocalBeatLeaderId(l_BeatLeaderApi);
        LogI(std::string("Local player id (") + (l_BeatLeaderApi ? "BeatLeader mod" : "platform user id") + "): '" + l_UserId + "'");

        if (l_UserId.empty())
        {
            m_WaitingForIdentity = true;
            m_IdentityRetries = 0;
            m_NextIdentityPoll = std::chrono::steady_clock::now() + std::chrono::seconds(1);
            LogW(l_BeatLeaderApi
                ? "BeatLeader player is not loaded yet; waiting for sign-in to finish."
                : "Platform user id is not available yet; waiting for the game to finish loading.");
            return;
        }

        m_WaitingForIdentity = false;
        uint64_t l_BeatLeaderId = 0;
        std::string l_ParseError;
        if (!ParseBeatLeaderId(l_UserId, l_BeatLeaderId, l_ParseError))
        {
            RuntimeState l_Failed;
            l_Failed.kind = EStateKind::Failed;
            l_Failed.message = "Failed to identify the local BeatLeader player: " + l_ParseError;
            l_Failed.canRetry = true;
            Publish(l_Failed);
            return;
        }

        ApiLookupPlayerByBeatLeaderId(l_BeatLeaderId,
            [this, p_Gen, l_BeatLeaderId](bool p_Ok, int, const std::string& p_Error, std::optional<int> p_PlayerId) -> void {
                if (p_Gen != m_Generation)
                    return;

                if (!p_Ok)
                {
                    RuntimeState l_Failed;
                    l_Failed.kind = EStateKind::Failed;
                    l_Failed.message = p_Error;
                    l_Failed.canRetry = true;
                    Publish(l_Failed);
                    return;
                }

                if (!p_PlayerId.has_value())
                {
                    RuntimeState l_Account;
                    l_Account.kind = EStateKind::AccountRequired;
                    l_Account.beatLeaderId = l_BeatLeaderId;
                    Publish(l_Account);
                    return;
                }

                const int l_ResolvedPlayerId = *p_PlayerId;
                LogI("BeatLeader ID " + std::to_string(l_BeatLeaderId) + " maps to GuildSaber player " + std::to_string(l_ResolvedPlayerId));
                ApiGetPlayerExtended(l_ResolvedPlayerId,
                    [this, p_Gen, l_BeatLeaderId](bool p_Ok2, int, const std::string& p_Error2, std::optional<PlayerExtended> p_Player) -> void {
                        if (p_Gen != m_Generation)
                            return;

                        if (!p_Ok2)
                        {
                            RuntimeState l_Failed;
                            l_Failed.kind = EStateKind::Failed;
                            l_Failed.message = p_Error2;
                            l_Failed.canRetry = true;
                            Publish(l_Failed);
                            return;
                        }
                        if (!p_Player.has_value())
                        {
                            RuntimeState l_Failed;
                            l_Failed.kind = EStateKind::Failed;
                            l_Failed.message = "GuildSaber returned no player data.";
                            l_Failed.canRetry = true;
                            Publish(l_Failed);
                            return;
                        }

                        if (p_Player->player.beatLeaderId == 0)
                            p_Player->player.beatLeaderId = l_BeatLeaderId;

                        LogI("Loaded GuildSaber player '" + p_Player->player.info.username + "' with " + std::to_string(p_Player->memberGuildIds.size()) + " guild(s)");

                        const auto& l_GuildIds = p_Player->memberGuildIds;
                        if (l_GuildIds.empty())
                        {
                            m_PlayerExtended = std::make_shared<PlayerExtended>(*p_Player);
                            m_AvailableGuilds.clear();

                            RuntimeState l_NoGuilds;
                            l_NoGuilds.kind = EStateKind::NoGuilds;
                            Publish(l_NoGuilds);
                            return;
                        }

                        struct GuildFetchState
                        {
                            std::vector<std::optional<GuildExtended>> results;
                            std::vector<std::string>                  errors;
                            int                                       remaining = 0;
                        };
                        auto l_Fetch = std::make_shared<GuildFetchState>();
                        l_Fetch->results.resize(l_GuildIds.size());
                        l_Fetch->errors.resize(l_GuildIds.size());
                        l_Fetch->remaining = static_cast<int>(l_GuildIds.size());

                        for (size_t l_I = 0; l_I < l_GuildIds.size(); ++l_I)
                        {
                            const int l_GuildId = l_GuildIds[l_I];
                            ApiGetGuildExtended(l_GuildId,
                                [this, p_Gen, p_Player, l_Fetch, l_I](bool p_Ok3, int, const std::string& p_Error3, std::optional<GuildExtended> p_Guild) -> void {
                                    if (p_Gen != m_Generation)
                                        return;

                                    if (l_I < l_Fetch->results.size())
                                    {
                                        l_Fetch->results[l_I] = std::move(p_Guild);
                                        l_Fetch->errors[l_I] = p_Ok3 ? std::string() : p_Error3;
                                    }

                                    if (--l_Fetch->remaining > 0)
                                        return;

                                    std::string l_FirstError;
                                    for (const auto& l_E : l_Fetch->errors)
                                    {
                                        if (!l_E.empty())
                                        {
                                            l_FirstError = l_E;
                                            break;
                                        }
                                    }
                                    if (!l_FirstError.empty())
                                    {
                                        RuntimeState l_Failed;
                                        l_Failed.kind = EStateKind::Failed;
                                        l_Failed.message = l_FirstError;
                                        l_Failed.canRetry = true;
                                        Publish(l_Failed);
                                        return;
                                    }

                                    std::vector<GuildExtended> l_Guilds;
                                    for (auto& l_Res : l_Fetch->results)
                                    {
                                        if (!l_Res.has_value())
                                        {
                                            RuntimeState l_Failed;
                                            l_Failed.kind = EStateKind::Failed;
                                            l_Failed.message = "An unexpected error occurred while loading GuildSaber.";
                                            l_Failed.canRetry = true;
                                            Publish(l_Failed);
                                            return;
                                        }
                                        l_Guilds.push_back(std::move(*l_Res));
                                    }

                                    m_PlayerExtended = std::make_shared<PlayerExtended>(*p_Player);
                                    m_AvailableGuilds = l_Guilds;

                                    int l_SelectedIndex = -1;
                                    for (size_t l_J = 0; l_J < l_Guilds.size(); ++l_J)
                                    {
                                        if (l_Guilds[l_J].id == g_Config.guildId && !l_Guilds[l_J].contexts.empty())
                                        {
                                            l_SelectedIndex = static_cast<int>(l_J);
                                            break;
                                        }
                                    }
                                    if (l_SelectedIndex == -1)
                                    {
                                        for (size_t l_J = 0; l_J < l_Guilds.size(); ++l_J)
                                        {
                                            if (!l_Guilds[l_J].contexts.empty())
                                            {
                                                l_SelectedIndex = static_cast<int>(l_J);
                                                break;
                                            }
                                        }
                                    }
                                    if (l_SelectedIndex == -1)
                                    {
                                        RuntimeState l_Failed;
                                        l_Failed.kind = EStateKind::Failed;
                                        l_Failed.message = "None of the player's guilds have a selectable context.";
                                        l_Failed.canRetry = true;
                                        Publish(l_Failed);
                                        return;
                                    }

                                    int l_SelectedContextId = l_Guilds[l_SelectedIndex].contexts[0].id;
                                    for (const auto& l_Ctx : l_Guilds[l_SelectedIndex].contexts)
                                    {
                                        if (l_Ctx.id == g_Config.contextId)
                                        {
                                            l_SelectedContextId = l_Ctx.id;
                                            break;
                                        }
                                    }

                                    LoadGuildContextSelection(p_Gen, l_Guilds[l_SelectedIndex].id, l_SelectedContextId);
                                });
                        }
                    });
            });
    }

    void GuildSaberManager::FetchMemberStats(int p_PlayerId, int p_ContextId,
        std::function<void(bool, const std::string&, std::vector<MemberLevelStat>, MemberContextStat)> p_Callback)
    {
        struct StatsFetchState
        {
            bool                        levelOk = false;
            std::string                 levelError;
            std::vector<MemberLevelStat> levels;
            bool                        contextOk = false;
            std::string                 contextError;
            MemberContextStat           context;
            int                         remaining = 2;
        };
        auto l_Fetch = std::make_shared<StatsFetchState>();

        auto l_Finish = [p_Callback = std::move(p_Callback), l_Fetch]() -> void {
            if (--l_Fetch->remaining > 0)
                return;

            if (!l_Fetch->levelOk)
            {
                p_Callback(false, l_Fetch->levelError, {}, {});
                return;
            }
            if (!l_Fetch->contextOk)
            {
                p_Callback(false, l_Fetch->contextError, {}, {});
                return;
            }
            p_Callback(true, "", std::move(l_Fetch->levels), std::move(l_Fetch->context));
        };

        ApiGetLevelStats(p_PlayerId, p_ContextId,
            [l_Fetch, l_Finish](bool p_Ok, int, const std::string& p_Error, std::optional<std::vector<MemberLevelStat>> p_Stats) -> void {
                l_Fetch->levelOk = p_Ok && p_Stats.has_value();
                l_Fetch->levelError = p_Error;
                if (l_Fetch->levelOk)
                    l_Fetch->levels = std::move(*p_Stats);
                l_Finish();
            });

        ApiGetContextStats(p_PlayerId, p_ContextId,
            [l_Fetch, l_Finish](bool p_Ok, int, const std::string& p_Error, std::optional<MemberContextStat> p_Stats) -> void {
                l_Fetch->contextOk = p_Ok && p_Stats.has_value();
                l_Fetch->contextError = p_Ok ? "Failed to retrieve context stats" : p_Error;
                if (l_Fetch->contextOk)
                    l_Fetch->context = std::move(*p_Stats);
                l_Finish();
            });
    }

    void GuildSaberManager::LoadGuildContextSelection(uint64_t p_Gen, int p_GuildId, int p_ContextId)
    {
        if (p_Gen != m_Generation)
            return;

        if (!m_PlayerExtended)
        {
            RuntimeState l_Failed;
            l_Failed.kind = EStateKind::Failed;
            l_Failed.message = "The local player has not been loaded.";
            l_Failed.canRetry = true;
            Publish(l_Failed);
            return;
        }

        int l_GuildIndex = -1;
        for (size_t l_I = 0; l_I < m_AvailableGuilds.size(); ++l_I)
        {
            if (m_AvailableGuilds[l_I].id == p_GuildId)
            {
                l_GuildIndex = static_cast<int>(l_I);
                break;
            }
        }
        if (l_GuildIndex == -1)
        {
            RuntimeState l_Failed;
            l_Failed.kind = EStateKind::Failed;
            l_Failed.message = "Guild " + std::to_string(p_GuildId) + " is not available for this player.";
            l_Failed.canRetry = true;
            Publish(l_Failed);
            return;
        }

        const auto& l_Guild = m_AvailableGuilds[l_GuildIndex];
        bool l_HasContext = false;
        for (const auto& l_Ctx : l_Guild.contexts)
        {
            if (l_Ctx.id == p_ContextId)
            {
                l_HasContext = true;
                break;
            }
        }
        if (!l_HasContext)
        {
            RuntimeState l_Failed;
            l_Failed.kind = EStateKind::Failed;
            l_Failed.message = "Context " + std::to_string(p_ContextId) + " does not belong to guild " + l_Guild.info.name + ".";
            l_Failed.canRetry = true;
            Publish(l_Failed);
            return;
        }

        const int l_PlayerId = m_PlayerExtended->player.id;
        FetchMemberStats(l_PlayerId, p_ContextId,
            [this, p_Gen, l_GuildIndex, p_ContextId, l_PlayerId](bool p_Ok, const std::string& p_Error, std::vector<MemberLevelStat> p_Levels, MemberContextStat p_ContextStats) -> void {
                if (p_Gen != m_Generation)
                    return;

                if (!p_Ok)
                {
                    LogE("Failed to fetch member stats: " + p_Error);
                    RuntimeState l_Failed;
                    l_Failed.kind = EStateKind::Failed;
                    l_Failed.message = "Failed to load the player's guild statistics.";
                    l_Failed.canRetry = true;
                    Publish(l_Failed);
                    return;
                }

                if (!m_PlayerExtended || l_GuildIndex < 0 || l_GuildIndex >= static_cast<int>(m_AvailableGuilds.size()))
                    return;

                auto l_Snapshot = std::make_shared<Snapshot>();
                l_Snapshot->playerExtended = *m_PlayerExtended;
                l_Snapshot->availableGuilds = m_AvailableGuilds;
                l_Snapshot->currentGuildIndex = l_GuildIndex;
                l_Snapshot->currentContextId = p_ContextId;
                l_Snapshot->levelStats = std::move(p_Levels);
                l_Snapshot->contextStats = std::move(p_ContextStats);

                g_Config.guildId = m_AvailableGuilds[l_GuildIndex].id;
                g_Config.contextId = p_ContextId;
                ConfigSave();

                RuntimeState l_Ready;
                l_Ready.kind = EStateKind::Ready;
                l_Ready.snapshot = l_Snapshot;
                Publish(l_Ready);
            });
    }

    void GuildSaberManager::SelectGuildAsync(int p_GuildId, int p_ContextId)
    {
        RunTransition([this, p_GuildId, p_ContextId](uint64_t p_Gen) { LoadGuildContextSelection(p_Gen, p_GuildId, p_ContextId); });
    }

    void GuildSaberManager::SelectGuildByIndex(int p_GuildIndex)
    {
        if (!m_PlayerExtended || p_GuildIndex < 0 || p_GuildIndex >= static_cast<int>(m_AvailableGuilds.size()))
            return;

        const GuildExtended l_Guild = m_AvailableGuilds[p_GuildIndex];
        if (!l_Guild.contexts.empty())
        {
            SelectGuildAsync(l_Guild.id, l_Guild.contexts[0].id);
            return;
        }

        ++m_Generation;
        RuntimeState l_Failed;
        l_Failed.kind = EStateKind::Failed;
        l_Failed.message = "Guild " + l_Guild.info.name + " has no selectable context.";
        l_Failed.canRetry = false;
        Publish(l_Failed);
    }

    void GuildSaberManager::RefreshCurrentMemberStatsAsync(std::function<void(bool)> p_Callback)
    {
        if (m_State.kind != EStateKind::Ready || !m_State.snapshot)
        {
            if (p_Callback) p_Callback(false);
            return;
        }

        auto l_ReadySnapshot = m_State.snapshot;
        const int l_PlayerId = l_ReadySnapshot->PlayerId();
        const int l_ContextId = l_ReadySnapshot->currentContextId;
        const int l_GuildId = l_ReadySnapshot->CurrentGuild().id;

        FetchMemberStats(l_PlayerId, l_ContextId,
            [this, p_Callback = std::move(p_Callback), l_ReadySnapshot, l_PlayerId, l_ContextId, l_GuildId]
            (bool p_Ok, const std::string& p_Error, std::vector<MemberLevelStat> p_Levels, MemberContextStat p_ContextStats) -> void {
                if (!p_Ok)
                {
                    LogE("Error refreshing GuildSaber member stats: " + p_Error);
                    if (p_Callback) p_Callback(false);
                    return;
                }

                if (m_State.kind != EStateKind::Ready || !m_State.snapshot
                    || m_State.snapshot->PlayerId() != l_PlayerId
                    || m_State.snapshot->CurrentGuild().id != l_GuildId
                    || m_State.snapshot->currentContextId != l_ContextId)
                {
                    if (p_Callback) p_Callback(false);
                    return;
                }

                auto l_Refreshed = std::make_shared<Snapshot>(*m_State.snapshot);
                l_Refreshed->levelStats = std::move(p_Levels);
                l_Refreshed->contextStats = std::move(p_ContextStats);

                RuntimeState l_Ready;
                l_Ready.kind = EStateKind::Ready;
                l_Ready.snapshot = l_Refreshed;
                Publish(l_Ready);

                if (p_Callback) p_Callback(true);
            });
    }

}
