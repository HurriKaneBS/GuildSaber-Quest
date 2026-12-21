#include "GS_Config.hpp"

#include <beatsaber-hook/shared/rapidjson/include/rapidjson/document.h>
#include <beatsaber-hook/shared/rapidjson/include/rapidjson/prettywriter.h>
#include <beatsaber-hook/shared/rapidjson/include/rapidjson/stringbuffer.h>

#include <filesystem>
#include <fstream>
#include <sstream>

namespace GS {

    GsConfig g_Config;

    static const char* kConfigPath = "/sdcard/ModData/com.beatgames.beatsaber/Configs/GuildSaber.json";

    static rapidjson::Value ColorToJson(UnityEngine::Color p_Color, rapidjson::Document::AllocatorType& p_Alloc)
    {
        rapidjson::Value l_Obj(rapidjson::kObjectType);
        l_Obj.AddMember("r", p_Color.r, p_Alloc);
        l_Obj.AddMember("g", p_Color.g, p_Alloc);
        l_Obj.AddMember("b", p_Color.b, p_Alloc);
        l_Obj.AddMember("a", p_Color.a, p_Alloc);
        return l_Obj;
    }
    static UnityEngine::Color ColorFromJson(const rapidjson::Value& p_Obj, UnityEngine::Color p_Default)
    {
        if (!p_Obj.IsObject())
            return p_Default;
        return UnityEngine::Color(
            static_cast<float>(JDouble(p_Obj, "r", p_Default.r)),
            static_cast<float>(JDouble(p_Obj, "g", p_Default.g)),
            static_cast<float>(JDouble(p_Obj, "b", p_Default.b)),
            static_cast<float>(JDouble(p_Obj, "a", p_Default.a))
        );
    }
    static rapidjson::Value Vec3ToJson(UnityEngine::Vector3 p_V, rapidjson::Document::AllocatorType& p_Alloc)
    {
        rapidjson::Value l_Obj(rapidjson::kObjectType);
        l_Obj.AddMember("x", p_V.x, p_Alloc);
        l_Obj.AddMember("y", p_V.y, p_Alloc);
        l_Obj.AddMember("z", p_V.z, p_Alloc);
        return l_Obj;
    }
    static UnityEngine::Vector3 Vec3FromJson(const rapidjson::Value& p_Obj, UnityEngine::Vector3 p_Default)
    {
        if (!p_Obj.IsObject())
            return p_Default;
        return UnityEngine::Vector3(
            static_cast<float>(JDouble(p_Obj, "x", p_Default.x)),
            static_cast<float>(JDouble(p_Obj, "y", p_Default.y)),
            static_cast<float>(JDouble(p_Obj, "z", p_Default.z))
        );
    }
    static rapidjson::Value QuatToJson(UnityEngine::Quaternion p_Q, rapidjson::Document::AllocatorType& p_Alloc)
    {
        rapidjson::Value l_Obj(rapidjson::kObjectType);
        l_Obj.AddMember("x", p_Q.x, p_Alloc);
        l_Obj.AddMember("y", p_Q.y, p_Alloc);
        l_Obj.AddMember("z", p_Q.z, p_Alloc);
        l_Obj.AddMember("w", p_Q.w, p_Alloc);
        return l_Obj;
    }
    static UnityEngine::Quaternion QuatFromJson(const rapidjson::Value& p_Obj, UnityEngine::Quaternion p_Default)
    {
        if (!p_Obj.IsObject())
            return p_Default;
        return UnityEngine::Quaternion(
            static_cast<float>(JDouble(p_Obj, "x", p_Default.x)),
            static_cast<float>(JDouble(p_Obj, "y", p_Default.y)),
            static_cast<float>(JDouble(p_Obj, "z", p_Default.z)),
            static_cast<float>(JDouble(p_Obj, "w", p_Default.w))
        );
    }

