#include "GS_Api.hpp"
#include "GS_Config.hpp"

#include <CP_SDK/Network/WebClientCore.hpp>
#include <CP_SDK/Network/WebResponse.hpp>

#include <bsml/shared/BSML/MainThreadScheduler.hpp>
#include <beatsaber-hook/shared/utils/il2cpp-utils.hpp>

#include <beatsaber-hook/shared/rapidjson/include/rapidjson/document.h>
#include <beatsaber-hook/shared/rapidjson/include/rapidjson/stringbuffer.h>
#include <beatsaber-hook/shared/rapidjson/include/rapidjson/writer.h>

#include <System/TimeSpan.hpp>

#include <cctype>
#include <cstdlib>
#include <mutex>
#include <string_view>
#include <thread>

namespace GS {

    ////////////////////////////////////////////////////////////////////////////
    // URLs
    ////////////////////////////////////////////////////////////////////////////

    std::string ApiBaseUrl()
    {
        return g_Config.apiEnv == EApiEnv::Prod ? "https://api.guildsaber.com/" : "https://api-dev.guildsaber.com/";
    }
    std::string CdnBaseUrl()
    {
        return g_Config.apiEnv == EApiEnv::Prod ? "https://cdn.guildsaber.com/" : "https://cdn-dev.guildsaber.com/";
    }
    std::string WebsiteUrl()
    {
        return g_Config.apiEnv == EApiEnv::Prod ? "https://guildsaber.com/" : "https://dev.guildsaber.com/";
    }
    std::string GuildLogoUrl(int p_GuildId)
    {
        return CdnBaseUrl() + "guilds/" + std::to_string(p_GuildId) + "/logo.jpg";
    }
    std::string CategoryLogoUrl(int p_CategoryId)
    {
        return CdnBaseUrl() + "categories/" + std::to_string(p_CategoryId) + "/logo.png";
    }

    ////////////////////////////////////////////////////////////////////////////
    // HTTP
    ////////////////////////////////////////////////////////////////////////////

    static CP_SDK::Network::WebClientCore::Ptr GetHttpClient()
    {
        static EApiEnv s_LastEnv = static_cast<EApiEnv>(-1);
        static CP_SDK::Network::WebClientCore::Ptr s_Client;

        if (!s_Client || s_LastEnv != g_Config.apiEnv)
        {
            constexpr int64_t kTimeoutTicks = 30LL * 10000000LL; // 30 seconds
            s_Client = CP_SDK::Network::WebClientCore::Make(u"", System::TimeSpan(kTimeoutTicks), true, false);
            s_Client->SetHeader(u"X-GuildSaber-Request", u"1");
            s_LastEnv = g_Config.apiEnv;
        }
        return s_Client;
    }

    struct HttpResult
    {
        bool ok = false;
        int status = 0;
        std::string reason;
        std::string body;
        std::vector<uint8_t> bytes;
    };

    struct PendingHttpResult
    {
        HttpCallback callback;
        HttpResult result;
    };

    static std::mutex g_HttpResultMutex;
    static std::vector<PendingHttpResult> g_HttpResults;

    void PumpHttpResults()
    {
        std::vector<PendingHttpResult> l_Pending;
        {
            std::lock_guard<std::mutex> l_Lock(g_HttpResultMutex);
            l_Pending.swap(g_HttpResults);
        }

        for (auto& l_Item : l_Pending)
        {
            try
            {
                if (l_Item.callback)
                    l_Item.callback(l_Item.result.ok, l_Item.result.status, l_Item.result.reason, l_Item.result.body, l_Item.result.bytes);
            }
            catch (const std::exception& l_Exception)
            {
                LogE(std::string("HTTP callback error: ") + l_Exception.what());
            }
            catch (...)
            {
                LogE("HTTP callback error: unknown exception");
            }
        }
    }

