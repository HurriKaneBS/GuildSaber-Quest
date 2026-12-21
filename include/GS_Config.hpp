#pragma once

#include "GS_Utils.hpp"

namespace GS {

    enum class EApiEnv : int
    {
        Prod = 0,
        Dev  = 1,
    };

    enum class EPlayerCardColorMode : int
    {
        Automatic = 0,
        Solid     = 1,
        Gradient  = 2,
    };

    struct CardTransformCfg
    {
        UnityEngine::Vector3    position;
        UnityEngine::Quaternion rotation;
    };

    struct CardColorSettings
    {
        bool                useCustomColors = false;
        bool                useGradient      = false;
        UnityEngine::Color  mainCardColor;
        UnityEngine::Color  gradientColor0;
        UnityEngine::Color  gradientColor1;
    };

    struct CardTimerConfig
    {
        long long playDurationSec = 0;
        int       day             = -1;
    };

    struct PlayerCardConfigCfg
    {
        CardColorSettings colorSettings;
        CardTimerConfig   timerConfig;
        CardTransformCfg  menuTransform;
        CardTransformCfg  inSongTransform;
        bool              enabled                   = true;
        int               schemaVersion             = 0;
        EPlayerCardColorMode colorMode              = EPlayerCardColorMode::Automatic;
        bool              categoryLevelViewEnabled  = true;
        bool              showHandle                = false;

        void Migrate();
        void SetColorMode(EPlayerCardColorMode p_Mode);
    };

    struct GsConfig
    {
        bool                enabled                = true;
        EApiEnv             apiEnv                 = EApiEnv::Dev;
        int                 guildId                = -1;
        int                 contextId              = -1;
        PlayerCardConfigCfg playerCard;
        bool                rankedMapStatsEnabled  = true;
    };

    extern GsConfig g_Config;

    CardTransformCfg DefaultMenuTransform();
    CardTransformCfg DefaultInSongTransform();

    void ConfigLoad();
    void ConfigSave();

}