    CardTransformCfg DefaultMenuTransform()
    {
        CardTransformCfg l_Out;
        l_Out.position = UnityEngine::Vector3(0.0f, 0.02f, 1.0f);
        l_Out.rotation = UnityEngine::Quaternion::Euler(90.0f, 0.0f, 0.0f);
        return l_Out;
    }
    CardTransformCfg DefaultInSongTransform()
    {
        CardTransformCfg l_Out;
        l_Out.position = UnityEngine::Vector3(-2.8f, 0.45f, 0.0f);
        l_Out.rotation = UnityEngine::Quaternion::Euler(20.0f, 270.0f, 0.0f);
        return l_Out;
    }

    void PlayerCardConfigCfg::SetColorMode(EPlayerCardColorMode p_Mode)
    {
        if (p_Mode != EPlayerCardColorMode::Automatic && p_Mode != EPlayerCardColorMode::Solid && p_Mode != EPlayerCardColorMode::Gradient)
            p_Mode = EPlayerCardColorMode::Automatic;

        colorMode = p_Mode;
        colorSettings.useCustomColors = colorMode != EPlayerCardColorMode::Automatic;
        colorSettings.useGradient = colorMode == EPlayerCardColorMode::Gradient;
    }
    void PlayerCardConfigCfg::Migrate()
    {
        switch (schemaVersion)
        {
            case 0:
                if (!colorSettings.useCustomColors)
                    SetColorMode(EPlayerCardColorMode::Automatic);
                else if (colorSettings.useGradient)
                    SetColorMode(EPlayerCardColorMode::Gradient);
                else
                    SetColorMode(EPlayerCardColorMode::Solid);
                schemaVersion = 1;
                break;
            default:
                break;
        }
    }

    static void ApplyDefaults(GsConfig& p_Config)
    {
        const UnityEngine::Color l_White = Col(1.0f, 1.0f, 1.0f, 1.0f);

        p_Config.enabled = true;
        p_Config.apiEnv = EApiEnv::Dev;
        p_Config.guildId = -1;
        p_Config.contextId = -1;
        p_Config.rankedMapStatsEnabled = true;

        auto& l_PC = p_Config.playerCard;
        l_PC.colorSettings.useCustomColors = false;
        l_PC.colorSettings.useGradient = false;
        l_PC.colorSettings.mainCardColor = l_White;
        l_PC.colorSettings.gradientColor0 = l_White;
        l_PC.colorSettings.gradientColor1 = l_White;
        l_PC.timerConfig.playDurationSec = 0;
        l_PC.timerConfig.day = -1;
        l_PC.menuTransform = DefaultMenuTransform();
        l_PC.inSongTransform = DefaultInSongTransform();
        l_PC.enabled = true;
        l_PC.schemaVersion = 0;
        l_PC.colorMode = EPlayerCardColorMode::Automatic;
        l_PC.categoryLevelViewEnabled = true;
        l_PC.showHandle = false;
    }

