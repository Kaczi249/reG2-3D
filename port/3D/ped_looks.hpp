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
    const char* mName;          // for the log
    unsigned int mOutfit;       // PedOutfitBits
    const float (*mColours)[3]; // nullptr: the sprite's own six colours; otherwise this palette replaces them
};

// The player's own palette, read off the reference sheet and render (docs-3d/reference/hero-leather-jacket.png: black
// leather jacket over a white T-shirt, dark cargo trousers, brown-black duty belt, black combat boots, dark buzzed
// hair). The sprite has six colours and draws him in a black T-shirt with bare arms; the reference is the look the
// model is meant to wear.
const float kPlayerColours[11][3] = {
    {0.86f, 0.84f, 0.79f},    // shirt, the off-white T-shirt (#DBD6C9)
    {0.16f, 0.17f, 0.19f},    // cargo pants (#292B31)
    {0.78f, 0.62f, 0.48f},    // skin (#C69E7B)
    {0.12f, 0.085f, 0.06f},   // hair, dark brown (#1F160F)
    {0.09f, 0.09f, 0.10f},    // boots, black leather
    {0.105f, 0.110f, 0.125f}, // sleeve (the jacket's rolled sleeves, leather #1B1C20)
    {0.115f, 0.120f, 0.135f}, // outerwear, the jacket's own leather (#1D1F22)
    {0.10f, 0.085f, 0.07f},   // gear: belt, pouches, holster, watch strap
    {0.09f, 0.09f, 0.10f},    // helmet (the player wears none; the slot is the cop's and the army's)
    {0.09f, 0.09f, 0.10f},    // goggles (the helmet's visor band)
    {0.10f, 0.085f, 0.07f},   // trim: the badge and the vest's reflective stripes
};

// The blue police, from the concept art and the renders (ConceptArt-GTA2-Sketch-Cop1/2/3, the SWAT close-up, the
// Police Chase and ElectroGun renders): the navy uniform and pot helmet, the golden amber high-visibility vest over
// it (#D9A136), black boots, dark brown leather for the belt, pouches and holster. The sprite's own palette paints
// the whole cop one flat teal (shirt, trousers, boots and helmet #24576B..#0F4D63, the vest the shirt darkened 0.45)
// — colours the top-down art needs to read on a dark street, not the amber the artwork wears.
const float kPoliceColours[11][3] = {
    {0.106f, 0.235f, 0.325f}, // shirt, the navy uniform jacket (#1B3C53)
    {0.145f, 0.220f, 0.300f}, // trousers, slate navy (#25384D)
    {0.91f, 0.59f, 0.40f},    // skin (the cop sprite's own)
    {0.08f, 0.16f, 0.22f},    // hair (under the helmet)
    {0.055f, 0.060f, 0.075f}, // boots, black leather
    {0.106f, 0.235f, 0.325f}, // sleeve, the uniform
    {0.85f, 0.63f, 0.21f},    // vest, the amber high-visibility vest (#D9A136)
    {0.20f, 0.135f, 0.085f},  // gear: belt, pouches, holster, brown leather (#332217)
    {0.085f, 0.195f, 0.29f},  // helmet, the navy of the uniform a shade darker (#16324A)
    {0.86f, 0.68f, 0.22f},    // goggles, the amber lens of the concept art (#DBAE38)
    {0.82f, 0.84f, 0.82f},    // trim: the badge and the vest's reflective stripes, pale silver (#D1D6D1)
};

