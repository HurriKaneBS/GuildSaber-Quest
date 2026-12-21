#include "GS_Assets.hpp"
#include "GS_AssetsData.hpp"
#include "GS_Api.hpp"

#include <CP_SDK/Unity/SpriteU.hpp>
#include <CP_SDK/Unity/Texture2DU.hpp>
#include <CP_SDK/Unity/MTMainThreadInvoker.hpp>

#include <UnityEngine/Rect.hpp>
#include <UnityEngine/TextureFormat.hpp>

#include <cmath>
#include <map>
#include <vector>

namespace GS {

    Resources& Resources::Instance()
    {
        static Resources s_Instance;
        return s_Instance;
    }

    void Resources::Load(CP_SDK::Utils::MonoPtr<UnityEngine::Texture2D>& p_Texture, CP_SDK::Utils::MonoPtr<UnityEngine::Sprite>& p_Sprite, const uint8_t* p_Data, size_t p_Len)
    {
        auto l_Array = ArrayFromBytes(p_Data, p_Len);
        auto* l_Texture = CP_SDK::Unity::Texture2DU::CreateFromRaw(l_Array);
        if (l_Texture)
        {
            p_Texture = l_Texture;
            p_Sprite = CP_SDK::Unity::SpriteU::CreateFromTexture(l_Texture);
        }
    }

    void Resources::EnsureLoaded()
    {
        if (m_Loaded)
            return;
        m_Loaded = true;

        Load(m_WhiteLogo, m_WhiteLogoSprite, AssetsData::GS_White_png, AssetsData::GS_White_png_len);
        Load(m_Plastic, m_PlasticSprite, AssetsData::Plastic_png, AssetsData::Plastic_png_len);
        Load(m_Silver, m_SilverSprite, AssetsData::Silver_png, AssetsData::Silver_png_len);
        Load(m_Gold, m_GoldSprite, AssetsData::Gold_png, AssetsData::Gold_png_len);
        Load(m_Diamond, m_DiamondSprite, AssetsData::Diamond_png, AssetsData::Diamond_png_len);
        Load(m_Ruby, m_RubySprite, AssetsData::Ruby_png, AssetsData::Ruby_png_len);
        Load(m_CheckMark, m_CheckMarkSprite, AssetsData::CheckMark_png, AssetsData::CheckMark_png_len);
        Load(m_DenyMark, m_DenyMarkSprite, AssetsData::DenyMark_png, AssetsData::DenyMark_png_len);
        Load(m_QuestionMark, m_QuestionMarkSprite, AssetsData::QuestionMark_png, AssetsData::QuestionMark_png_len);
        Load(m_CheckShield, m_CheckShieldSprite, AssetsData::CheckShield_png, AssetsData::CheckShield_png_len);
        Load(m_DenyShield, m_DenyShieldSprite, AssetsData::DenyShield_png, AssetsData::DenyShield_png_len);
        Load(m_DownArrow, m_DownArrowSprite, AssetsData::DownArrow_png, AssetsData::DownArrow_png_len);
        Load(m_Folder, m_FolderSprite, AssetsData::Folder_png, AssetsData::Folder_png_len);
    }

    UnityEngine::Texture2D* Resources::WhiteLogo()       { EnsureLoaded(); return m_WhiteLogo.Ptr(); }
    UnityEngine::Sprite*    Resources::WhiteLogoSprite() { EnsureLoaded(); return m_WhiteLogoSprite.Ptr(); }
    UnityEngine::Sprite*    Resources::PlasticSprite()   { EnsureLoaded(); return m_PlasticSprite.Ptr(); }
    UnityEngine::Sprite*    Resources::SilverSprite()    { EnsureLoaded(); return m_SilverSprite.Ptr(); }
    UnityEngine::Sprite*    Resources::GoldSprite()      { EnsureLoaded(); return m_GoldSprite.Ptr(); }
    UnityEngine::Sprite*    Resources::DiamondSprite()   { EnsureLoaded(); return m_DiamondSprite.Ptr(); }
    UnityEngine::Sprite*    Resources::RubySprite()      { EnsureLoaded(); return m_RubySprite.Ptr(); }
    UnityEngine::Sprite*    Resources::CheckMarkSprite() { EnsureLoaded(); return m_CheckMarkSprite.Ptr(); }
    UnityEngine::Sprite*    Resources::DenyMarkSprite()  { EnsureLoaded(); return m_DenyMarkSprite.Ptr(); }
    UnityEngine::Sprite*    Resources::QuestionMarkSprite() { EnsureLoaded(); return m_QuestionMarkSprite.Ptr(); }
    UnityEngine::Sprite*    Resources::CheckShieldSprite()  { EnsureLoaded(); return m_CheckShieldSprite.Ptr(); }
    UnityEngine::Sprite*    Resources::DenyShieldSprite()   { EnsureLoaded(); return m_DenyShieldSprite.Ptr(); }
    UnityEngine::Sprite*    Resources::DownArrowSprite()    { EnsureLoaded(); return m_DownArrowSprite.Ptr(); }
    UnityEngine::Sprite*    Resources::FolderSprite()       { EnsureLoaded(); return m_FolderSprite.Ptr(); }

