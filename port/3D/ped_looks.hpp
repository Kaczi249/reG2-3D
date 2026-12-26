// What a pedestrian's 3D model wears: GTA2 draws every pedestrian from one of three bodies — a civilian
// (`ped_graphic_type::civilian_0`, base sprite 0), the character (`character_1`, 158) and a cop (`cop_2`, 316) — under
// one of the pedestrian looks (ped_remap_enum: the police palettes, army, redneck, scientist, medic, ... and the
// player, 25). A look is more than a recolour: the sprite art it draws is a shirt with long or short sleeves, a
// jacket or a vest, boots or low shoes, a belt. The colours come from the sprite (frame3d.cpp, ReadPedLook); the
// garment layers the model carries (tools/blender/build_ped.py: ped_sleeve_long / ped_sleeve_short / the jacket's
// ped_sleeve_jacket and ped_sleeve_rolled, ped_jacket, ped_vest, ped_gloves, ped_pouch, ped_holster, ped_shoes_boot,
// ped_pants_pocket, ped_watch) are picked here, per look, so the 3D body wears the clothes the 2D sprite shows.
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

// The player's own palette, read off the reference sheet and render (docs-3d/reference/hero-leather-jacket.png: black
// leather jacket over a white T-shirt, dark cargo trousers, brown-black duty belt, black combat boots, dark buzzed
// hair). The sprite has six colours and draws him in a black T-shirt with bare arms; the reference is the look the
// model is meant to wear.
const float kPlayerColours[8][3] = {
    {0.86f, 0.84f, 0.79f},    // shirt, the off-white T-shirt (#DBD6C9)
    {0.16f, 0.17f, 0.19f},    // cargo pants (#292B31)
    {0.78f, 0.62f, 0.48f},    // skin (#C69E7B)
    {0.12f, 0.085f, 0.06f},   // hair, dark brown (#1F160F)
    {0.09f, 0.09f, 0.10f},    // boots, black leather
    {0.105f, 0.110f, 0.125f}, // sleeve (the jacket's rolled sleeves, leather #1B1C20)
    {0.115f, 0.120f, 0.135f}, // outerwear, the jacket's own leather (#1D1F22)
    {0.10f, 0.085f, 0.07f},   // gear: belt, pouches, holster, watch strap
};

inline Look Of(int blockBase, int remap)
{
    // The NEKKID cheat (Source/Char_Pool.cpp: dummy peds spawn with remap 26, ped_remap_naked_dummy): in 3D they wear
    // the mannequin body — a smooth store dummy with none of the clothing layers (kPedMannequin hides every other
    // ped part, build_ped.py's ped_mannequin), so the cheat reads as the featureless dummy the 2D picture draws.
    if (remap == 26)
    {
        return {"mannequin", kPedMannequin, false};
    }
    if (blockBase == 158)
    {
        // The character body: the player's own look is 25.
        if (remap == 25)
        {
            // The reference sheet's look: the leather jacket worn open at the throat over the white T-shirt, its
            // sleeves rolled below the elbow, the duty belt with its pouches and drop-leg holster, cargo trousers,
            // combat boots and the watch on the left wrist.
            return {"player",
                    kPedJacket | kPedRolledSleeves | kPedDutyBelt | kPedBoots | kPedCargoPants | kPedWatch |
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
    // short rather than long), the jacket looks (the leather jacket layer with its long sleeves in the outerwear
    // colour) and the boots the rest of the street wears.
    switch (remap)
    {
    case 5:
    case 6:
        return {"redneck", kPedBoots, false};
    case 8:
        return {"zaibatsu", kPedJacket | kPedBoots, false};
    case 10:
        return {"russian", kPedJacket | kPedBoots, false};
    case 13:
        return {"yakuza", kPedJacket | kPedBoots, false};
    case 14:
        return {"fireman", kPedDutyBelt | kPedBoots, false};
    case 16:
        return {"medic", kPedBoots, false};
    case 17:
        return {"mugger", kPedJacket | kPedBoots, false};
    case 20:
        return {"tshirt and shorts dummy", kPedShortSleeves, false};
    case 21:
        return {"short sleeve", kPedShortSleeves, false};
    case 22:
        return {"prison uniform", kPedBoots, false};
    default:
        return {"", 0u, false};
    }
}
} // namespace PortPedLooks
