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
    // The heads of the look, where the concept art gives it one: the haircuts (ped_hair_0..9, '-' a shaven head) and
    // the beards (0 none .. 4 stubble) its bodies are picked from. Null: any, as on the street (PedHeadLook).
    const char* mHair = nullptr;
    const char* mBeard = nullptr;
    // The faces (ped_skin_f0..7) its bodies are picked from. Null: any of the eight.
    const char* mFace = nullptr;
};

// How many in a hundred of a look's bodies are women. The game knows none: its three blocks are men, and the gangs, the special
// agents, the army and the SWAT of the concept art are too, as is the player. The rest of the town is as mixed as a town is.
inline int WomenIn(int blockBase, int remap)
{
    if (blockBase == 316)
    {
        return remap >= 0 && remap <= 3 ? 25 : 0;
    }
    if (remap == 7 || remap == 16 || (remap >= 18 && remap <= 21) || remap == 26 || (remap >= 31 && remap <= 51))
    {
        return 48; // scientists, medics, the street's dummies, the undressed ones
    }
    return remap == 15 || remap == 17 || remap == 22 ? 25 : 0; // car thieves, muggers, prisoners
}

// `heroJacket`: the player's CHARACTER option (PortSettings::HeroJacket): NEW, the jacket; CLASSIC, the vest.
inline Look Of(int blockBase, int remap, bool heroJacket = false)
{
    // The NEKKID cheat (Source/Char_Pool.cpp: dummy peds spawn with remap 26, ped_remap_naked_dummy): in 3D a man in
    // short trunks, his skin the sprite's (kPedMannequin draws build_ped.py's ped_mannequin and hides every garment).
    if (remap == 26)
    {
        return {"undressed", kPedMannequin};
    }
    if (blockBase == 158 && remap == 25)
    {
        // The character body's own look: the player (25), as his sprite draws him: a grey sleeveless jacket closed in
        // front, a brown strap over the right shoulder, the arms bare from the shoulder; with the duty belt, the
        // drop-leg holster, cargo trousers, combat boots and the watch of the reference sheet. Or, with CHARACTER
        // NEW, the leather jacket of the official render, open at the throat, its sleeves rolled below the elbow.
        return {"player",
                (heroJacket ? kPedJacket | kPedRolledSleeves : kPedGilet | kPedBareArms) | kPedDutyBelt | kPedBoots | kPedCargoPants | kPedWatch};
    }
    if (blockBase == 158 && remap == 0)
    {
        // The special agent of ConceptArts-GTA2-SpecialAgent2/3 (the game's FBI wears the Zaibatsu's palette,
        // frame3d.cpp PedLookRemap sends them here): the black leather coat to the calf, open over a dark shirt and tie, white hair combed back, dark
        // glasses (turn 1039). His colours are the picture's too (frame3d.cpp, DressHero), and so are the two pistols
        // drawn in place of the silenced machine pistol the game arms him with (frame3d.cpp, HeldShape).
        return {"special agent", kPedLongCoat | kPedBoots | kPedGlasses, "9", "001"};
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
            return {"swat", kPedDutyBelt | kPedBoots | kPedVest | kPedHelmet | kPedGloves | kPedVestBadge | kPedPads |
                                kPedBalaclava, nullptr, "0"};
        case 0:
            // The officers the game spawns (Police.cpp, Police_38.cpp: ped_remap_blue_police) wear the blue of their
            // own sprite (turn 971: the amber vest of the artwork is the SWAT's).
            return {"blue police", kPedDutyBelt | kPedBoots | kPedVest | kPedHelmet | kPedGloves | kPedPads};
        case 1:
            return {"green police", kPedDutyBelt | kPedBoots | kPedVest | kPedHelmet};
        case 2:
            return {"red police", kPedDutyBelt | kPedBoots | kPedVest | kPedHelmet};
        case 3:
            return {"yellow police", kPedDutyBelt | kPedBoots | kPedVest | kPedHelmet};
        case 4:
            // The Military concept art: olive uniform and helmet, pale goggle lens (turn 961).
            return {"army", kPedDutyBelt | kPedBoots | kPedVest | kPedHelmet | kPedGloves};
        default:
            return {"", 0u};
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
        // The checks of the shirt, the long hair and the beards are the concept art's (turn 1039), and so are the
        // braces and the cap over the long hair (ped_braces, ped_cap: they come with kPedPlaid).
    case 6:
        return {"redneck", kPedOvershirt | kPedBoots | kPedPlaid, "1158", "0334"};
    case 7:
        // The yellow scientist of ConceptArts-GTA2-Scientist.jpg: the gold coverall over a black undersuit, black
        // gloves and rubber boots, the black mask, the meter on the chest and the belt with its dial (turn 1039).
        return {"yellow scientist", kPedJacket | kPedBoots | kPedGloves | kPedLab, "0138", "0"};
    case 8:
        // The Zaibatsu Z-Men (ConceptArt-GTA2-Render-ZMen2): shaven heads, dark glasses, the black suit over a white
        // shirt and a black tie, the company's Z on the breast (turn 1039). The render's jaw is the square face's (1).
        return {"zaibatsu", kPedSuit | kPedGlasses | kPedZaibatsu, "-", "0", "1"};
    case 9:
        // The Hare Krishnas: the saffron parka of their concept art, the mark on the forehead and the tract pinned to
        // the chest.
        return {"kristna", kPedCoat | kPedBoots | kPedKrishna, "-", "0002"};
    case 10:
        // The Russian Mafia's red bomber jacket (turn 977: the bomber layer).
        return {"russian", kPedBomber | kPedBoots};
    case 11:
        // The Loonies: the green hoodie (turn 977: the hooded sweatshirt layer, the hood down the back) with
        // the round L badge and the eyes on springs of ConceptArts-GTA2-Gangs (turn 1039).
        return {"loony", kPedHoodie | kPedBoots | kPedLoony, "039", "0022"};
    case 12:
        // Elvis: the rock-and-roll jacket in the sprite's own colours (turn 977).
        return {"elvis", kPedBomber | kPedBoots};
    case 13:
        // The suit and the dark glasses (ConceptArt-GTA2-Render-Yakuza), the hair combed back or tied; the render's
        // tattoos show on the neck and the hands (ped_tattoo_*: a suit without the Z).
        return {"yakuza", kPedSuit | kPedGlasses, "0599", "0"};
    case 14:
        return {"fireman", kPedDutyBelt | kPedBoots};
    case 15:
        // The car thief in the green shorts: the open overshirt over the tee (turn 977).
        return {"green shorts", kPedOvershirt};
    case 16:
        return {"medic", kPedSweater | kPedBoots};
    case 17:
        // The mugger: the hooded sweatshirt (turn 977).
        return {"mugger", kPedHoodie | kPedBoots};
    case 18:
        // The plain street dummies take the knit sweater and the hoodie (turn 977), so the street is not one shirt.
        return {"blue dummy", kPedSweater};
    case 19:
        return {"light blue dummy", kPedHoodie | kPedBoots};
    case 20:
        return {"tshirt and shorts dummy", kPedShortSleeves};
    case 21:
        return {"short sleeve", kPedShortSleeves};
    case 22:
        return {"prison uniform", kPedBoots};
    default:
        break;
    }
    if (remap >= 31 && remap <= 51)
    {
        // The ordinary street pedestrians' own palettes (Char_Pool.cpp: a dummy spawn draws remap 0..24, and the
        // values from 4 up are shifted by +27, so the palettes that walk the street are 31..51). Turn 977 turns the
        // second outfit over them: hoodie, sweater, bomber, overshirt, coat in turn, in the sprite's own colours.
        switch ((remap - 31) % 5)
        {
        case 0:
            return {"street hoodie", kPedHoodie};
        case 1:
            return {"street sweater", kPedSweater};
        case 2:
            return {"street bomber", kPedBomber | kPedBoots};
        case 3:
            return {"street overshirt", kPedOvershirt};
        default:
            return {"street coat", kPedCoat | kPedBoots};
        }
    }
    return {"", 0u};
}
} // namespace PortPedLooks