    void HttpGet(const std::string& p_Url, bool p_Download, HttpCallback p_Callback)
    {
        LogI("HTTP GET " + p_Url);

        auto l_Client = GetHttpClient();
        auto l_Url = U(p_Url);

        std::thread([l_Client, l_Url, p_Url, p_Download, p_Callback = std::move(p_Callback)]() -> void {
            HttpResult l_Result;
            auto* l_Il2CppThread = il2cpp_utils::threading::attach_thread();

            try
            {
                auto l_Response = p_Download ? l_Client->Download(l_Url, true) : l_Client->Get(l_Url, true);
                if (l_Response)
                {
                    l_Result.status = static_cast<int>(l_Response->StatusCode().value__);
                    l_Result.reason = S(l_Response->ReasonPhrase());
                    l_Result.ok = l_Response->IsSuccessStatusCode();
                    if (p_Download)
                    {
                        auto* l_Array = l_Response->BodyBytes().Ptr(false);
                        if (l_Array)
                            l_Result.bytes = BytesFromArray(l_Array);
                    }
                    else
                        l_Result.body = S(l_Response->BodyString());
                }
                LogI("HTTP " + std::to_string(l_Result.status) + " " + p_Url);
            }
            catch (const std::exception& l_Exception)
            {
                l_Result = HttpResult();
                LogW(std::string("HTTP request error: ") + l_Exception.what());
            }
            catch (...)
            {
                l_Result = HttpResult();
                LogW("HTTP request error: unknown exception");
            }

            il2cpp_utils::threading::detach_thread(l_Il2CppThread);

            {
                std::lock_guard<std::mutex> l_Lock(g_HttpResultMutex);
                PendingHttpResult l_Item;
                l_Item.callback = std::move(p_Callback);
                l_Item.result = std::move(l_Result);
                g_HttpResults.push_back(std::move(l_Item));
            }

            BSML::MainThreadScheduler::Schedule([]() -> void { PumpHttpResults(); });
        }).detach();
    }

    void HttpGetBytes(const std::string& p_Url, std::function<void(bool, int, const std::string&, const std::vector<uint8_t>&)> p_Callback)
    {
        HttpGet(p_Url, true, [p_Callback = std::move(p_Callback)](bool p_Ok, int p_Status, const std::string& p_Reason, const std::string&, const std::vector<uint8_t>& p_Bytes) -> void {
            if (p_Callback)
                p_Callback(p_Ok, p_Status, p_Reason, p_Bytes);
        });
    }

    ////////////////////////////////////////////////////////////////////////////
    // Parsing helpers
    ////////////////////////////////////////////////////////////////////////////

    static bool JTryNullableInt(const rapidjson::Value& p_Value, const char* p_Key, std::optional<int>& p_Out)
    {
        auto l_V = JFind(p_Value, p_Key);
        if (!l_V || l_V->IsNull())
            return false;
        p_Out = static_cast<int>(ValueToInt(*l_V, 0));
        return true;
    }

    static PlayerExtended ParsePlayerExtended(const rapidjson::Document& p_Doc)
    {
        PlayerExtended l_Out;
        const auto& l_Root = p_Doc;
        if (auto l_Player = JFind(l_Root, "player"); l_Player && l_Player->IsObject())
        {
            l_Out.player.id = static_cast<int>(JInt(*l_Player, "id", 0));
            if (auto l_Info = JFind(*l_Player, "playerInfo"); l_Info && l_Info->IsObject())
            {
                l_Out.player.info.username = JStr(*l_Info, "username");
                l_Out.player.info.avatarUrl = JStr(*l_Info, "avatarUrl");
            }
            if (auto l_Linked = JFind(*l_Player, "playerLinkedAccounts"); l_Linked && l_Linked->IsObject())
            {
                uint64_t l_BlId = 0;
                if (JHas(*l_Linked, "steamId"))
                    l_BlId = JUInt(*l_Linked, "steamId", 0);
                else if (JHas(*l_Linked, "metaPCId"))
                    l_BlId = JUInt(*l_Linked, "metaPCId", 0);
                else if (JHas(*l_Linked, "blNativeId"))
                    l_BlId = JUInt(*l_Linked, "blNativeId", 0);
                l_Out.player.beatLeaderId = l_BlId;
            }
        }
        if (auto l_Members = JFind(l_Root, "members"); l_Members && l_Members->IsArray())
        {
            for (const auto& l_Member : l_Members->GetArray())
            {
                if (!l_Member.IsObject())
                    continue;
                const int l_GuildId = static_cast<int>(JInt(l_Member, "guildId", 0));
                if (std::find(l_Out.memberGuildIds.begin(), l_Out.memberGuildIds.end(), l_GuildId) == l_Out.memberGuildIds.end())
                    l_Out.memberGuildIds.push_back(l_GuildId);
            }
        }
        return l_Out;
    }

