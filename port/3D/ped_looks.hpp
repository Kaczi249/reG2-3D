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

// The blue police — every officer the game spawns (Police.cpp, Police_38.cpp: ped_remap_blue_police) — is blue, as
// its own sprite is: the cop block's palette 0 recolours the whole sprite blue (its cloth #082C3D..#0E394A, the
// highlights #4C688B..#A0CBF3, not one warm pixel on the figure) and the navy uniform and pot helmet of the concept
// art (ConceptArt-GTA2-Sketch-Cop1/2/3) are blue as well. The golden-orange high-visibility vest of the artwork is
// the SWAT's: the cop sprite with no remap is the SWAT (see kSwatColours), and its own palette is where the amber is
// (#B97F1A..#FDC804 over #4B330A..#724602). Turn 972: the amber vest moved from this officer to the SWAT — this
// palette gives the blue police a steel-blue vest over the navy uniform, smoked blue goggles, the navy helmet and
// the pale silver badge and stripes, black boots, dark brown leather for the belt, pouches and holster.
const float kPoliceColours[11][3] = {
    {0.106f, 0.235f, 0.325f}, // shirt, the navy uniform jacket (#1B3C53)
    {0.145f, 0.220f, 0.300f}, // trousers, slate navy (#25384D)
    {0.91f, 0.59f, 0.40f},    // skin (the cop sprite's own)
    {0.08f, 0.16f, 0.22f},    // hair (under the helmet)
    {0.055f, 0.060f, 0.075f}, // boots, black leather
    {0.106f, 0.235f, 0.325f}, // sleeve, the uniform
    {0.243f, 0.392f, 0.525f}, // vest, the steel blue of the sprite's highlights (#3E6486)
    {0.20f, 0.135f, 0.085f},  // gear: belt, pouches, holster, brown leather (#332217)
    {0.085f, 0.195f, 0.29f},  // helmet, the navy of the uniform a shade darker (#16324A)
    {0.05f, 0.09f, 0.13f},    // goggles, smoked blue glass (the officer's sprite has no amber)
    {0.82f, 0.84f, 0.82f},    // trim: the badge and the vest's reflective stripes, pale silver (#D1D6D1)
};

// The SWAT — the cop body with remap -1 (Police_38.cpp SpawnSWAT), drawn from the cop sprite with no remap — wears
// the golden-orange vest the game's own art gives it: that base palette paints the vest #4B330A..#724602 with the
// gold #B97F1A / #D88401 / #FDC804, over the navy-blue uniform and helmet (#183051..#273B53). The concept art says
// the same of the SWAT specifically: the tan-amber vest and pads and the chest star of ConceptArts-GTA2-Sketch-SWAT2,
// the amber goggle band, POLICE shield and navy balaclava of the SWAT3 close-up.
const float kSwatColours[11][3] = {
    {0.075f, 0.145f, 0.21f},  // shirt, the SWAT navy-black
    {0.10f, 0.15f, 0.21f},    // trousers
    {0.91f, 0.59f, 0.40f},    // skin
    {0.06f, 0.10f, 0.15f},    // hair (under the helmet)
    {0.04f, 0.045f, 0.055f},  // boots, black
    {0.075f, 0.145f, 0.21f},  // sleeve
    {0.85f, 0.55f, 0.11f},    // vest, the orange of the SWAT sprite (#D98C1C)
    {0.16f, 0.11f, 0.07f},    // gear: belt, pouches, holster, gloves, brown leather
    {0.06f, 0.12f, 0.18f},    // helmet
    {0.86f, 0.66f, 0.20f},    // goggles, the amber lens of the SWAT3 close-up (#DBAE38)
    {0.80f, 0.82f, 0.80f},    // trim: badge and reflective stripes
};

// The gang and service looks from the concept artwork (the Gangs sheet ConceptArts-GTA2-Gangs and the character
// sheets: Rednecks, Scientist, HareKrishna, RussianMafia-Son, Military, Unknown7/9). The sprite palettes paint every
// gang one dark colour so the top-down figures read on a dark street (the sprite's redneck is a dark torso with an
// orange centre, the scientist olive); the artwork gives them their own colours. Same 11 slots: shirt, pants, skin,
// hair, shoes, sleeve, vest (the jacket), gear, helmet, goggles, trim.

