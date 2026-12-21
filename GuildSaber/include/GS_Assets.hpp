#pragma once

#include "GS_Utils.hpp"

#include <UnityEngine/Sprite.hpp>
#include <UnityEngine/Texture2D.hpp>

#include <CP_SDK/Utils/MonoPtr.hpp>

#include <map>
#include <string>
#include <vector>

namespace GS {

    class Resources
    {
        public:
            static Resources& Instance();

            void EnsureLoaded();

            UnityEngine::Texture2D* WhiteLogo();
            UnityEngine::Sprite*    WhiteLogoSprite();
            UnityEngine::Sprite*    PlasticSprite();
            UnityEngine::Sprite*    SilverSprite();
            UnityEngine::Sprite*    GoldSprite();
            UnityEngine::Sprite*    DiamondSprite();
            UnityEngine::Sprite*    RubySprite();
            UnityEngine::Sprite*    CheckMarkSprite();
            UnityEngine::Sprite*    DenyMarkSprite();
            UnityEngine::Sprite*    QuestionMarkSprite();
            UnityEngine::Sprite*    CheckShieldSprite();
            UnityEngine::Sprite*    DenyShieldSprite();
            UnityEngine::Sprite*    DownArrowSprite();
            UnityEngine::Sprite*    FolderSprite();

        private:
            bool m_Loaded = false;

            CP_SDK::Utils::MonoPtr<UnityEngine::Texture2D> m_WhiteLogo;
            CP_SDK::Utils::MonoPtr<UnityEngine::Texture2D> m_Plastic;
            CP_SDK::Utils::MonoPtr<UnityEngine::Texture2D> m_Silver;
            CP_SDK::Utils::MonoPtr<UnityEngine::Texture2D> m_Gold;
            CP_SDK::Utils::MonoPtr<UnityEngine::Texture2D> m_Diamond;
            CP_SDK::Utils::MonoPtr<UnityEngine::Texture2D> m_Ruby;
            CP_SDK::Utils::MonoPtr<UnityEngine::Texture2D> m_CheckMark;
            CP_SDK::Utils::MonoPtr<UnityEngine::Texture2D> m_DenyMark;
            CP_SDK::Utils::MonoPtr<UnityEngine::Texture2D> m_QuestionMark;
            CP_SDK::Utils::MonoPtr<UnityEngine::Texture2D> m_CheckShield;
            CP_SDK::Utils::MonoPtr<UnityEngine::Texture2D> m_DenyShield;
            CP_SDK::Utils::MonoPtr<UnityEngine::Texture2D> m_DownArrow;
            CP_SDK::Utils::MonoPtr<UnityEngine::Texture2D> m_Folder;

            CP_SDK::Utils::MonoPtr<UnityEngine::Sprite> m_WhiteLogoSprite;
            CP_SDK::Utils::MonoPtr<UnityEngine::Sprite> m_PlasticSprite;
            CP_SDK::Utils::MonoPtr<UnityEngine::Sprite> m_SilverSprite;
            CP_SDK::Utils::MonoPtr<UnityEngine::Sprite> m_GoldSprite;
            CP_SDK::Utils::MonoPtr<UnityEngine::Sprite> m_DiamondSprite;
            CP_SDK::Utils::MonoPtr<UnityEngine::Sprite> m_RubySprite;
            CP_SDK::Utils::MonoPtr<UnityEngine::Sprite> m_CheckMarkSprite;
            CP_SDK::Utils::MonoPtr<UnityEngine::Sprite> m_DenyMarkSprite;
            CP_SDK::Utils::MonoPtr<UnityEngine::Sprite> m_QuestionMarkSprite;
            CP_SDK::Utils::MonoPtr<UnityEngine::Sprite> m_CheckShieldSprite;
            CP_SDK::Utils::MonoPtr<UnityEngine::Sprite> m_DenyShieldSprite;
            CP_SDK::Utils::MonoPtr<UnityEngine::Sprite> m_DownArrowSprite;
            CP_SDK::Utils::MonoPtr<UnityEngine::Sprite> m_FolderSprite;

            void Load(CP_SDK::Utils::MonoPtr<UnityEngine::Texture2D>& p_Texture, CP_SDK::Utils::MonoPtr<UnityEngine::Sprite>& p_Sprite, const uint8_t* p_Data, size_t p_Len);
    };

    // Creates (or returns cached) Sprite for the given Texture2D (pivot bottom-left, ppu 100)
    UnityEngine::Sprite* GetSpriteForTexture(UnityEngine::Texture2D* p_Texture);

    // Image cache (keys as in the PCVR mod)
    std::string GuildIconKey(int p_GuildId);
    std::string CategoryIconKey(int p_CategoryId);
    std::string PlayerAvatarKey(int p_PlayerId, const std::string& p_AvatarUrl);

    // Fetches/caches a texture. Callback on main thread; may be nullptr.
    void GetOrFetchImage(const std::string& p_Key, const std::string& p_Url, bool p_Round,
        std::function<void(UnityEngine::Texture2D*)> p_Callback);
    void GetOrFetchGuildIcon(int p_GuildId, std::function<void(UnityEngine::Texture2D*)> p_Callback);
    void GetOrFetchCategoryIcon(int p_CategoryId, std::function<void(UnityEngine::Texture2D*)> p_Callback);
    void GetOrFetchPlayerAvatar(int p_PlayerId, const std::string& p_AvatarUrl, std::function<void(UnityEngine::Texture2D*)> p_Callback);
    UnityEngine::Texture2D* GetCachedImage(const std::string& p_Key);

}