    static GuildExtended ParseGuildExtended(const rapidjson::Document& p_Doc)
    {
        GuildExtended l_Out;
        const auto& l_Root = p_Doc;
        if (auto l_Guild = JFind(l_Root, "guild"); l_Guild && l_Guild->IsObject())
        {
            l_Out.id = static_cast<int>(JInt(*l_Guild, "id", 0));
            if (auto l_Info = JFind(*l_Guild, "info"); l_Info && l_Info->IsObject())
            {
                l_Out.info.name = JStr(*l_Info, "name");
                l_Out.info.color = static_cast<int>(JInt(*l_Info, "color", 0));
            }
        }
        if (auto l_Contexts = JFind(l_Root, "contexts"); l_Contexts && l_Contexts->IsArray())
        {
            for (const auto& l_Ctx : l_Contexts->GetArray())
            {
                if (!l_Ctx.IsObject())
                    continue;
                GuildContext l_C;
                l_C.id = static_cast<int>(JInt(l_Ctx, "id", 0));
                if (auto l_Info = JFind(l_Ctx, "info"); l_Info && l_Info->IsObject())
                    l_C.name = JStr(*l_Info, "name");
                l_Out.contexts.push_back(l_C);
            }
        }
        if (auto l_Categories = JFind(l_Root, "categories"); l_Categories && l_Categories->IsArray())
        {
            for (const auto& l_Cat : l_Categories->GetArray())
            {
                if (!l_Cat.IsObject())
                    continue;
                Category l_C;
                l_C.id = static_cast<int>(JInt(l_Cat, "id", 0));
                if (auto l_Info = JFind(l_Cat, "info"); l_Info && l_Info->IsObject())
                    l_C.name = JStr(*l_Info, "name");
                l_Out.categories.push_back(l_C);
            }
        }
        return l_Out;
    }

    static MemberLevelStat ParseLevelStat(const rapidjson::Value& p_Value)
    {
        MemberLevelStat l_Out;
        l_Out.isCompleted = JBool(p_Value, "isCompleted", false);
        l_Out.isLocked = JBool(p_Value, "isLocked", false);
        JTryNullableInt(p_Value, "passCount", l_Out.passCount);

        if (auto l_Level = JFind(p_Value, "level"); l_Level && l_Level->IsObject())
        {
            auto& l_L = l_Out.level;
            const std::string l_Type = JStr(*l_Level, "type");
            if (l_Type == "RankedMapList")
                l_L.type = ELevelType::RankedMapList;
            else if (l_Type == "DiffStar")
                l_L.type = ELevelType::DiffStar;
            else if (l_Type == "AccStar")
                l_L.type = ELevelType::AccStar;
            else
                l_L.type = ELevelType::Unknown;

            l_L.id = static_cast<int>(JInt(*l_Level, "id", 0));
            l_L.guildId = static_cast<int>(JInt(*l_Level, "guildId", 0));
            l_L.contextId = static_cast<int>(JInt(*l_Level, "contextId", 0));
            JTryNullableInt(*l_Level, "categoryId", l_L.categoryId);
            if (auto l_Info = JFind(*l_Level, "info"); l_Info && l_Info->IsObject())
            {
                l_L.name = JStr(*l_Info, "name");
                l_L.color = static_cast<int>(JInt(*l_Info, "color", 0));
            }
            l_L.order = static_cast<uint32_t>(JUInt(*l_Level, "order", 0));
            l_L.isLocking = JBool(*l_Level, "isLocking", false);
            l_L.requiredPassCount = static_cast<uint32_t>(JUInt(*l_Level, "requiredPassCount", 0));
            l_L.totalCount = static_cast<int>(JInt(*l_Level, "totalCount", 0));
        }
        return l_Out;
    }