    ////////////////////////////////////////////////////////////////////////////
    // Sprites
    ////////////////////////////////////////////////////////////////////////////

    static std::map<UnityEngine::Texture2D*, CP_SDK::Utils::MonoPtr<UnityEngine::Sprite>> s_Sprites;

    UnityEngine::Sprite* GetSpriteForTexture(UnityEngine::Texture2D* p_Texture)
    {
        if (!p_Texture)
            return nullptr;

        auto l_It = s_Sprites.find(p_Texture);
        if (l_It != s_Sprites.end() && l_It->second)
            return l_It->second.Ptr();

        auto l_Sprite = CP_SDK::Unity::SpriteU::CreateFromTexture(p_Texture);
        if (l_Sprite)
            s_Sprites[p_Texture] = l_Sprite;
        return l_Sprite;
    }

    ////////////////////////////////////////////////////////////////////////////
    // Image cache
    ////////////////////////////////////////////////////////////////////////////

    struct ImageEntry
    {
        CP_SDK::Utils::MonoPtr<UnityEngine::Texture2D> texture;
        bool resolved = false;
        std::vector<std::function<void(UnityEngine::Texture2D*)>> waiters;
    };

    static std::map<std::string, ImageEntry> s_ImageCache;

    std::string GuildIconKey(int p_GuildId)
    {
        return "rounded-guild-icon:" + std::to_string(p_GuildId);
    }
    std::string CategoryIconKey(int p_CategoryId)
    {
        return "rounded-category-icon:" + std::to_string(p_CategoryId);
    }
    std::string PlayerAvatarKey(int p_PlayerId, const std::string& p_AvatarUrl)
    {
        return "player-avatar:" + std::to_string(p_PlayerId) + ":" + p_AvatarUrl;
    }

    UnityEngine::Texture2D* GetCachedImage(const std::string& p_Key)
    {
        auto l_It = s_ImageCache.find(p_Key);
        if (l_It == s_ImageCache.end() || !l_It->second.resolved)
            return nullptr;
        return l_It->second.texture.Ptr();
    }

    static UnityEngine::Texture2D* MakeRoundedTexture(UnityEngine::Texture2D* p_Origin, float p_Radius)
    {
        if (!p_Origin)
            return nullptr;

        const int l_Width = p_Origin->get_width();
        const int l_Height = p_Origin->get_height();

        auto l_PixelsW = p_Origin->GetPixels();
        ::Array<UnityEngine::Color>* l_Pixels = static_cast<::Array<UnityEngine::Color>*>(l_PixelsW);
        if (!l_Pixels)
            return p_Origin;

        auto l_Copy = UnityEngine::Texture2D::New_ctor(l_Width, l_Height, UnityEngine::TextureFormat::RGBA32, false);
        if (!l_Copy)
            return p_Origin;

        auto l_Clear = [l_Pixels, l_Width](int p_X, int p_Y) -> void {
            if (p_X < 0 || p_Y < 0 || p_X >= l_Width)
                return;
            const int l_Index = p_Y * l_Width + p_X;
            l_Pixels->_values[l_Index] = Col(0.0f, 0.0f, 0.0f, 0.0f);
        };

        for (int l_Corner = 0; l_Corner < 4; ++l_Corner)
        {
            for (int l_X = 0; l_X < p_Radius; ++l_X)
            {
                for (int l_Y = 0; l_Y < p_Radius; ++l_Y)
                {
                    float l_PointX = 0.0f, l_PointY = 0.0f;
                    float l_CenterX = 0.0f, l_CenterY = 0.0f;
                    switch (l_Corner)
                    {
                        case 0: l_PointX = static_cast<float>(l_X); l_PointY = static_cast<float>(l_Y); l_CenterX = p_Radius; l_CenterY = p_Radius; break;
                        case 1: l_PointX = static_cast<float>(l_X) + (l_Width - p_Radius); l_PointY = static_cast<float>(l_Y); l_CenterX = l_Width - p_Radius; l_CenterY = p_Radius; break;
                        case 2: l_PointX = static_cast<float>(l_X); l_PointY = static_cast<float>(l_Y) + (l_Height - p_Radius); l_CenterX = p_Radius; l_CenterY = l_Height - p_Radius; break;
                        default: l_PointX = static_cast<float>(l_X) + (l_Width - p_Radius); l_PointY = static_cast<float>(l_Y) + (l_Height - p_Radius); l_CenterX = l_Width - p_Radius; l_CenterY = l_Height - p_Radius; break;
                    }

                    const float l_Dx = l_PointX - l_CenterX;
                    const float l_Dy = l_PointY - l_CenterY;
                    if (std::sqrt(l_Dx * l_Dx + l_Dy * l_Dy) > p_Radius)
                        l_Clear(static_cast<int>(l_PointX), static_cast<int>(l_PointY));
                }
            }
        }

        l_Copy->SetPixels(l_Pixels);
        l_Copy->Apply(true);

        UnityEngine::Object::Destroy(p_Origin);
        return l_Copy;
    }

