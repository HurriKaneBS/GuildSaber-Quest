#include "GS_Utils.hpp"

#include <CP_SDK/Utils/Internals/Il2cpp_string.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace GS {

    void LogI(const std::string& p_Msg)
    {
        PaperLogger.info("[GuildSaber] {}", p_Msg);
    }
    void LogW(const std::string& p_Msg)
    {
        PaperLogger.warn("[GuildSaber] {}", p_Msg);
    }
    void LogE(const std::string& p_Msg)
    {
        PaperLogger.error("[GuildSaber] {}", p_Msg);
    }

    std::u16string U(std::string_view p_Str)
    {
        return CP_SDK::Utils::StrToU16Str(p_Str);
    }
    std::string S(std::u16string_view p_Str)
    {
        return CP_SDK::Utils::U16StrToStr(p_Str);
    }

    std::string Truncate(const std::string& p_Str, size_t p_MaxLen)
    {
        if (p_Str.size() <= p_MaxLen)
            return p_Str;
        if (p_MaxLen <= 2)
            return p_Str.substr(0, p_MaxLen);
        return p_Str.substr(0, p_MaxLen - 2) + "..";
    }

    std::string FormatNumber2(double p_Value)
    {
        if (std::isnan(p_Value) || std::isinf(p_Value))
            return "0";

        const bool l_Neg = p_Value < 0.0;
        double l_Abs = std::fabs(p_Value);
        l_Abs = std::floor(l_Abs * 100.0 + 0.5 + 1e-9) / 100.0;

        char l_Buf[64];
        std::snprintf(l_Buf, sizeof(l_Buf), "%.2f", l_Abs);

        std::string l_Out(l_Buf);
        if (l_Out.find('.') != std::string::npos)
        {
            while (!l_Out.empty() && l_Out.back() == '0')
                l_Out.pop_back();
            if (!l_Out.empty() && l_Out.back() == '.')
                l_Out.pop_back();
        }
        if (l_Out.empty())
            l_Out = "0";
        if (l_Neg && l_Out != "0")
            l_Out = "-" + l_Out;
        return l_Out;
    }

    std::string UrlEncode(std::string_view p_Str)
    {
        static const char* l_Hex = "0123456789ABCDEF";
        std::string l_Out;
        l_Out.reserve(p_Str.size());
        for (unsigned char l_C : p_Str)
        {
            if ((l_C >= 'a' && l_C <= 'z') || (l_C >= 'A' && l_C <= 'Z') || (l_C >= '0' && l_C <= '9')
                || l_C == '-' || l_C == '_' || l_C == '.' || l_C == '~')
            {
                l_Out.push_back(static_cast<char>(l_C));
            }
            else
            {
                l_Out.push_back('%');
                l_Out.push_back(l_Hex[(l_C >> 4) & 0xF]);
                l_Out.push_back(l_Hex[l_C & 0xF]);
            }
        }
        return l_Out;
    }

    std::string ToLowerAscii(std::string_view p_Str)
    {
        std::string l_Out(p_Str);
        std::transform(l_Out.begin(), l_Out.end(), l_Out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return l_Out;
    }

    UnityEngine::Color Col(float p_R, float p_G, float p_B, float p_A)
    {
        return UnityEngine::Color(p_R, p_G, p_B, p_A);
    }
    UnityEngine::Color FromArgb(int p_Argb)
    {
        const float r = static_cast<float>((p_Argb >> 16) & 0xFF) / 255.0f;
        const float g = static_cast<float>((p_Argb >> 8) & 0xFF) / 255.0f;
        const float b = static_cast<float>(p_Argb & 0xFF) / 255.0f;
        return UnityEngine::Color(r, g, b, 1.0f);
    }
    UnityEngine::Color WithAlpha(UnityEngine::Color p_Color, float p_Alpha)
    {
        p_Color.a = p_Alpha;
        return p_Color;
    }
    std::string ColorToHexRGBA(UnityEngine::Color p_Color)
    {
        auto l_ToByte = [](float v) -> int {
            int i = static_cast<int>(std::lround(v * 255.0f));
            return std::clamp(i, 0, 255);
        };
        char l_Buf[16];
        std::snprintf(l_Buf, sizeof(l_Buf), "%02X%02X%02X%02X", l_ToByte(p_Color.r), l_ToByte(p_Color.g), l_ToByte(p_Color.b), l_ToByte(p_Color.a));
        return std::string(l_Buf);
    }

    TMPro::FontStyles BoldItalicStyle()
    {
        return TMPro::FontStyles(static_cast<int32_t>(TMPro::FontStyles::Bold.value__) | static_cast<int32_t>(TMPro::FontStyles::Italic.value__));
    }

    ::Array<uint8_t>* ArrayFromBytes(const uint8_t* p_Data, size_t p_Len)
    {
        auto l_Array = ::Array<uint8_t>::NewLength(static_cast<int>(p_Len));
        if (l_Array && p_Data && p_Len > 0)
            std::memcpy(l_Array->_values, p_Data, p_Len);
        return l_Array;
    }
    std::vector<uint8_t> BytesFromArray(::Array<uint8_t>* p_Array)
    {
        std::vector<uint8_t> l_Out;
        if (!p_Array)
            return l_Out;
        const int l_Len = p_Array->get_Length();
        if (l_Len <= 0)
            return l_Out;
        l_Out.assign(p_Array->_values, p_Array->_values + l_Len);
        return l_Out;
    }

    const rapidjson::Value* JFind(const rapidjson::Value& p_Value, const char* p_Key)
    {
        if (!p_Value.IsObject())
            return nullptr;
        auto l_It = p_Value.FindMember(p_Key);
        if (l_It == p_Value.MemberEnd())
            return nullptr;
        return &l_It->value;
    }
    bool JHas(const rapidjson::Value& p_Value, const char* p_Key)
    {
        auto l_V = JFind(p_Value, p_Key);
        return l_V && !l_V->IsNull();
    }
    std::string JStr(const rapidjson::Value& p_Value, const char* p_Key, const std::string& p_Default)
    {
        auto l_V = JFind(p_Value, p_Key);
        if (!l_V || l_V->IsNull())
            return p_Default;
        if (l_V->IsString())
            return std::string(l_V->GetString(), l_V->GetStringLength());
        return p_Default;
    }
    int64_t JInt(const rapidjson::Value& p_Value, const char* p_Key, int64_t p_Default)
    {
        auto l_V = JFind(p_Value, p_Key);
        if (!l_V)
            return p_Default;
        return ValueToInt(*l_V, p_Default);
    }
    uint64_t JUInt(const rapidjson::Value& p_Value, const char* p_Key, uint64_t p_Default)
    {
        auto l_V = JFind(p_Value, p_Key);
        if (!l_V)
            return p_Default;
        return ValueToUInt(*l_V, p_Default);
    }
    double JDouble(const rapidjson::Value& p_Value, const char* p_Key, double p_Default)
    {
        auto l_V = JFind(p_Value, p_Key);
        if (!l_V)
            return p_Default;
        return ValueToDouble(*l_V, p_Default);
    }
    bool JBool(const rapidjson::Value& p_Value, const char* p_Key, bool p_Default)
    {
        auto l_V = JFind(p_Value, p_Key);
        if (!l_V || !l_V->IsBool())
            return p_Default;
        return l_V->GetBool();
    }

    int64_t ValueToInt(const rapidjson::Value& p_Value, int64_t p_Default)
    {
        if (p_Value.IsInt64())
            return p_Value.GetInt64();
        if (p_Value.IsNumber())
            return static_cast<int64_t>(p_Value.GetDouble());
        if (p_Value.IsString())
            return std::strtoll(p_Value.GetString(), nullptr, 10);
        return p_Default;
    }
    uint64_t ValueToUInt(const rapidjson::Value& p_Value, uint64_t p_Default)
    {
        if (p_Value.IsUint64())
            return p_Value.GetUint64();
        if (p_Value.IsNumber())
            return static_cast<uint64_t>(p_Value.GetDouble());
        if (p_Value.IsString())
            return std::strtoull(p_Value.GetString(), nullptr, 10);
        return p_Default;
    }
    double ValueToDouble(const rapidjson::Value& p_Value, double p_Default)
    {
        if (p_Value.IsNumber())
            return p_Value.GetDouble();
        if (p_Value.IsString())
            return std::strtod(p_Value.GetString(), nullptr);
        return p_Default;
    }

}