    static MemberContextStat ParseContextStat(const rapidjson::Document& p_Doc)
    {
        MemberContextStat l_Out;
        const auto& l_Root = p_Doc;
        if (auto l_Points = JFind(l_Root, "simplePointsWithRank"); l_Points && l_Points->IsArray())
        {
            for (const auto& l_Item : l_Points->GetArray())
            {
                if (!l_Item.IsObject())
                    continue;
                SimplePointWithRank l_P;
                l_P.pointId = static_cast<int>(JInt(l_Item, "pointId", 0));
                JTryNullableInt(l_Item, "categoryId", l_P.categoryId);
                l_P.points = static_cast<float>(JDouble(l_Item, "points", 0.0));
                l_P.name = JStr(l_Item, "name");
                l_P.rank = static_cast<int>(JInt(l_Item, "rank", 0));
                l_Out.simplePoints.push_back(l_P);
            }
        }
        if (auto l_Passes = JFind(l_Root, "passCountsWithRank"); l_Passes && l_Passes->IsArray())
        {
            for (const auto& l_Item : l_Passes->GetArray())
            {
                if (!l_Item.IsObject())
                    continue;
                PassCountWithRank l_P;
                JTryNullableInt(l_Item, "categoryId", l_P.categoryId);
                l_P.passCount = static_cast<int>(JInt(l_Item, "passCount", 0));
                l_P.rank = static_cast<int>(JInt(l_Item, "rank", 0));
                l_Out.passCounts.push_back(l_P);
            }
        }
        return l_Out;
    }

    static uint32_t ParseModifierFlags(const rapidjson::Value* p_Value)
    {
        if (!p_Value || p_Value->IsNull() || p_Value->IsBool())
            return 0;
        if (p_Value->IsUint())
            return p_Value->GetUint();
        if (p_Value->IsInt())
            return static_cast<uint32_t>(p_Value->GetInt());
        if (p_Value->IsUint64())
            return static_cast<uint32_t>(p_Value->GetUint64());
        if (p_Value->IsInt64())
            return static_cast<uint32_t>(p_Value->GetInt64());
        if (!p_Value->IsString())
            return 0;

        std::string_view l_Text(p_Value->GetString(), p_Value->GetStringLength());
        uint32_t l_Result = 0;
        size_t l_Start = 0;
        while (l_Start <= l_Text.size())
        {
            size_t l_End = l_Text.find(',', l_Start);
            if (l_End == std::string_view::npos)
                l_End = l_Text.size();

            std::string_view l_Token = l_Text.substr(l_Start, l_End - l_Start);
            while (!l_Token.empty() && std::isspace(static_cast<unsigned char>(l_Token.front())))
                l_Token.remove_prefix(1);
            while (!l_Token.empty() && std::isspace(static_cast<unsigned char>(l_Token.back())))
                l_Token.remove_suffix(1);

            const std::string l_Lower = ToLowerAscii(l_Token);
            if (l_Lower == "noobstacles" || l_Lower == "no")         l_Result |= (1u << 0);
            else if (l_Lower == "nobombs" || l_Lower == "nb")         l_Result |= (1u << 1);
            else if (l_Lower == "nofail" || l_Lower == "nf")          l_Result |= (1u << 2);
            else if (l_Lower == "slowersong" || l_Lower == "ss")      l_Result |= (1u << 3);
            else if (l_Lower == "batteryenergy" || l_Lower == "be")   l_Result |= (1u << 4);
            else if (l_Lower == "instafail" || l_Lower == "if")       l_Result |= (1u << 5);
            else if (l_Lower == "smallnotes" || l_Lower == "sc")      l_Result |= (1u << 6);
            else if (l_Lower == "promode" || l_Lower == "pm")         l_Result |= (1u << 7);
            else if (l_Lower == "fastersong" || l_Lower == "fs")      l_Result |= (1u << 8);
            else if (l_Lower == "strictangles" || l_Lower == "sa")    l_Result |= (1u << 9);
            else if (l_Lower == "disappearingarrows" || l_Lower == "da") l_Result |= (1u << 10);
            else if (l_Lower == "ghostnotes" || l_Lower == "gn")      l_Result |= (1u << 11);
            else if (l_Lower == "noarrows" || l_Lower == "na")        l_Result |= (1u << 12);
            else if (l_Lower == "superfastsong" || l_Lower == "sf")   l_Result |= (1u << 13);
            else if (l_Lower == "olddots" || l_Lower == "od")         l_Result |= (1u << 14);
            else if (l_Lower == "offplatform" || l_Lower == "op")     l_Result |= (1u << 15);
            else if (l_Lower == "unk")                                 l_Result |= (1u << 30);

            if (l_End == l_Text.size())
                break;
            l_Start = l_End + 1;
        }
        return l_Result;
    }