    void ConfigLoad()
    {
        ApplyDefaults(g_Config);

        std::ifstream l_File(kConfigPath);
        if (!l_File.is_open())
        {
            LogI("No config file found, using defaults");
            return;
        }

        std::stringstream l_Buffer;
        l_Buffer << l_File.rdbuf();
        const std::string l_Text = l_Buffer.str();
        if (l_Text.empty())
            return;

        rapidjson::Document l_Doc;
        l_Doc.Parse(l_Text.c_str(), l_Text.size());
        if (l_Doc.HasParseError() || !l_Doc.IsObject())
        {
            LogW("Failed to parse config file, using defaults");
            return;
        }

        const auto& l_Root = l_Doc;
        g_Config.enabled = JBool(l_Root, "enabled", g_Config.enabled);
        g_Config.apiEnv = static_cast<EApiEnv>(JInt(l_Root, "apiEnv", static_cast<int>(g_Config.apiEnv)));
        if (g_Config.apiEnv != EApiEnv::Prod && g_Config.apiEnv != EApiEnv::Dev)
            g_Config.apiEnv = EApiEnv::Dev;
        g_Config.guildId = static_cast<int>(JInt(l_Root, "guildId", g_Config.guildId));
        g_Config.contextId = static_cast<int>(JInt(l_Root, "contextId", g_Config.contextId));
        g_Config.rankedMapStatsEnabled = JBool(l_Root, "rankedMapStatsEnabled", g_Config.rankedMapStatsEnabled);

        if (auto l_PcObj = JFind(l_Root, "playerCard"); l_PcObj && l_PcObj->IsObject())
        {
            const auto& l_PC = *l_PcObj;
            auto& l_Target = g_Config.playerCard;

            l_Target.enabled = JBool(l_PC, "enabled", l_Target.enabled);
            l_Target.schemaVersion = static_cast<int>(JInt(l_PC, "schemaVersion", l_Target.schemaVersion));
            l_Target.categoryLevelViewEnabled = JBool(l_PC, "categoryLevelViewEnabled", l_Target.categoryLevelViewEnabled);
            l_Target.showHandle = JBool(l_PC, "showHandle", l_Target.showHandle);

            const int l_ColorMode = static_cast<int>(JInt(l_PC, "colorMode", static_cast<int>(l_Target.colorMode)));
            l_Target.colorMode = static_cast<EPlayerCardColorMode>(l_ColorMode);
            if (l_Target.colorMode != EPlayerCardColorMode::Automatic && l_Target.colorMode != EPlayerCardColorMode::Solid && l_Target.colorMode != EPlayerCardColorMode::Gradient)
                l_Target.colorMode = EPlayerCardColorMode::Automatic;

            if (auto l_CS = JFind(l_PC, "colorSettings"); l_CS && l_CS->IsObject())
            {
                l_Target.colorSettings.useCustomColors = JBool(*l_CS, "useCustomColors", l_Target.colorSettings.useCustomColors);
                l_Target.colorSettings.useGradient = JBool(*l_CS, "useGradient", l_Target.colorSettings.useGradient);
                if (auto l_C = JFind(*l_CS, "mainCardColor"); l_C && l_C->IsObject())
                    l_Target.colorSettings.mainCardColor = ColorFromJson(*l_C, l_Target.colorSettings.mainCardColor);
                if (auto l_C = JFind(*l_CS, "gradientColor0"); l_C && l_C->IsObject())
                    l_Target.colorSettings.gradientColor0 = ColorFromJson(*l_C, l_Target.colorSettings.gradientColor0);
                if (auto l_C = JFind(*l_CS, "gradientColor1"); l_C && l_C->IsObject())
                    l_Target.colorSettings.gradientColor1 = ColorFromJson(*l_C, l_Target.colorSettings.gradientColor1);
            }
            if (auto l_TC = JFind(l_PC, "timerConfig"); l_TC && l_TC->IsObject())
            {
                l_Target.timerConfig.playDurationSec = JInt(*l_TC, "playDurationSec", l_Target.timerConfig.playDurationSec);
                l_Target.timerConfig.day = static_cast<int>(JInt(*l_TC, "day", l_Target.timerConfig.day));
            }
            if (auto l_Transforms = JFind(l_PC, "transforms"); l_Transforms && l_Transforms->IsObject())
            {
                if (auto l_Menu = JFind(*l_Transforms, "menu"); l_Menu && l_Menu->IsObject())
                {
                    if (auto l_Pos = JFind(*l_Menu, "position"); l_Pos && l_Pos->IsObject())
                        l_Target.menuTransform.position = Vec3FromJson(*l_Pos, l_Target.menuTransform.position);
                    if (auto l_Rot = JFind(*l_Menu, "rotation"); l_Rot && l_Rot->IsObject())
                        l_Target.menuTransform.rotation = QuatFromJson(*l_Rot, l_Target.menuTransform.rotation);
                }
                if (auto l_InSong = JFind(*l_Transforms, "inSong"); l_InSong && l_InSong->IsObject())
                {
                    if (auto l_Pos = JFind(*l_InSong, "position"); l_Pos && l_Pos->IsObject())
                        l_Target.inSongTransform.position = Vec3FromJson(*l_Pos, l_Target.inSongTransform.position);
                    if (auto l_Rot = JFind(*l_InSong, "rotation"); l_Rot && l_Rot->IsObject())
                        l_Target.inSongTransform.rotation = QuatFromJson(*l_Rot, l_Target.inSongTransform.rotation);
                }
            }
        }

        LogI("Config loaded");
    }

