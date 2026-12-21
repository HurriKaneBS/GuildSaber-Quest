#include "GS_UIStyle.hpp"

#include <CP_SDK/UI/Components/CSecondaryButton.hpp>
#include <CP_SDK/UI/Components/CDropdown.hpp>
#include <CP_SDK/Unity/SpriteU.hpp>

#include <HMUI/ImageView.hpp>
#include <UnityEngine/GameObject.hpp>
#include <UnityEngine/RectTransform.hpp>
#include <UnityEngine/Sprite.hpp>
#include <UnityEngine/Texture2D.hpp>
#include <UnityEngine/TextureFormat.hpp>
#include <UnityEngine/Transform.hpp>

#include <cmath>
#include <map>

namespace GS {

    struct RoundedSpriteEntry
    {
        CP_SDK::Utils::MonoPtr<UnityEngine::Sprite>    sprite;
        CP_SDK::Utils::MonoPtr<UnityEngine::Texture2D> texture;
    };

    UnityEngine::Sprite* GetRoundedButtonSprite(int p_Width, int p_Height)
    {
        if (p_Width <= 0 || p_Height <= 0)
            return nullptr;

        static std::map<uint64_t, RoundedSpriteEntry> s_Cache;

        const uint64_t l_Key = (static_cast<uint64_t>(static_cast<uint32_t>(p_Width)) << 32) | static_cast<uint32_t>(p_Height);
        auto l_It = s_Cache.find(l_Key);
        if (l_It != s_Cache.end() && l_It->second.sprite)
            return l_It->second.sprite.Ptr();

        const int l_TexWidth  = p_Width * 7;
        const int l_TexHeight = p_Height * 7;
        const int l_PixelCount = l_TexWidth * l_TexHeight;

        auto l_Texture = UnityEngine::Texture2D::New_ctor(l_TexWidth, l_TexHeight, UnityEngine::TextureFormat::RGBA32, false);
        if (!l_Texture)
            return nullptr;

        auto l_Pixels = ::Array<UnityEngine::Color>::NewLength(l_PixelCount);
        for (int l_I = 0; l_I < l_PixelCount; ++l_I)
            l_Pixels->_values[l_I] = Col(1.0f, 1.0f, 1.0f, 1.0f);

        const float l_Radius = 10.0f;
        for (int l_Corner = 0; l_Corner < 4; ++l_Corner)
        {
            for (int l_X = 0; l_X < l_Radius; ++l_X)
            {
                for (int l_Y = 0; l_Y < l_Radius; ++l_Y)
                {
                    float l_PointX = 0.0f, l_PointY = 0.0f;
                    float l_CenterX = 0.0f, l_CenterY = 0.0f;
                    switch (l_Corner)
                    {
                        case 0: l_PointX = static_cast<float>(l_X); l_PointY = static_cast<float>(l_Y); l_CenterX = l_Radius; l_CenterY = l_Radius; break;
                        case 1: l_PointX = static_cast<float>(l_X) + (l_TexWidth - l_Radius); l_PointY = static_cast<float>(l_Y); l_CenterX = l_TexWidth - l_Radius; l_CenterY = l_Radius; break;
                        case 2: l_PointX = static_cast<float>(l_X); l_PointY = static_cast<float>(l_Y) + (l_TexHeight - l_Radius); l_CenterX = l_Radius; l_CenterY = l_TexHeight - l_Radius; break;
                        default: l_PointX = static_cast<float>(l_X) + (l_TexWidth - l_Radius); l_PointY = static_cast<float>(l_Y) + (l_TexHeight - l_Radius); l_CenterX = l_TexWidth - l_Radius; l_CenterY = l_TexHeight - l_Radius; break;
                    }

                    const float l_Dx = l_PointX - l_CenterX;
                    const float l_Dy = l_PointY - l_CenterY;
                    if (std::sqrt(l_Dx * l_Dx + l_Dy * l_Dy) > l_Radius)
                    {
                        const int l_PenX = static_cast<int>(l_PointX);
                        const int l_PenY = static_cast<int>(l_PointY);
                        if (l_PenX >= 0 && l_PenY >= 0 && l_PenX < l_TexWidth && l_PenY < l_TexHeight)
                            l_Pixels->_values[l_PenY * l_TexWidth + l_PenX] = Col(0.0f, 0.0f, 0.0f, 0.0f);
                    }
                }
            }
        }

        l_Texture->SetPixels(l_Pixels);
        l_Texture->Apply(true);

        auto l_Sprite = CP_SDK::Unity::SpriteU::CreateFromTexture(l_Texture, 1000.0f, UnityEngine::Vector2::get_zero());
        if (!l_Sprite)
        {
            UnityEngine::Object::Destroy(l_Texture);
            return nullptr;
        }

        RoundedSpriteEntry l_Entry;
        l_Entry.sprite = l_Sprite;
        l_Entry.texture = l_Texture;
        s_Cache[l_Key] = l_Entry;
        return l_Sprite;
    }

    void ApplySecondaryButtonStyle(CP_SDK::UI::Components::CSecondaryButton* p_Button, float p_Width, float p_Height,
        std::optional<UnityEngine::Color> p_Color)
    {
        if (!p_Button)
            return;

        p_Button->SetBackgroundColor(p_Color.has_value() ? *p_Color : WithAlpha(Col(0.0f, 0.0f, 0.0f, 1.0f), 0.7f));

        auto* l_Sprite = GetRoundedButtonSprite(static_cast<int>(p_Width), static_cast<int>(p_Height));
        if (l_Sprite)
            p_Button->SetBackgroundSprite(l_Sprite);
    }

    void ApplyDropdownStyle(CP_SDK::UI::Components::CDropdown* p_Dropdown)
    {
        if (!p_Dropdown)
            return;

        auto l_Transform = p_Dropdown->get_transform()->Find(u"BG");
        if (!l_Transform)
            return;

        auto* l_ImageView = l_Transform->GetComponent<HMUI::ImageView*>();
        if (l_ImageView)
            l_ImageView->set_color(Col(0.0f, 0.0f, 0.0f, 0.9f));
    }

}