    static std::vector<RankedMapWithScores> ParseRankedMapsWithScores(const rapidjson::Document& p_Doc)
    {
        std::vector<RankedMapWithScores> l_Out;
        const auto& l_Root = p_Doc;
        if (JInt(l_Root, "totalCount", 0) == 0)
            return l_Out;

        auto l_Data = JFind(l_Root, "data");
        if (!l_Data || !l_Data->IsArray())
            return l_Out;

        for (const auto& l_Item : l_Data->GetArray())
        {
            if (!l_Item.IsObject())
                continue;

            RankedMapWithScores l_MapWithScores;
            auto l_RM = JFind(l_Item, "rankedMap");
            if (l_RM && l_RM->IsObject())
            {
                auto& l_Map = l_MapWithScores.rankedMap;
                l_Map.id = static_cast<long long>(JInt(*l_RM, "id", 0));

                if (auto l_Reqs = JFind(*l_RM, "requirements"); l_Reqs && l_Reqs->IsObject())
                {
                    l_Map.prohibitedModifiers = ParseModifierFlags(JFind(*l_Reqs, "prohibitedModifiers"));
                    l_Map.mandatoryModifiers = ParseModifierFlags(JFind(*l_Reqs, "mandatoryModifiers"));
                }
                if (auto l_Rating = JFind(*l_RM, "rating"); l_Rating && l_Rating->IsObject())
                {
                    l_Map.diffStar = static_cast<float>(JDouble(*l_Rating, "diffStar", 0.0));
                    l_Map.accStar = static_cast<float>(JDouble(*l_Rating, "accStar", 0.0));
                }
                if (auto l_Versions = JFind(*l_RM, "versions"); l_Versions && l_Versions->IsArray())
                {
                    for (const auto& l_V : l_Versions->GetArray())
                    {
                        if (!l_V.IsObject())
                            continue;
                        auto l_Diff = JFind(l_V, "difficulty");
                        if (!l_Diff || !l_Diff->IsObject())
                            continue;
                        RankedMapVersion l_Version;
                        l_Version.gameMode = JStr(*l_Diff, "gameMode");
                        l_Version.difficulty = JStr(*l_Diff, "difficulty");
                        l_Map.versions.push_back(l_Version);
                    }
                }
                if (auto l_Cats = JFind(*l_RM, "categoryIds"); l_Cats && l_Cats->IsArray())
                {
                    for (const auto& l_C : l_Cats->GetArray())
                        l_Map.categoryIds.push_back(static_cast<int>(ValueToInt(l_C, 0)));
                }
            }

            if (auto l_Scores = JFind(l_Item, "rankedScores"); l_Scores && l_Scores->IsArray())
            {
                for (const auto& l_S : l_Scores->GetArray())
                {
                    if (!l_S.IsObject())
                        continue;
                    const std::string l_Type = JStr(l_S, "type");
                    if (!l_Type.empty())
                        l_MapWithScores.scoreTypes.push_back(l_Type);
                }
            }

            l_Out.push_back(std::move(l_MapWithScores));
        }
        return l_Out;
    }

    static PlaylistData ParsePlaylist(const rapidjson::Document& p_Doc)
    {
        PlaylistData l_Out;
        const auto& l_Root = p_Doc;
        l_Out.title = JStr(l_Root, "playlistTitle");
        l_Out.author = JStr(l_Root, "playlistAuthor");
        l_Out.description = JStr(l_Root, "playlistDescription");

        if (auto l_Custom = JFind(l_Root, "customData"); l_Custom && l_Custom->IsObject())
        {
            if (JHas(*l_Custom, "syncURL"))
            {
                l_Out.hasSyncUrl = true;
                l_Out.syncUrl = JStr(*l_Custom, "syncURL");
            }
        }
        if (auto l_Image = JFind(l_Root, "image"); l_Image && l_Image->IsString())
            l_Out.image = std::string(l_Image->GetString(), l_Image->GetStringLength());

        if (auto l_Songs = JFind(l_Root, "songs"); l_Songs && l_Songs->IsArray())
        {
            for (const auto& l_Song : l_Songs->GetArray())
            {
                if (!l_Song.IsObject())
                    continue;
                PlaylistSong l_S;
                l_S.hash = JStr(l_Song, "hash");
                if (auto l_Diffs = JFind(l_Song, "difficulties"); l_Diffs && l_Diffs->IsArray())
                {
                    for (const auto& l_Diff : l_Diffs->GetArray())
                    {
                        if (!l_Diff.IsObject())
                            continue;
                        l_S.difficulties.emplace_back(JStr(l_Diff, "characteristic"), JStr(l_Diff, "name"));
                    }
                }
                l_Out.songs.push_back(std::move(l_S));
            }
        }
        return l_Out;
    }

