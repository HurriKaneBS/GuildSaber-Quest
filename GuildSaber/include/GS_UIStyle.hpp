#pragma once

#include "GS_Utils.hpp"

#include <UnityEngine/Sprite.hpp>

#include <optional>

namespace CP_SDK::UI::Components { class CSecondaryButton; class CDropdown; }

namespace GS {

    // PCVR GuildSaber custom control styling, ported to the Quest UI stack.

    // Cached white rounded sprite (size * 7, radius 10, ppu 1000) used by GS secondary buttons.
    UnityEngine::Sprite* GetRoundedButtonSprite(int p_Width, int p_Height);

    // Black translucent rounded background by default (PCVR GSSecondaryButton.GetColor)
    void ApplySecondaryButtonStyle(CP_SDK::UI::Components::CSecondaryButton* p_Button, float p_Width, float p_Height,
        std::optional<UnityEngine::Color> p_Color = std::nullopt);

    // Dark background on the dropdown BG image (PCVR GSDropdown.ApplyStyle)
    void ApplyDropdownStyle(CP_SDK::UI::Components::CDropdown* p_Dropdown);

}
