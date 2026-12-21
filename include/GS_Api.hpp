#pragma once

#include "GS_Utils.hpp"

namespace GS {

    ////////////////////////////////////////////////////////////////////////////
    // DTOs
    ////////////////////////////////////////////////////////////////////////////

    struct PlayerInfo
    {
        std::string username;
        std::string avatarUrl;
    };

    struct Player
    {
        int          id = 0;
        PlayerInfo   info;
        uint64_t     beatLeaderId = 0;
    };

    struct PlayerExtended
    {
        Player           player;
        std::vector<int> memberGuildIds;
    };

    struct GuildInfo
    {
        std::string name;
        int         color = 0;
    };

    struct GuildContext
    {
        int         id = 0;
        std::string name;
    };

    struct Category
    {
        int         id = 0;
        std::string name;
    };

    struct GuildExtended
    {
        int                       id = 0;
        GuildInfo                 info;
        std::vector<GuildContext> contexts;
        std::vector<Category>     categories;
    };

    enum class ELevelType : int
    {
        RankedMapList = 0,
        DiffStar      = 1,
        AccStar       = 2,
        Unknown       = 3,
    };

    struct LevelInfo
    {
        int                    id = 0;
        int                    guildId = 0;
        int                    contextId = 0;
        std::optional<int>     categoryId;
        std::string            name;
        int                    color = 0;
        ELevelType             type = ELevelType::Unknown;
        uint32_t               order = 0;
        bool                   isLocking = false;
        uint32_t               requiredPassCount = 0;
        int                    totalCount = 0;
    };

    struct MemberLevelStat
    {
        LevelInfo          level;
        bool               isCompleted = false;
        bool               isLocked = false;
        std::optional<int> passCount;
    };

    struct SimplePointWithRank
    {
        int                pointId = 0;
        std::optional<int> categoryId;
        float              points = 0;
        std::string        name;
        int                rank = 0;
    };

    struct PassCountWithRank
    {
        std::optional<int> categoryId;
        int                passCount = 0;
        int                rank = 0;
    };

    struct MemberContextStat
    {
        std::vector<SimplePointWithRank> simplePoints;
        std::vector<PassCountWithRank>   passCounts;
    };

    struct RankedMapVersion
    {
        std::string gameMode;
        std::string difficulty;
    };

    struct RankedMapInfo
    {
        long long                    id = 0;
        uint32_t                     prohibitedModifiers = 0;
        uint32_t                     mandatoryModifiers = 0;
        float                        diffStar = 0;
        float                        accStar = 0;
        std::vector<RankedMapVersion> versions;
        std::vector<int>             categoryIds;
    };

    struct RankedMapWithScores
    {
        RankedMapInfo             rankedMap;
        std::vector<std::string>  scoreTypes;
    };

    struct PlaylistSong
    {
        std::string hash;
        std::vector<std::pair<std::string, std::string>> difficulties; // (characteristic, name)
    };

    struct PlaylistData
    {
        std::string                 title;
        std::string                 author;
        std::string                 description;
        bool                        hasSyncUrl = false;
        std::string                 syncUrl;
        std::vector<PlaylistSong>   songs;
        std::optional<std::string>  image;
    };

    ////////////////////////////////////////////////////////////////////////////
    // URLs
    ////////////////////////////////////////////////////////////////////////////

    std::string ApiBaseUrl();
    std::string CdnBaseUrl();
    std::string WebsiteUrl();
    std::string GuildLogoUrl(int p_GuildId);
    std::string CategoryLogoUrl(int p_CategoryId);

    ////////////////////////////////////////////////////////////////////////////
    // HTTP
    ////////////////////////////////////////////////////////////////////////////

    // Callback always runs on the Unity main thread.
    /// @brief Run finished HTTP callbacks on the Unity main thread
    void PumpHttpResults();

    using HttpCallback = std::function<void(bool p_Ok, int p_StatusCode, const std::string& p_Reason, const std::string& p_Body, const std::vector<uint8_t>& p_Bytes)>;

    // Note: p_Url is always absolute.
    void HttpGet(const std::string& p_Url, bool p_Download, HttpCallback p_Callback);

    ////////////////////////////////////////////////////////////////////////////
    // API calls (results are delivered on the Unity main thread)
    ////////////////////////////////////////////////////////////////////////////

    void ApiLookupPlayerByBeatLeaderId(uint64_t p_BeatLeaderId,
        std::function<void(bool p_Ok, int p_Status, const std::string& p_Error, std::optional<int> p_PlayerId)> p_Callback);

    void ApiGetPlayerExtended(int p_PlayerId,
        std::function<void(bool p_Ok, int p_Status, const std::string& p_Error, std::optional<PlayerExtended> p_Player)> p_Callback);

    void ApiGetGuildExtended(int p_GuildId,
        std::function<void(bool p_Ok, int p_Status, const std::string& p_Error, std::optional<GuildExtended> p_Guild)> p_Callback);

    void ApiGetLevelStats(int p_PlayerId, int p_ContextId,
        std::function<void(bool p_Ok, int p_Status, const std::string& p_Error, std::optional<std::vector<MemberLevelStat>> p_Stats)> p_Callback);

    void ApiGetContextStats(int p_PlayerId, int p_ContextId,
        std::function<void(bool p_Ok, int p_Status, const std::string& p_Error, std::optional<MemberContextStat> p_Stats)> p_Callback);

    void ApiGetPlaylist(int p_LevelId,
        std::function<void(bool p_Ok, int p_Status, const std::string& p_Error, std::optional<PlaylistData> p_Playlist)> p_Callback);

    void ApiGetRankedMapsWithScores(int p_ContextId, int p_PlayerId, const std::string& p_Hash,
        std::function<void(bool p_Ok, int p_Status, const std::string& p_Error, std::vector<RankedMapWithScores> p_Maps)> p_Callback);

    // Returns raw bytes (for images), callback on main thread.
    void HttpGetBytes(const std::string& p_Url,
        std::function<void(bool p_Ok, int p_Status, const std::string& p_Error, const std::vector<uint8_t>& p_Bytes)> p_Callback);

    // Serialize playlist to a .bplist JSON string (camelCase fields, HTML-escaped safe)
    std::string SerializePlaylist(const PlaylistData& p_Playlist);

}