    std::string SerializePlaylist(const PlaylistData& p_Playlist)
    {
        rapidjson::StringBuffer l_Buf;
        rapidjson::Writer<rapidjson::StringBuffer> l_Writer(l_Buf);

        l_Writer.StartObject();
        l_Writer.Key("playlistTitle");
        l_Writer.String(p_Playlist.title.c_str(), static_cast<rapidjson::SizeType>(p_Playlist.title.size()));
        l_Writer.Key("playlistAuthor");
        l_Writer.String(p_Playlist.author.c_str(), static_cast<rapidjson::SizeType>(p_Playlist.author.size()));
        l_Writer.Key("playlistDescription");
        l_Writer.String(p_Playlist.description.c_str(), static_cast<rapidjson::SizeType>(p_Playlist.description.size()));

        l_Writer.Key("customData");
        if (p_Playlist.hasSyncUrl)
        {
            l_Writer.StartObject();
            l_Writer.Key("syncURL");
            l_Writer.String(p_Playlist.syncUrl.c_str(), static_cast<rapidjson::SizeType>(p_Playlist.syncUrl.size()));
            l_Writer.EndObject();
        }
        else
            l_Writer.Null();

        l_Writer.Key("songs");
        l_Writer.StartArray();
        for (const auto& l_Song : p_Playlist.songs)
        {
            l_Writer.StartObject();
            l_Writer.Key("hash");
            l_Writer.String(l_Song.hash.c_str(), static_cast<rapidjson::SizeType>(l_Song.hash.size()));
            l_Writer.Key("difficulties");
            l_Writer.StartArray();
            for (const auto& l_Diff : l_Song.difficulties)
            {
                l_Writer.StartObject();
                l_Writer.Key("characteristic");
                l_Writer.String(l_Diff.first.c_str(), static_cast<rapidjson::SizeType>(l_Diff.first.size()));
                l_Writer.Key("name");
                l_Writer.String(l_Diff.second.c_str(), static_cast<rapidjson::SizeType>(l_Diff.second.size()));
                l_Writer.EndObject();
            }
            l_Writer.EndArray();
            l_Writer.EndObject();
        }
        l_Writer.EndArray();

        l_Writer.Key("image");
        if (p_Playlist.image.has_value())
            l_Writer.String(p_Playlist.image->c_str(), static_cast<rapidjson::SizeType>(p_Playlist.image->size()));
        else
            l_Writer.Null();

        l_Writer.EndObject();

        return std::string(l_Buf.GetString(), l_Buf.GetSize());
    }

    ////////////////////////////////////////////////////////////////////////////
    // API functions
    ////////////////////////////////////////////////////////////////////////////

    void ApiLookupPlayerByBeatLeaderId(uint64_t p_BeatLeaderId,
        std::function<void(bool, int, const std::string&, std::optional<int>)> p_Callback)
    {
        const std::string l_Url = ApiBaseUrl() + "players/lookup/beatleader/" + std::to_string(p_BeatLeaderId);
        HttpGet(l_Url, false, [p_BeatLeaderId, p_Callback = std::move(p_Callback)](bool p_Ok, int p_Status, const std::string& p_Reason, const std::string& p_Body, const std::vector<uint8_t>&) -> void {
            if (p_Status == 404)
            {
                p_Callback(true, p_Status, "", std::nullopt);
                return;
            }
            if (!p_Ok)
            {
                p_Callback(false, p_Status, "Failed to lookup player by BeatLeader ID " + std::to_string(p_BeatLeaderId) + ", status code: " + std::to_string(p_Status) + " (" + p_Reason + ")", std::nullopt);
                return;
            }

            rapidjson::Document l_Doc;
            l_Doc.Parse(p_Body.c_str(), p_Body.size());
            if (l_Doc.HasParseError() || l_Doc.IsNull())
            {
                p_Callback(false, p_Status, "Failed to parse player lookup response", std::nullopt);
                return;
            }
            if (l_Doc.IsNumber() || l_Doc.IsString())
                p_Callback(true, p_Status, "", static_cast<int>(ValueToInt(l_Doc, -1)));
            else
                p_Callback(true, p_Status, "", std::nullopt);
        });
    }