// The Rednecks (ConceptArts-GTA2-Redneck.jpg): the green plaid shirt (#5F8460), the orange T-shirt underneath
// (#B85A2C), blue denim jeans (#47656F), leather boots, the ginger beard of the red-headed one.
const float kRedneckColours[11][3] = {
    {0.72f, 0.35f, 0.17f},  // shirt: the orange T-shirt under the open shirt (#B85A2C)
    {0.28f, 0.40f, 0.44f},  // jeans (#47656F)
    {0.91f, 0.59f, 0.40f},  // skin (the sprite's)
    {0.52f, 0.32f, 0.16f},  // hair, ginger (#845229)
    {0.22f, 0.15f, 0.09f},  // boots, brown leather
    {0.37f, 0.52f, 0.38f},  // sleeve, the green plaid shirt
    {0.37f, 0.52f, 0.38f},  // jacket, the open plaid shirt (#5F8460)
    {0.13f, 0.10f, 0.07f},  // belt
    {0.09f, 0.09f, 0.10f},  // helmet (not worn)
    {0.14f, 0.10f, 0.07f},  // goggles (not worn)
    {0.30f, 0.16f, 0.07f},  // trim (not worn)
};
const float kRedneckBlondColours[11][3] = {
    {0.76f, 0.62f, 0.30f},  // shirt: the blond's yellow-orange tee
    {0.28f, 0.40f, 0.44f},  // jeans
    {0.91f, 0.59f, 0.40f},  // skin
    {0.74f, 0.58f, 0.27f},  // hair, blond (#BD9445)
    {0.22f, 0.15f, 0.09f},  // boots
    {0.37f, 0.52f, 0.38f},  // sleeve, the green plaid shirt
    {0.37f, 0.52f, 0.38f},  // jacket, the open plaid shirt
    {0.13f, 0.10f, 0.07f},  // belt
    {0.09f, 0.09f, 0.10f},  // helmet
    {0.14f, 0.10f, 0.07f},  // goggles
    {0.30f, 0.16f, 0.07f},  // trim
};

// The yellow scientist / SRS (ConceptArts-GTA2-Scientist.jpg): the gold hazmat suit (#C49A48), the red-brown hair
// (#82472F), the black mask, gloves and rubber boots.
const float kScientistColours[11][3] = {
    {0.09f, 0.09f, 0.10f},  // shirt: the black mask / undersuit under the open suit
    {0.77f, 0.60f, 0.28f},  // suit legs, gold (#C49A48)
    {0.88f, 0.62f, 0.45f},  // skin
    {0.51f, 0.28f, 0.18f},  // hair, red-brown (#82472F)
    {0.06f, 0.06f, 0.06f},  // rubber boots, black
    {0.77f, 0.60f, 0.28f},  // sleeve, gold
    {0.77f, 0.60f, 0.28f},  // jacket: the gold coverall
    {0.09f, 0.09f, 0.10f},  // gear: black gloves, belt
    {0.09f, 0.09f, 0.10f},  // helmet
    {0.09f, 0.09f, 0.10f},  // goggles
    {0.25f, 0.25f, 0.24f},  // trim: the dark chest rig
};

// The Zaibatsu "Z-Men" (Unknown9's black suit; the wiki's black or dark grey suits): charcoal-black suit (#000), the
// off-white shirt collar, black tie, black shoes, sunglasses-dark hair.
const float kZaibatsuColours[11][3] = {
    {0.85f, 0.83f, 0.77f},   // shirt, off-white collar
    {0.075f, 0.08f, 0.095f}, // trousers, black
    {0.80f, 0.52f, 0.33f},   // skin
    {0.06f, 0.05f, 0.045f},  // hair, black
    {0.045f, 0.045f, 0.05f}, // shoes, black
    {0.075f, 0.08f, 0.095f}, // sleeve, the suit
    {0.085f, 0.09f, 0.11f},  // jacket, charcoal-black suit (#16171C)
    {0.04f, 0.04f, 0.045f},  // gear: tie and belt, black
    {0.07f, 0.075f, 0.09f},  // helmet
    {0.05f, 0.05f, 0.055f},  // goggles
    {0.12f, 0.12f, 0.13f},   // trim
};