    void GetOrFetchImage(const std::string& p_Key, const std::string& p_Url, bool p_Round,
        std::function<void(UnityEngine::Texture2D*)> p_Callback)
    {
        auto& l_Entry = s_ImageCache[p_Key];
        if (l_Entry.resolved)
        {
            auto* l_Tex = l_Entry.texture.Ptr();
            if (p_Callback)
                p_Callback(l_Tex);
            return;
        }

        l_Entry.waiters.push_back(std::move(p_Callback));
        if (l_Entry.waiters.size() > 1)
            return; // Request already in flight

        if (p_Url.empty())
        {
            l_Entry.resolved = true;
            auto l_Waiters = std::move(l_Entry.waiters);
            l_Entry.waiters.clear();
            for (auto& l_W : l_Waiters)
            {
                if (l_W) l_W(nullptr);
            }
            return;
        }

        HttpGetBytes(p_Url, [p_Key, p_Round](bool p_Ok, int p_Status, const std::string&, const std::vector<uint8_t>& p_Bytes) -> void {
            if (!p_Ok || p_Bytes.empty())
            {
                auto l_It = s_ImageCache.find(p_Key);
                if (l_It != s_ImageCache.end())
                {
                    auto l_Waiters = std::move(l_It->second.waiters);
                    s_ImageCache.erase(l_It);
                    for (auto& l_W : l_Waiters)
                    {
                        if (l_W) l_W(nullptr);
                    }
                }
                return;
            }

            auto l_Array = ArrayFromBytes(p_Bytes.data(), p_Bytes.size());
            CP_SDK::Unity::Texture2DU::CreateFromRawThreaded(CP_SDK::Utils::MonoPtr<::Array<uint8_t>>(l_Array),
                [p_Key, p_Round](UnityEngine::Texture2D* p_Texture) -> void {
                    if (p_Texture && p_Round)
                    {
                        const float l_Radius = static_cast<float>(p_Texture->get_width()) * 0.2f;
                        p_Texture = MakeRoundedTexture(p_Texture, l_Radius);
                    }

                    auto l_It = s_ImageCache.find(p_Key);
                    if (l_It == s_ImageCache.end())
                    {
                        if (p_Texture)
                            UnityEngine::Object::Destroy(p_Texture);
                        return;
                    }

                    if (!p_Texture)
                    {
                        auto l_Waiters = std::move(l_It->second.waiters);
                        s_ImageCache.erase(l_It);
                        for (auto& l_W : l_Waiters)
                        {
                            if (l_W) l_W(nullptr);
                        }
                        return;
                    }

                    l_It->second.texture = p_Texture;
                    l_It->second.resolved = true;
                    auto l_Waiters = std::move(l_It->second.waiters);
                    l_It->second.waiters.clear();
                    for (auto& l_W : l_Waiters)
                    {
                        if (l_W) l_W(p_Texture);
                    }
                });
        });
    }

    void GetOrFetchGuildIcon(int p_GuildId, std::function<void(UnityEngine::Texture2D*)> p_Callback)
    {
        GetOrFetchImage(GuildIconKey(p_GuildId), GuildLogoUrl(p_GuildId), true, std::move(p_Callback));
    }
    void GetOrFetchCategoryIcon(int p_CategoryId, std::function<void(UnityEngine::Texture2D*)> p_Callback)
    {
        GetOrFetchImage(CategoryIconKey(p_CategoryId), CategoryLogoUrl(p_CategoryId), true, std::move(p_Callback));
    }
    void GetOrFetchPlayerAvatar(int p_PlayerId, const std::string& p_AvatarUrl, std::function<void(UnityEngine::Texture2D*)> p_Callback)
    {
        GetOrFetchImage(PlayerAvatarKey(p_PlayerId, p_AvatarUrl), p_AvatarUrl, false, std::move(p_Callback));
    }

}