    void ConfigSave()
    {
        rapidjson::Document l_Doc;
        l_Doc.SetObject();
        auto& l_Alloc = l_Doc.GetAllocator();

        l_Doc.AddMember("enabled", g_Config.enabled, l_Alloc);
        l_Doc.AddMember("apiEnv", static_cast<int>(g_Config.apiEnv), l_Alloc);
        l_Doc.AddMember("guildId", g_Config.guildId, l_Alloc);
        l_Doc.AddMember("contextId", g_Config.contextId, l_Alloc);
        l_Doc.AddMember("rankedMapStatsEnabled", g_Config.rankedMapStatsEnabled, l_Alloc);

        const auto& l_PC = g_Config.playerCard;
        rapidjson::Value l_PcObj(rapidjson::kObjectType);
        l_PcObj.AddMember("enabled", l_PC.enabled, l_Alloc);
        l_PcObj.AddMember("schemaVersion", l_PC.schemaVersion, l_Alloc);
        l_PcObj.AddMember("colorMode", static_cast<int>(l_PC.colorMode), l_Alloc);
        l_PcObj.AddMember("categoryLevelViewEnabled", l_PC.categoryLevelViewEnabled, l_Alloc);
        l_PcObj.AddMember("showHandle", l_PC.showHandle, l_Alloc);

        rapidjson::Value l_CS(rapidjson::kObjectType);
        l_CS.AddMember("useCustomColors", l_PC.colorSettings.useCustomColors, l_Alloc);
        l_CS.AddMember("useGradient", l_PC.colorSettings.useGradient, l_Alloc);
        l_CS.AddMember("mainCardColor", ColorToJson(l_PC.colorSettings.mainCardColor, l_Alloc), l_Alloc);
        l_CS.AddMember("gradientColor0", ColorToJson(l_PC.colorSettings.gradientColor0, l_Alloc), l_Alloc);
        l_CS.AddMember("gradientColor1", ColorToJson(l_PC.colorSettings.gradientColor1, l_Alloc), l_Alloc);
        l_PcObj.AddMember("colorSettings", l_CS, l_Alloc);

        rapidjson::Value l_TC(rapidjson::kObjectType);
        l_TC.AddMember("playDurationSec", static_cast<int64_t>(l_PC.timerConfig.playDurationSec), l_Alloc);
        l_TC.AddMember("day", l_PC.timerConfig.day, l_Alloc);
        l_PcObj.AddMember("timerConfig", l_TC, l_Alloc);

        rapidjson::Value l_Transforms(rapidjson::kObjectType);
        rapidjson::Value l_Menu(rapidjson::kObjectType);
        l_Menu.AddMember("position", Vec3ToJson(l_PC.menuTransform.position, l_Alloc), l_Alloc);
        l_Menu.AddMember("rotation", QuatToJson(l_PC.menuTransform.rotation, l_Alloc), l_Alloc);
        l_Transforms.AddMember("menu", l_Menu, l_Alloc);
        rapidjson::Value l_InSong(rapidjson::kObjectType);
        l_InSong.AddMember("position", Vec3ToJson(l_PC.inSongTransform.position, l_Alloc), l_Alloc);
        l_InSong.AddMember("rotation", QuatToJson(l_PC.inSongTransform.rotation, l_Alloc), l_Alloc);
        l_Transforms.AddMember("inSong", l_InSong, l_Alloc);
        l_PcObj.AddMember("transforms", l_Transforms, l_Alloc);

        l_Doc.AddMember("playerCard", l_PcObj, l_Alloc);

        rapidjson::StringBuffer l_Buf;
        rapidjson::PrettyWriter<rapidjson::StringBuffer> l_Writer(l_Buf);
        l_Doc.Accept(l_Writer);

        std::error_code l_Ec;
        std::filesystem::create_directories("/sdcard/ModData/com.beatgames.beatsaber/Configs", l_Ec);

        std::ofstream l_File(kConfigPath, std::ios::binary | std::ios::trunc);
        if (!l_File.is_open())
        {
            LogW("Failed to open config file for writing");
            return;
        }
        l_File.write(l_Buf.GetString(), static_cast<std::streamsize>(l_Buf.GetSize()));
    }

}