// The Hare Krishnas (ConceptArts-GTA2-HareKrishna.jpg, Sketch-HareKrishna): the saffron-orange coat (#C3721E) over a
// brown inner shirt, saffron trousers, dark hair (shaved), sandals.
const float kKrishnaColours[11][3] = {
    {0.38f, 0.25f, 0.14f},  // shirt: the brown inner shirt
    {0.72f, 0.42f, 0.12f},  // trousers, saffron
    {0.68f, 0.47f, 0.32f},  // skin
    {0.06f, 0.05f, 0.045f}, // hair (shaved)
    {0.25f, 0.17f, 0.09f},  // sandals
    {0.76f, 0.45f, 0.12f},  // sleeve, the coat
    {0.76f, 0.45f, 0.12f},  // jacket, the saffron coat (#C3721E)
    {0.25f, 0.17f, 0.10f},  // gear
    {0.76f, 0.45f, 0.12f},  // helmet
    {0.70f, 0.42f, 0.14f},  // goggles
    {0.80f, 0.55f, 0.22f},  // trim
};

// The Russian Mafia (Sketch-RussianMafia-Son.jpg): the red bomber jacket (#9E3018) over a white shirt, brown
// trousers (#5E4A3B), dark hair, black boots.
const float kRussianColours[11][3] = {
    {0.86f, 0.82f, 0.74f},   // shirt, white collar
    {0.37f, 0.29f, 0.23f},   // trousers, brown (#5E4A3B)
    {0.91f, 0.59f, 0.40f},   // skin
    {0.10f, 0.08f, 0.06f},   // hair, dark
    {0.05f, 0.045f, 0.045f}, // boots, black
    {0.62f, 0.19f, 0.10f},   // sleeve, the red jacket
    {0.62f, 0.19f, 0.10f},   // jacket, red (#9E3018)
    {0.11f, 0.08f, 0.06f},   // gear
    {0.60f, 0.19f, 0.10f},   // helmet
    {0.50f, 0.15f, 0.08f},   // goggles
    {0.75f, 0.70f, 0.62f},   // trim
};

// The Loonies (the green hooded man with the red "L" badge on the Gangs sheet; the wiki's light green): the bright
// green hoodie (#089420..#1FA55E), blue jeans, dark shoes.
const float kLoonyColours[11][3] = {
    {0.15f, 0.60f, 0.26f},  // shirt, lighter green hood
    {0.22f, 0.32f, 0.42f},  // jeans, blue
    {0.91f, 0.59f, 0.40f},  // skin
    {0.20f, 0.14f, 0.07f},  // hair, brown
    {0.10f, 0.10f, 0.10f},  // shoes, dark
    {0.11f, 0.52f, 0.21f},  // sleeve, the hoodie green
    {0.11f, 0.52f, 0.21f},  // jacket, the hoodie (#1C851F)
    {0.12f, 0.10f, 0.08f},  // gear
    {0.11f, 0.52f, 0.21f},  // helmet
    {0.10f, 0.45f, 0.20f},  // goggles
    {0.65f, 0.10f, 0.10f},  // trim: the red "L" badge tone
};

// The Yakuza (Unknown7's navy suits; the wiki's dark blue): the dark blue suit (#2E3F73), white shirt, black tie
// and shoes.
const float kYakuzaColours[11][3] = {
    {0.86f, 0.86f, 0.84f},  // shirt, white
    {0.14f, 0.20f, 0.38f},  // trousers, navy
    {0.86f, 0.60f, 0.42f},  // skin
    {0.05f, 0.05f, 0.055f}, // hair, black
    {0.04f, 0.04f, 0.045f}, // shoes, black
    {0.18f, 0.25f, 0.45f},  // sleeve, the navy suit
    {0.18f, 0.25f, 0.45f},  // jacket, dark blue (#2E3F73)
    {0.05f, 0.05f, 0.06f},  // gear: tie, belt
    {0.18f, 0.25f, 0.45f},  // helmet
    {0.10f, 0.15f, 0.30f},  // goggles
    {0.70f, 0.72f, 0.74f},  // trim
};

