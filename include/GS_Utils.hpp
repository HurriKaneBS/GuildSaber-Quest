#pragma once

#include "main.hpp"

#include <beatsaber-hook/shared/rapidjson/include/rapidjson/document.h>
#include <UnityEngine/Color.hpp>
#include <UnityEngine/Vector2.hpp>
#include <UnityEngine/Vector3.hpp>
#include <UnityEngine/Quaternion.hpp>
#include <TMPro/FontStyles.hpp>

#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace GS {

    // Logging
    void LogI(const std::string& p_Msg);
    void LogW(const std::string& p_Msg);
    void LogE(const std::string& p_Msg);

    // Runs a callback and logs any exception instead of letting it escape into IL2CPP
    template<class t_Functor>
    void TryGuarded(const char* p_Context, const t_Functor& p_Functor)
    {
        try
        {
            p_Functor();
        }
        catch (const std::exception& p_Exception)
        {
            LogE(std::string(p_Context) + ": " + p_Exception.what());
        }
        catch (...)
        {
            LogE(std::string(p_Context) + ": unknown exception");
        }
    }

    // Strings
    std::u16string U(std::string_view p_Str);
    std::string    S(std::u16string_view p_Str);
    std::string    Truncate(const std::string& p_Str, size_t p_MaxLen);
    std::string    FormatNumber2(double p_Value);   // C# "0.##"
    std::string    UrlEncode(std::string_view p_Str);
    std::string    ToLowerAscii(std::string_view p_Str);

    // Colors
    UnityEngine::Color Col(float p_R, float p_G, float p_B, float p_A = 1.0f);
    UnityEngine::Color FromArgb(int p_Argb);
    UnityEngine::Color WithAlpha(UnityEngine::Color p_Color, float p_Alpha);
    std::string        ColorToHexRGBA(UnityEngine::Color p_Color);

    // Text styles
    TMPro::FontStyles BoldItalicStyle();

    // Unity arrays
    ::Array<uint8_t>*  ArrayFromBytes(const uint8_t* p_Data, size_t p_Len);
    std::vector<uint8_t> BytesFromArray(::Array<uint8_t>* p_Array);

    // RapidJSON helpers (UTF-8 documents)
    const rapidjson::Value* JFind(const rapidjson::Value& p_Value, const char* p_Key);
    std::string             JStr(const rapidjson::Value& p_Value, const char* p_Key, const std::string& p_Default = {});
    int64_t                 JInt(const rapidjson::Value& p_Value, const char* p_Key, int64_t p_Default = 0);
    uint64_t                JUInt(const rapidjson::Value& p_Value, const char* p_Key, uint64_t p_Default = 0);
    double                  JDouble(const rapidjson::Value& p_Value, const char* p_Key, double p_Default = 0.0);
    bool                    JBool(const rapidjson::Value& p_Value, const char* p_Key, bool p_Default = false);
    bool                    JHas(const rapidjson::Value& p_Value, const char* p_Key);

    // Number parsing on a raw value (accepts numbers and numeric strings)
    int64_t  ValueToInt(const rapidjson::Value& p_Value, int64_t p_Default = 0);
    uint64_t ValueToUInt(const rapidjson::Value& p_Value, uint64_t p_Default = 0);
    double   ValueToDouble(const rapidjson::Value& p_Value, double p_Default = 0.0);

}