    void ApiGetPlayerExtended(int p_PlayerId,
        std::function<void(bool, int, const std::string&, std::optional<PlayerExtended>)> p_Callback)
    {
        const std::string l_Url = ApiBaseUrl() + "players/" + std::to_string(p_PlayerId) + "/extended";
        HttpGet(l_Url, false, [p_PlayerId, p_Callback = std::move(p_Callback)](bool p_Ok, int p_Status, const std::string& p_Reason, const std::string& p_Body, const std::vector<uint8_t>&) -> void {
            if (p_Status == 404)
            {
                p_Callback(true, p_Status, "", std::nullopt);
                return;
            }
            if (!p_Ok)
            {
                p_Callback(false, p_Status, "Failed to retrieve player extended with ID " + std::to_string(p_PlayerId) + ", status code: " + std::to_string(p_Status) + " (" + p_Reason + ")", std::nullopt);
                return;
            }
            rapidjson::Document l_Doc;
            l_Doc.Parse(p_Body.c_str(), p_Body.size());
            if (l_Doc.HasParseError() || !l_Doc.IsObject())
            {
                p_Callback(false, p_Status, "Failed to parse player response", std::nullopt);
                return;
            }
            p_Callback(true, p_Status, "", ParsePlayerExtended(l_Doc));
        });
    }

    void ApiGetGuildExtended(int p_GuildId,
        std::function<void(bool, int, const std::string&, std::optional<GuildExtended>)> p_Callback)
    {
        const std::string l_Url = ApiBaseUrl() + "guilds/" + std::to_string(p_GuildId) + "/extended";
        HttpGet(l_Url, false, [p_GuildId, p_Callback = std::move(p_Callback)](bool p_Ok, int p_Status, const std::string& p_Reason, const std::string& p_Body, const std::vector<uint8_t>&) -> void {
            if (p_Status == 404)
            {
                p_Callback(true, p_Status, "", std::nullopt);
                return;
            }
            if (!p_Ok)
            {
                p_Callback(false, p_Status, "Failed to retrieve guild with ID " + std::to_string(p_GuildId) + ", status code: " + std::to_string(p_Status) + " (" + p_Reason + ")", std::nullopt);
                return;
            }
            rapidjson::Document l_Doc;
            l_Doc.Parse(p_Body.c_str(), p_Body.size());
            if (l_Doc.HasParseError() || !l_Doc.IsObject())
            {
                p_Callback(false, p_Status, "Failed to parse guild response", std::nullopt);
                return;
            }
            p_Callback(true, p_Status, "", ParseGuildExtended(l_Doc));
        });
    }

    void ApiGetLevelStats(int p_PlayerId, int p_ContextId,
        std::function<void(bool, int, const std::string&, std::optional<std::vector<MemberLevelStat>>)> p_Callback)
    {
        const std::string l_Url = ApiBaseUrl() + "contexts/" + std::to_string(p_ContextId) + "/members/" + std::to_string(p_PlayerId) + "/level-stats";
        HttpGet(l_Url, false, [p_PlayerId, p_ContextId, p_Callback = std::move(p_Callback)](bool p_Ok, int p_Status, const std::string& p_Reason, const std::string& p_Body, const std::vector<uint8_t>&) -> void {
            if (!p_Ok)
            {
                p_Callback(false, p_Status, "Failed to retrieve level stats for player " + std::to_string(p_PlayerId) + " in context " + std::to_string(p_ContextId) + ": " + std::to_string(p_Status) + " (" + p_Reason + ")", std::nullopt);
                return;
            }
            rapidjson::Document l_Doc;
            l_Doc.Parse(p_Body.c_str(), p_Body.size());
            if (l_Doc.HasParseError() || !l_Doc.IsArray())
            {
                p_Callback(false, p_Status, "Failed to parse level stats response", std::nullopt);
                return;
            }
            std::vector<MemberLevelStat> l_Stats;
            for (const auto& l_Item : l_Doc.GetArray())
                l_Stats.push_back(ParseLevelStat(l_Item));
            p_Callback(true, p_Status, "", std::move(l_Stats));
        });
    }