// The prison uniform (the orange jumpsuit of the Gangs sheet and Sketch-HareKrishna): orange (#A85004..#C75A0A),
// black shoes.
const float kPrisonColours[11][3] = {
    {0.66f, 0.31f, 0.05f},  // jumpsuit, orange
    {0.66f, 0.31f, 0.05f},  // jumpsuit legs
    {0.91f, 0.59f, 0.40f},  // skin
    {0.25f, 0.16f, 0.01f},  // hair
    {0.10f, 0.09f, 0.08f},  // shoes
    {0.66f, 0.31f, 0.05f},  // sleeve
    {0.58f, 0.27f, 0.05f},  // vest slot (not worn)
    {0.15f, 0.12f, 0.10f},  // gear
    {0.60f, 0.28f, 0.05f},  // helmet
    {0.45f, 0.21f, 0.04f},  // goggles
    {0.80f, 0.42f, 0.12f},  // trim
};

// The army (ConceptArts-GTA2-Military.jpg): the olive-camo uniform and helmet (#4B5736), the pale blue-white goggle
// lens, dark boots, a darker-skinned soldier.
const float kArmyColours[11][3] = {
    {0.30f, 0.35f, 0.21f},  // shirt, olive (#4B5736)
    {0.26f, 0.31f, 0.19f},  // trousers
    {0.62f, 0.40f, 0.26f},  // skin
    {0.05f, 0.045f, 0.04f}, // hair
    {0.12f, 0.09f, 0.06f},  // boots
    {0.30f, 0.35f, 0.21f},  // sleeve
    {0.27f, 0.31f, 0.19f},  // vest, the webbing in the same olive
    {0.10f, 0.10f, 0.08f},  // gear: gloves, belt
    {0.29f, 0.34f, 0.20f},  // helmet, olive
    {0.66f, 0.78f, 0.86f},  // goggles, the pale blue-white lens
    {0.55f, 0.52f, 0.36f},  // trim: khaki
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
    if (blockBase == 158 && remap == 25)
    {
        // The character body's own look: the player (25). The reference sheet's look: the leather jacket worn open at
        // the throat over the white T-shirt, its sleeves rolled below the elbow, the duty belt with its pouches and
        // drop-leg holster, cargo trousers, combat boots and the watch on the left wrist.
        return {"player",
                kPedJacket | kPedRolledSleeves | kPedDutyBelt | kPedBoots | kPedCargoPants | kPedWatch |
                    kPedAuthoredColours,
                kPlayerColours};
    }
    // Every other look of the character body is a look of the table below, the same one the civilian body wears:
    // the game puts the character body on every gang member, gang dummy and gang driver (Char_Pool.cpp), on the chain
    // groups (SpawnPedChainGroupAt), the FBI (Police_38.cpp) and every script-created ped (Ped.cpp's default
    // mGraphicType) — so before turn 971 the gang palettes and garments of the artwork only reached the
    // civilian body and the gangsters of the street wore the sprite's own six colours with no garment layers.
    if (blockBase == 316)
    {
        // The cop body: 0..3 are the four police palettes, 4 the army, and -1 the SWAT (Police_38.cpp SpawnSWAT sets
        // it on every SWAT ped and the pFBI/blue cops take 0).
        switch (remap)
        {
        case -1:
            return {"swat", kPedDutyBelt | kPedBoots | kPedVest | kPedHelmet | kPedGloves | kPedVestBadge | kPedPads,
                    kSwatColours};
        case 0:
            // The officers the game spawns (Police.cpp, Police_38.cpp: ped_remap_blue_police) wear the blue of their
            // own sprite (turn 971: the amber vest of the artwork is the SWAT's).
            return {"blue police", kPedDutyBelt | kPedBoots | kPedVest | kPedHelmet | kPedGloves | kPedPads,
                    kPoliceColours};
        case 1:
            return {"green police", kPedDutyBelt | kPedBoots | kPedVest | kPedHelmet, nullptr};
        case 2:
            return {"red police", kPedDutyBelt | kPedBoots | kPedVest | kPedHelmet, nullptr};
        case 3:
            return {"yellow police", kPedDutyBelt | kPedBoots | kPedVest | kPedHelmet, nullptr};
        case 4:
            // The Military concept art: olive uniform and helmet, pale goggle lens (turn 961).
            return {"army", kPedDutyBelt | kPedBoots | kPedVest | kPedHelmet | kPedGloves, kArmyColours};
        default:
            return {"", 0u, nullptr};
        }
    }
    // The civilian looks — the civilian body's, and every look of the character body but the player's: the looks the
    // art names outright (a T-shirt shows bare arms, so the sleeves are short rather than long), the jacket looks (the
    // leather jacket layer with its long sleeves in the outerwear colour) and the boots the rest of the street wears.
    switch (remap)
    {
    case 5:
        // The open plaid shirt over the orange tee (turn 977: the overshirt layer — open front, collar, chest
        // pockets — carries the plaid, the shirt slot is the tee under it).
        return {"redneck", kPedOvershirt | kPedBoots, kRedneckColours};
    case 6:
        return {"redneck", kPedOvershirt | kPedBoots, kRedneckBlondColours};
    case 7:
        // The yellow scientist of ConceptArts-GTA2-Scientist.jpg: the gold coverall over a black undersuit, black
        // gloves and rubber boots.
        return {"yellow scientist", kPedJacket | kPedBoots | kPedGloves, kScientistColours};
    case 8:
        // The Zaibatsu Z-Men: the black suit.
        return {"zaibatsu", kPedJacket | kPedBoots, kZaibatsuColours};
    case 9:
        // The Hare Krishnas: the saffron coat — turn 977: the long coat layer, down to the knee.
        return {"kristna", kPedCoat | kPedBoots, kKrishnaColours};
    case 10:
        // The Russian Mafia's red bomber jacket (turn 977: the bomber layer).
        return {"russian", kPedBomber | kPedBoots, kRussianColours};
    case 11:
        // The Loonies: the green hoodie (turn 977: the hooded sweatshirt layer, the hood down the back).
        return {"loony", kPedHoodie | kPedBoots, kLoonyColours};
    case 12:
        // Elvis: the rock-and-roll jacket in the sprite's own colours (turn 977).
        return {"elvis", kPedBomber | kPedBoots, nullptr};
    case 13:
        return {"yakuza", kPedJacket | kPedBoots, kYakuzaColours};
    case 14:
        return {"fireman", kPedDutyBelt | kPedBoots, nullptr};
    case 15:
        // The car thief in the green shorts: the open overshirt over the tee (turn 977).
        return {"green shorts", kPedOvershirt, nullptr};
    case 16:
        return {"medic", kPedSweater | kPedBoots, nullptr};
    case 17:
        // The mugger: the hooded sweatshirt (turn 977).
        return {"mugger", kPedHoodie | kPedBoots, nullptr};
    case 18:
        // The plain street dummies take the knit sweater and the hoodie (turn 977), so the street is not one shirt.
        return {"blue dummy", kPedSweater, nullptr};
    case 19:
        return {"light blue dummy", kPedHoodie | kPedBoots, nullptr};
    case 20:
        return {"tshirt and shorts dummy", kPedShortSleeves, nullptr};
    case 21:
        return {"short sleeve", kPedShortSleeves, nullptr};
    case 22:
        return {"prison uniform", kPedBoots, kPrisonColours};
    default:
        break;
    }
    if (remap >= 31 && remap <= 51)
    {
        // The ordinary street pedestrians' own palettes (Char_Pool.cpp: a dummy spawn draws remap 0..24, and the
        // values from 4 up are shifted by +27, so the palettes that walk the street are 31..51). Turn 977 turns the
        // second outfit over them: hoodie, sweater, bomber, overshirt, coat in turn, in the sprite's own colours
        // (the outerwear slot is the shirt darkened — frame3d.cpp SamplePedColours).
        switch ((remap - 31) % 5)
        {
        case 0:
            return {"street hoodie", kPedHoodie, nullptr};
        case 1:
            return {"street sweater", kPedSweater, nullptr};
        case 2:
            return {"street bomber", kPedBomber | kPedBoots, nullptr};
        case 3:
            return {"street overshirt", kPedOvershirt, nullptr};
        default:
            return {"street coat", kPedCoat | kPedBoots, nullptr};
        }
    }
    return {"", 0u, nullptr};
}
} // namespace PortPedLooks