// The SWAT of the artwork (ConceptArts-GTA2-Sketch-SWAT2, the SWAT3 close-up): the navy-black uniform and helmet, the
// tan-amber vest (#A87A33 — darker and browner than the street cop's golden one), dark goggles, black boots, brown
// gear. SWAT peds are the cop body with remap -1 (Police_38.cpp SpawnSWAT), which had no look at all before turn 959.
const float kSwatColours[11][3] = {
    {0.075f, 0.145f, 0.21f},  // shirt, the SWAT navy-black
    {0.10f, 0.15f, 0.21f},    // trousers
    {0.91f, 0.59f, 0.40f},    // skin
    {0.06f, 0.10f, 0.15f},    // hair (under the helmet)
    {0.04f, 0.045f, 0.055f},  // boots, black
    {0.075f, 0.145f, 0.21f},  // sleeve
    {0.66f, 0.48f, 0.20f},    // vest, the artwork's tan amber (#A87A33)
    {0.16f, 0.11f, 0.07f},    // gear: belt, pouches, holster, gloves, brown leather
    {0.06f, 0.12f, 0.18f},    // helmet
    {0.86f, 0.66f, 0.20f},    // goggles
    {0.80f, 0.82f, 0.80f},    // trim: badge and reflective stripes
};

inline Look Of(int blockBase, int remap)
{
    // The NEKKID cheat (Source/Char_Pool.cpp: dummy peds spawn with remap 26, ped_remap_naked_dummy): in 3D they wear
    // the mannequin body — a smooth store dummy with none of the clothing layers (kPedMannequin hides every other
    // ped part, build_ped.py's ped_mannequin), so the cheat reads as the featureless dummy the 2D picture draws.
    if (remap == 26)
    {
        return {"mannequin", kPedMannequin, nullptr};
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
                    kPlayerColours};
        }
        return {"", 0u, nullptr};
    }
    if (blockBase == 316)
    {
        // The cop body: 0..3 are the four police palettes, 4 the army, and -1 the SWAT (Police_38.cpp SpawnSWAT sets
        // it on every SWAT ped and the pFBI/blue cops take 0).
        switch (remap)
        {
        case -1:
            return {"swat", kPedDutyBelt | kPedBoots | kPedVest | kPedHelmet | kPedGloves, kSwatColours};
        case 0:
            // The officers the game spawns (Police.cpp, Police_38.cpp: ped_remap_blue_police) wear the artwork's look.
            return {"blue police", kPedDutyBelt | kPedBoots | kPedVest | kPedHelmet | kPedGloves, kPoliceColours};
        case 1:
            return {"green police", kPedDutyBelt | kPedBoots | kPedVest | kPedHelmet, nullptr};
        case 2:
            return {"red police", kPedDutyBelt | kPedBoots | kPedVest | kPedHelmet, nullptr};
        case 3:
            return {"yellow police", kPedDutyBelt | kPedBoots | kPedVest | kPedHelmet, nullptr};
        case 4:
            return {"army", kPedDutyBelt | kPedBoots | kPedVest | kPedHelmet, nullptr};
        default:
            return {"", 0u, nullptr};
        }
    }
    // The civilian body: the looks the sprite art names outright (a T-shirt shows bare arms, so the sleeves are
    // short rather than long), the jacket looks (the leather jacket layer with its long sleeves in the outerwear
    // colour) and the boots the rest of the street wears.
    switch (remap)
    {
    case 5:
    case 6:
        return {"redneck", kPedBoots, nullptr};
    case 8:
        return {"zaibatsu", kPedJacket | kPedBoots, nullptr};
    case 10:
        return {"russian", kPedJacket | kPedBoots, nullptr};
    case 13:
        return {"yakuza", kPedJacket | kPedBoots, nullptr};
    case 14:
        return {"fireman", kPedDutyBelt | kPedBoots, nullptr};
    case 16:
        return {"medic", kPedBoots, nullptr};
    case 17:
        return {"mugger", kPedJacket | kPedBoots, nullptr};
    case 20:
        return {"tshirt and shorts dummy", kPedShortSleeves, nullptr};
    case 21:
        return {"short sleeve", kPedShortSleeves, nullptr};
    case 22:
        return {"prison uniform", kPedBoots, nullptr};
    default:
        return {"", 0u, nullptr};
    }
}
} // namespace PortPedLooks