    void ApiGetContextStats(int p_PlayerId, int p_ContextId,
        std::function<void(bool, int, const std::string&, std::optional<MemberContextStat>)> p_Callback)
    {
        const std::string l_Url = ApiBaseUrl() + "contexts/" + std::to_string(p_ContextId) + "/members/" + std::to_string(p_PlayerId) + "/context-stats";
        HttpGet(l_Url, false, [p_PlayerId, p_ContextId, p_Callback = std::move(p_Callback)](bool p_Ok, int p_Status, const std::string& p_Reason, const std::string& p_Body, const std::vector<uint8_t>&) -> void {
            if (p_Status == 404)
            {
                p_Callback(true, p_Status, "", std::nullopt);
                return;
            }
            if (!p_Ok)
            {
                p_Callback(false, p_Status, "Failed to retrieve context stats for player " + std::to_string(p_PlayerId) + " in context " + std::to_string(p_ContextId) + ": " + std::to_string(p_Status) + " (" + p_Reason + ")", std::nullopt);
                return;
            }
            rapidjson::Document l_Doc;
            l_Doc.Parse(p_Body.c_str(), p_Body.size());
            if (l_Doc.HasParseError() || !l_Doc.IsObject())
            {
                p_Callback(false, p_Status, "Failed to parse context stats response", std::nullopt);
                return;
            }
            p_Callback(true, p_Status, "", ParseContextStat(l_Doc));
        });
    }

    void ApiGetPlaylist(int p_LevelId,
        std::function<void(bool, int, const std::string&, std::optional<PlaylistData>)> p_Callback)
    {
        const std::string l_Url = ApiBaseUrl() + "levels/" + std::to_string(p_LevelId) + "/playlist?filter=None";
        HttpGet(l_Url, false, [p_LevelId, p_Callback = std::move(p_Callback)](bool p_Ok, int p_Status, const std::string& p_Reason, const std::string& p_Body, const std::vector<uint8_t>&) -> void {
            if (p_Status == 404)
            {
                p_Callback(true, p_Status, "", std::nullopt);
                return;
            }
            if (!p_Ok)
            {
                p_Callback(false, p_Status, "Failed to retrieve playlist for level with ID " + std::to_string(p_LevelId) + ", status code: " + std::to_string(p_Status) + " (" + p_Reason + ")", std::nullopt);
                return;
            }
            rapidjson::Document l_Doc;
            l_Doc.Parse(p_Body.c_str(), p_Body.size());
            if (l_Doc.HasParseError() || !l_Doc.IsObject())
            {
                p_Callback(false, p_Status, "Failed to parse playlist response", std::nullopt);
                return;
            }
            p_Callback(true, p_Status, "", ParsePlaylist(l_Doc));
        });
    }

    void ApiGetRankedMapsWithScores(int p_ContextId, int p_PlayerId, const std::string& p_Hash,
        std::function<void(bool, int, const std::string&, std::vector<RankedMapWithScores>)> p_Callback)
    {
        const std::string l_Url = ApiBaseUrl() + "contexts/" + std::to_string(p_ContextId) + "/ranked-maps/with-scores/" + std::to_string(p_PlayerId)
            + "?search=" + UrlEncode(p_Hash) + "&page=1&pageSize=8&order=Desc&sortBy=Id&matchAnyCategory=True";
        HttpGet(l_Url, false, [p_ContextId, p_PlayerId, p_Callback = std::move(p_Callback)](bool p_Ok, int p_Status, const std::string& p_Reason, const std::string& p_Body, const std::vector<uint8_t>&) -> void {
            if (!p_Ok)
            {
                p_Callback(false, p_Status, "Failed to retrieve ranked maps with point scores for context ID " + std::to_string(p_ContextId) + " and player " + std::to_string(p_PlayerId) + ", status code: " + std::to_string(p_Status) + " (" + p_Reason + ")", {});
                return;
            }
            rapidjson::Document l_Doc;
            l_Doc.Parse(p_Body.c_str(), p_Body.size());
            if (l_Doc.HasParseError() || !l_Doc.IsObject())
            {
                p_Callback(false, p_Status, "Failed to parse ranked maps response", {});
                return;
            }
            p_Callback(true, p_Status, "", ParseRankedMapsWithScores(l_Doc));
        });
    }

}
