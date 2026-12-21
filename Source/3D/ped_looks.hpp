// What a pedestrian's 3D model wears: GTA2 draws every pedestrian from one of three bodies — a civilian
// (`ped_graphic_type::civilian_0`, base sprite 0), the character (`character_1`, 158) and a cop (`cop_2`, 316) — under
// one of the pedestrian looks (ped_remap_enum: the police palettes, army, redneck, scientist, medic, ... and the
// player, 25). A look is more than a recolour: the sprite art it draws is a shirt with long or short sleeves, a
// jacket or a vest, boots or low shoes, a belt. The colours come from the sprite (frame3d.cpp, ReadPedLook); the
// garment layers the model carries (tools/blender/build_ped.py: ped_sleeve_long / ped_sleeve_short, ped_vest,
// ped_gloves, ped_pouch, ped_holster, ped_shoes_boot, ped_pants_pocket) are picked here, per look, so the 3D body
// wears the clothes the 2D sprite shows.
#pragma once

#include "models3d_draw.hpp"

namespace PortPedLooks
{
using namespace PortModels3DDraw;

// The look a ped_remap_enum value and a body (its sprite block base) name, with what the model wears.
struct Look
{
    const char* mName;    // for the log
    unsigned int mOutfit; // PedOutfitBits
    bool mOwnColours;     // true: mColours of PortPlayerColours replace the sprite's sample
};

// The player's own palette, read off the reference render (docs-3d/reference/hero-3d-target.png: vest #1B1C1F,
// shirt #D6C7A9, cargo pants #2B2D33, skin #C69E7B; hair and boots the render's dark brown and black). The sprite
// has six colours and draws him in a black T-shirt; the render is the look the model is meant to wear.
const float kPlayerColours[8][3] = {
    {0.84f, 0.78f, 0.66f},    // shirt, the khaki T-shirt (#D6C7A9)
    {0.17f, 0.18f, 0.20f},    // cargo pants (#2B2D33)
    {0.78f, 0.62f, 0.48f},    // skin (#C69E7B)
    {0.10f, 0.08f, 0.06f},    // hair, dark brown
    {0.09f, 0.09f, 0.10f},    // boots
    {0.84f, 0.78f, 0.66f},    // sleeve, the T-shirt's own (the short sleeve ends at the cuff)
    {0.106f, 0.110f, 0.122f}, // tactical vest (#1B1C1F)
    {0.075f, 0.078f, 0.085f}, // gear: belt, pouches, holster, fingerless gloves
};

inline Look Of(int blockBase, int remap)
{
    if (blockBase == 158)
    {
        // The character body: the player's own look is 25.
        if (remap == 25)
        {
            return {"player",
                    kPedShortSleeves | kPedVest | kPedGloves | kPedDutyBelt | kPedBoots | kPedCargoPants |
                        kPedAuthoredColours,
                    true};
        }
        return {"", 0u, false};
    }
    if (blockBase == 316)
    {
        // The cop body: 0..3 are the four police palettes and 4 the army.
        switch (remap)
        {
        case 0:
            return {"blue police", kPedDutyBelt | kPedBoots | kPedVest | kPedHelmet, false};
        case 1:
            return {"green police", kPedDutyBelt | kPedBoots | kPedVest | kPedHelmet, false};
        case 2:
            return {"red police", kPedDutyBelt | kPedBoots | kPedVest | kPedHelmet, false};
        case 3:
            return {"yellow police", kPedDutyBelt | kPedBoots | kPedVest | kPedHelmet, false};
        case 4:
            return {"army", kPedDutyBelt | kPedBoots | kPedVest | kPedHelmet, false};
        default:
            return {"", 0u, false};
        }
    }
    // The civilian body: the looks the sprite art names outright (a T-shirt shows bare arms, so the sleeves are
    // short rather than long).
    switch (remap)
    {
    case 20:
        return {"tshirt and shorts dummy", kPedShortSleeves, false};
    case 21:
        return {"short sleeve", kPedShortSleeves, false};
    default:
        return {"", 0u, false};
    }
}
} // namespace PortPedLooks
