// reG2-3D, PLAN-VR (turn 1110): the HUD of the headset, worn on the wrists. No panels and no frames: what is shown lies
// straight over the arm and comes up only when it matters. The left wrist wears the radar as a watch wears its dial, with
// the health and the armour as arcs round it, the time over it, the wanted level at its left and the sprite of what is aimed
// at to its right; under it stand the lives, the cash, the multiplier and the gangs' respect (turn 1113).
// The right wrist has nothing while the hand is empty; with a gun its rounds stand in an arc round it, in a vehicle the
// speed does. A longer look brings the gangs' respect there too.
// Part of port/src/hud_sa.cpp, whose digits and sprites it is built from. Drawn at the start of the HUD on its clear layer
// and taken from there (PortVR::TakeWrist); the messages, the mission's texts and the names stay ahead of the player.
namespace
{
const f32 kPanelW = PortVR::kWristWide, kPanelH = PortVR::kWristTall;
s16 sWristFont = -1;

// The part `scale` as large whose layout position (layoutX, layoutY) comes to the panel's (x, y).
Canvas PartOf(const Canvas& c, f32 layoutX, f32 layoutY, f32 x, f32 y, f32 scale)
{
    Canvas part;
    part.mUi = c.mUi * scale;
    part.mRight = c.X(x) + (kRight - layoutX) * part.mUi;
    part.mTop = c.Y(y) - layoutY * part.mUi;
    part.mBottom = part.mTop + 480.0f * part.mUi;
    return part;
}

// A text `height` pixels of the panel high, no wider than `most`: from x (-1), about it (0) or up to it (1).
void PanelText(const Canvas& c, const wchar_t* pText, f32 x, f32 y, f32 height, s32 align, f32 most = 600.0f, bool grey = false)
{
    if (!pText || !*pText || sWristFont < 0)
    {
        return;
    }
    const u16 font = static_cast<u16>(sWristFont);
    const f32 line = static_cast<f32>(GetLineSpacingFromFontType_5D7700_inlined(font));
    const f32 plain = static_cast<f32>(Frontend::GetMaxTextWidth(const_cast<wchar_t*>(pText), font));
    if (line <= 0.0f || plain <= 0.0f)
    {
        return;
    }
    const f32 scale = fminf(height / line, most / plain);
    const f32 width = plain * scale;
    const f32 left = align < 0 ? x : (align > 0 ? x - width : x - width * 0.5f);
    DrawString(pText, Fix16(c.X(left)), Fix16(c.Y(y + (height - line * scale) * 0.5f)), font, Fix16(scale * c.mUi),
               palette_types_enum::font_remaps_8, 7, grey ? 1 : 0, grey ? 18 : 0);
}

// A number in the clock's white digits, `height` high, right or left aligned; a sign before it where there is one ('/').
// The digits are cells of a strip of the panels' own, handed out anew for each frame.
const s32 kPanelSlots = 20;
s32 sPanelSlot;

f32 PanelNumber(const Canvas& c, s32 value, f32 x, f32 y, f32 height, bool right)
{
    static TextureCache* sCache;
    static s16 sFirst = -1;
    if (sCache != gTextureCache_15D8 || sFirst < 0 || gTextureCache_15D8->mNextDigitIdx < sFirst + kPanelSlots)
    {
        if (gTextureCache_15D8->mNextDigitIdx + kPanelSlots > static_cast<s16>(GTA2_COUNTOF(gTextureCache_15D8->mDigitTextures)))
        {
            return x;
        }
        sFirst = gTextureCache_15D8->RegisterDigits(kPanelSlots, kDigitStripSprite);
        sCache = gTextureCache_15D8;
        AssignDigitPalette(sFirst, kPanelSlots, kDigitStripSprite, false);
    }
    s32 digits[10];
    s32 count = 0;
    value = value < 0 ? 0 : value;
    do
    {
        digits[count++] = value % 10;
        value /= 10;
    } while (value && count < 10);
    const f32 scale = height / 20.0f, wide = 11.0f * scale;
    f32 at = right ? x - wide * static_cast<f32>(count) : x;
    const f32 end = right ? at : at + wide * static_cast<f32>(count);
    for (s32 i = count - 1; i >= 0 && sPanelSlot < kPanelSlots; i--, at += wide)
    {
        DrawStripDigit(c, static_cast<s16>(sFirst + sPanelSlot++), digits[i], at, y, scale);
    }
    return end;
}

const f32 kDialX = kPanelW * 0.5f, kDialY = 240.0f; // both dials' middle
const f32 kDialRadar = 138.0f;                          // the radar's radius
const f32 kArcIn = 147.0f, kArcOut = 161.0f;
const f32 kStays = 4.0f; // seconds what has changed is shown

// A ring's part between two angles (degrees, 0 up and on clockwise), its edges soft; `innerA` for one that fades inwards.
void Arc(const Canvas& c, f32 inner, f32 outer, f32 from, f32 to, f32 r, f32 g, f32 b, f32 a, f32 x = kDialX, f32 y = kDialY,
         f32 innerA = -1.0f)
{
    if (to - from < 0.5f)
    {
        return;
    }
    const s32 kMost = 72;
    s32 steps = static_cast<s32>((to - from) / 5.0f) + 1;
    steps = steps > kMost ? kMost : steps;
    const f32 soft = 1.6f;
    const f32 radius[4] = {fmaxf(inner - soft, 0.0f), inner, outer, outer + soft};
    const u32 solid = PortMinimap::Rgba(r, g, b, a), clear = PortMinimap::Rgba(r, g, b, 0.0f);
    const u32 colour[4] = {clear, innerA < 0.0f ? solid : PortMinimap::Rgba(r, g, b, innerA), solid, clear};
    static f32 xyuv[kMost * 18 * 4];
    static u32 colours[kMost * 18];
    s32 n = 0;
    for (s32 i = 0; i < steps; i++)
    {
        f32 way[2][2];
        for (s32 e = 0; e < 2; e++)
        {
            const f32 angle = (from + (to - from) * static_cast<f32>(i + e) / static_cast<f32>(steps)) * kPi / 180.0f;
            way[e][0] = sinf(angle);
            way[e][1] = -cosf(angle);
        }
        for (s32 ring = 0; ring < 3; ring++)
        {
            const s32 corner[6][2] = {{0, ring}, {0, ring + 1}, {1, ring + 1}, {0, ring}, {1, ring + 1}, {1, ring}};
            for (const auto& v : corner)
            {
                xyuv[n * 4 + 0] = c.X(x + way[v[0]][0] * radius[v[1]]);
                xyuv[n * 4 + 1] = c.Y(y + way[v[0]][1] * radius[v[1]]);
                xyuv[n * 4 + 2] = xyuv[n * 4 + 3] = 0.0f;
                colours[n++] = colour[v[1]];
            }
        }
    }
    port_DrawMinimap(-1, 0, 0, NULL, 0, xyuv, colours, n);
}

// A dark breath behind what has nothing behind it: densest in the middle, gone at its edge.
void Shade(const Canvas& c, f32 x, f32 y, f32 acrossX, f32 acrossY, f32 alpha)
{
    const s32 kSteps = 32, kRings = 4;
    static f32 xyuv[kSteps * kRings * 6 * 4];
    static u32 colours[kSteps * kRings * 6];
    s32 n = 0;
    for (s32 i = 0; i < kSteps; i++)
    {
        for (s32 ring = 0; ring < kRings; ring++)
        {
            const s32 corner[6][2] = {{0, 0}, {0, 1}, {1, 1}, {0, 0}, {1, 1}, {1, 0}};
            for (const auto& v : corner)
            {
                const f32 angle = 2.0f * kPi * static_cast<f32>(i + v[0]) / kSteps, out = static_cast<f32>(ring + v[1]) / kRings;
                xyuv[n * 4 + 0] = c.X(x + cosf(angle) * acrossX * out);
                xyuv[n * 4 + 1] = c.Y(y + sinf(angle) * acrossY * out);
                xyuv[n * 4 + 2] = xyuv[n * 4 + 3] = 0.0f;
                const f32 k = 1.0f - out * out;
                colours[n++] = PortMinimap::Rgba(0.02f, 0.02f, 0.03f, alpha * k * k);
            }
        }
    }
    port_DrawMinimap(-1, 0, 0, NULL, 0, xyuv, colours, n);
}

// Something that comes up when it is wanted and goes again: how far it is out, 0..1.
struct Pop
{
    f32 mOut = 0.0f, mLeft = 0.0f;
    s32 mWas = 0;
    bool mKnown = false;

    f32 Step(s32 value, bool wanted, f32 dt)
    {
        mLeft = mKnown && value != mWas ? kStays : fmaxf(mLeft - dt, 0.0f);
        mWas = value;
        mKnown = true;
        mOut += ((wanted || mLeft > 0.0f ? 1.0f : 0.0f) - mOut) * (1.0f - expf(-dt / 0.09f));
        return mOut < 0.02f ? 0.0f : mOut;
    }
};

f32 WristSeconds()
{
    static Uint64 sAt;
    const Uint64 now = SDL_GetTicks();
    const f32 dt = static_cast<f32>(now - sAt) * 0.001f;
    sAt = now;
    return dt > 0.1f ? 0.1f : dt;
}

// How far a power-up, a head or a number stands from the dial's middle at an angle.
void Round(f32 angle, f32 radius, f32* pX, f32* pY)
{
    *pX = kDialX + sinf(angle * kPi / 180.0f) * radius;
    *pY = kDialY - cosf(angle * kPi / 180.0f) * radius;
}

// The gangs' respect: each one's sign in a ring that fills to the right in green or to the left in red.
void DrawGangs(const Canvas& c, Player* pPlayer, f32 y, f32 size, f32 middle = kDialX)
{
    s32 count = 0;
    for (Gang* pGang = gGangPool_CA8 ? gGangPool_CA8->FirstGang() : NULL; pGang; pGang = gGangPool_CA8->NextGang())
    {
        count += pGang->mArrowColour >= 1 && pGang->mArrowColour <= 7 ? 1 : 0;
    }
    s32 i = 0;
    for (Gang* pGang = count ? gGangPool_CA8->FirstGang() : NULL; pGang; pGang = gGangPool_CA8->NextGang())
    {
        if (pGang->mArrowColour < 1 || pGang->mArrowColour > 7)
        {
            continue;
        }
        const f32 x = middle + (static_cast<f32>(i++) - static_cast<f32>(count - 1) * 0.5f) * 104.0f * size;
        const f32 respect = static_cast<f32>(static_cast<s8>(pGang->GetRespectForPlayer(pPlayer->get_idx()))) * 1.8f;
        Shade(c, x, y, 58 * size, 58 * size, 0.7f);
        Arc(c, 32 * size, 39 * size, 0, 360, 1, 1, 1, 0.16f, x, y);
        if (respect > 0.0f)
        {
            Arc(c, 32 * size, 39 * size, 0, fminf(respect, 180.0f) * 2.0f, 0.35f, 0.90f, 0.35f, 1, x, y);
        }
        else
        {
            Arc(c, 32 * size, 39 * size, 360.0f + fmaxf(respect, -180.0f) * 2.0f, 360, 0.92f, 0.22f, 0.20f, 1, x, y);
        }
        DrawSprite(c, static_cast<s16>(pGang->mArrowColour + 63), x, y, 46 * size, palette_types_enum::sprites_2, 0);
    }
}

// The wanted level: six places for the heads, the ones that count lit.
template <typename Place>
void DrawHeads(const Canvas& c, f32 size, Place&& place)
{
    const s32 level = gHud_2B00->mWantedLevel.mCopLevel;
    for (s32 i = 0; i < 6; i++)
    {
        f32 x, y;
        place(i, &x, &y);
        const s16 frame = i < level ? static_cast<s16>(gHud_2B00->mWantedLevel.mCopHeads[i].mFrame) : 0;
        DrawSprite(c, static_cast<s16>(frame + 14), x, y, i < level ? size : size * 0.8f, palette_types_enum::sprites_2, 0, i < level ? 1.0f : 0.25f);
    }
}

// A sign and its number.
void DrawCount(const Canvas& c, s16 sprite, s32 number, f32 x, f32 y, f32 size)
{
    DrawSprite(c, sprite, x, y, size, palette_types_enum::sprites_2, 0);
    PanelNumber(c, number, x + size * 0.68f, y - size * 0.54f, size * 1.08f, false);
}

// The card beside the radar: the sprite of what the player looks at, or his gun points at. To read it he turns his eyes to
// the wrist, so with no gun in the hand it keeps the last thing he looked at for a moment, not what his eyes brushed on the way.
void DrawCard(const Canvas& c, bool shown, f32 dt)
{
    struct Seen
    {
        int mType = -1, mPalette = 0;
        short mSprite = 0, mRemap = 0;
        bool operator==(const Seen& o) const
        {
            return mType == o.mType && mPalette == o.mPalette && mSprite == o.mSprite && mRemap == o.mRemap;
        }
    };
    static Seen sSeen, sCard;
    static f32 sFor, sAge = 100.0f, sOut;
    const bool gun = PortVRPlay::Gun().mDrawn;
    Seen now;
    const bool any = (gun || !shown) && PortFrame3D::TppAimedSprite(&now.mType, &now.mSprite, &now.mPalette, &now.mRemap);
    sFor = any && now == sSeen ? sFor + dt : 0.0f;
    sSeen = any ? now : Seen();
    sAge = fminf(sAge + dt, 100.0f);
    if (any && sFor > (gun ? 0.05f : 0.20f))
    {
        sCard = now;
        sAge = 0.0f;
    }
    const f32 keeps = gun ? 1.5f : 8.0f;
    sOut += ((sAge < keeps ? 1.0f : 0.0f) - sOut) * (1.0f - expf(-dt / 0.09f));
    if (!shown || sOut < 0.03f || sCard.mType < 0)
    {
        return;
    }
    const f32 x = kDialX + 285.0f, y = kDialY - 20.0f;
    Shade(c, x, y, 112 * sOut, 112 * sOut, 0.85f);
    Arc(c, 98 * sOut, 102 * sOut, 0, 360, 1, 1, 1, 0.22f, x, y);
    PortMinimap::DrawHudSprite(sCard.mType, sCard.mSprite, sCard.mPalette, sCard.mRemap, c.X(x), c.Y(y), 132.0f * sOut * c.mUi, 1.0f);
}

void DrawWatch(const Canvas& c, Player* pPlayer, bool shown, f32 dt)
{
    static Pop sArmour;
    Ped* pPed = pPlayer->GetPlayerPed();
    const s32 health = pPed && pPed->get_health() > 0 ? pPed->get_health() : 0;
    const s32 armour = pPlayer->mPowerUpTimers[power_up_indices::Armor_3];
    const f32 plated = sArmour.Step(armour, armour > 0, dt);
    DrawCard(c, shown, dt);
    if (!shown)
    {
        return;
    }
    // The dial. Its edge is soft, so that it lies on the arm and has no rim.
    Shade(c, kDialX, kDialY, 235, 235, 0.55f);
    f32 radar[4] = {c.X(kDialX - kDialRadar), c.Y(kDialY - kDialRadar), c.X(kDialX + kDialRadar), c.Y(kDialY + kDialRadar)};
    PortMinimap::DrawIn(radar);
    Arc(c, kDialRadar - 46, kDialRadar + 1, 0, 360, 0.02f, 0.02f, 0.03f, 0.92f, kDialX, kDialY, 0.0f);
    // The health up its left side, the armour up its right one. Little health beats.
    const f32 beat = health <= 30 ? 0.65f + 0.35f * sinf(static_cast<f32>(SDL_GetTicks() % 100000) * 0.012f) : 1.0f;
    const f32 kFrom = 212.0f, kTo = 328.0f;
    Arc(c, kArcIn, kArcOut, kFrom, kTo, 0.02f, 0.02f, 0.03f, 0.45f);
    Arc(c, kArcIn, kArcOut, kFrom, kFrom + (kTo - kFrom) * fminf(static_cast<f32>(health) / 100.0f, 1.0f), 0.90f, 0.20f, 0.20f, beat);
    if (plated > 0.0f)
    {
        const f32 full = fminf(static_cast<f32>(armour) / 10.0f, 1.0f);
        Arc(c, kArcIn, kArcOut, 360 - kTo, 360 - kFrom, 0.02f, 0.02f, 0.03f, 0.45f * plated);
        Arc(c, kArcIn, kArcOut, 360 - kFrom - (kTo - kFrom) * full, 360 - kFrom, 0.62f, 0.74f, 0.88f, plated);
    }
    PanelNumber(c, health, kDialX - 126, kDialY + 146, 42, true);
    if (plated > 0.0f)
    {
        PanelNumber(c, armour, kDialX + 126, kDialY + 146, 42, false);
    }
    DrawClockSa(PartOf(c, kRight - kClockWidth * 0.5f, kClockGlyphTop, kDialX, 14, 3.0f));
    // The wanted level round the health.
    DrawHeads(c, 58, [](s32 i, f32* pX, f32* pY) { Round(238.0f + 16.0f * static_cast<f32>(i), 208, pX, pY); });
    // Under the dial the cash between the lives and the multiplier, and the gangs' respect.
    const f32 kRow = 462.0f;
    Shade(c, kDialX, kRow, 390, 52, 0.6f);
    DrawMoneySa(PartOf(c, kRight - 43.0f, kMoneyDollarTop + 8.0f, kDialX, kRow, 2.7f), pPlayer);
    DrawCount(c, 17, pPlayer->mLives.get_value(), kDialX - 265, kRow, 44);
    DrawCount(c, 18, pPlayer->mMultipliers.get_value(), kDialX + 195, kRow, 44);
    DrawGangs(c, pPlayer, 548.0f, 1.15f);
}

// What is to be done with the magazine now.
const wchar_t* HintText(PortVRPlay::Hint hint)
{
    switch (hint)
    {
        case PortVRPlay::kHintBelt:
            return PortSettings::Translate(L"GRIP A MAGAZINE AT YOUR BELT");
        case PortVRPlay::kHintInsert:
            return PortSettings::Translate(L"BRING IT TO THE GUN");
        case PortVRPlay::kHintEject:
            return PortSettings::Translate(L"EMPTY: PRESS B");
        case PortVRPlay::kHintWait:
            return PortSettings::Translate(L"RELOADING");
        default:
            return NULL;
    }
}

// How much of a weapon is left, as the usual HUD says it.
void PanelAmmo(const Canvas& c, const Player* pPlayer, s32 weapon, f32 x, f32 y, f32 height, bool right)
{
    const Weapon* pWeapon = weapon >= 0 && weapon < 28 ? pPlayer->mWeapons[weapon] : NULL;
    if (!pWeapon || weapon == weapon_type::car_bomb || weapon == weapon_type::car_bomb + 1)
    {
        return;
    }
    const u8 clips = const_cast<Weapon*>(pWeapon)->get_ammo_clips();
    if (clips == 0xFF)
    {
        PanelText(c, L"K.F.", x, y, height, right ? 1 : -1, 200);
    }
    else
    {
        PanelNumber(c, clips, x, y, height, right);
    }
}

void DrawGunDial(const Canvas& c, Player* pPlayer, bool shown, f32 dt)
{
    static Pop sGangs, sGun, sName;
    Ped* pPed = pPlayer->IsRemoteControlActive() ? pPlayer->GetActivePed() : pPlayer->GetPlayerPed();
    Car* pCar = pPed ? pPed->mCar : NULL;
    const PortVRPlay::GunState gun = PortVRPlay::Gun();
    const s32 weapon = pCar ? pPlayer->mCurrWeaponIdx : gun.mWeapon;
    const bool have = weapon >= 0 && weapon < 28 && pPlayer->mWeapons[weapon];
    const bool more = PortVRPlay::WristLook(1) > 0.5f;
    const wchar_t* pHint = pCar ? NULL : HintText(gun.mHint);
    // A gun in the holster shows itself for a moment after it was changed or put away.
    const f32 out = sGun.Step(weapon * 2 + (gun.mDrawn ? 1 : 0), have && (pCar || gun.mDrawn || more), dt);
    const f32 name = sName.Step(pCar ? pCar->mCarId : -1, false, dt);
    const f32 gangs = sGangs.Step(0, more && !pHint, dt);
    if (!shown)
    {
        return;
    }
    const f32 kFrom = -130.0f, kSweep = 260.0f; // the arc is open below
    if (pCar)
    {
        static f32 sSpeed;
        const Fix16 velocity = pCar->IsTrainModel() ? pCar->GetCarLinearSpeed() : pCar->GetVelocity();
        const f32 kmh = velocity.ToFloat() / kSpeedTick * kSpeedCellMetres * 3.6f;
        sSpeed += (kmh - sSpeed) * 0.2f;
        const f32 speed = fabsf(sSpeed), part = fminf(speed / 200.0f, 1.0f);
        Shade(c, kDialX, kDialY, 215, 215, 0.75f);
        Arc(c, kArcIn, kArcOut, kFrom, kFrom + kSweep, 1, 1, 1, 0.14f);
        Arc(c, kArcIn, kArcOut, kFrom, kFrom + kSweep * part, 0.96f, 0.80f - 0.55f * part, 0.28f - 0.10f * part, 1);
        const s32 number = static_cast<s32>(speed + 0.5f);
        const f32 wide = 11.0f * 116.0f / 20.0f * (number > 99 ? 3.0f : (number > 9 ? 2.0f : 1.0f));
        PanelNumber(c, number, kDialX + wide * 0.5f, 158, 116, true);
        PanelText(c, L"KM/H", kDialX, 282, 40, 0);
        const Weapon* pWeapon = have ? pPlayer->mWeapons[weapon] : NULL;
        if (pWeapon && const_cast<Weapon*>(pWeapon)->get_ammo_clips())
        {
            DrawSprite(c, static_cast<s16>(weapon + 85), kDialX - 34, 366, 76, palette_types_enum::sprites_2, 0);
            PanelAmmo(c, pPlayer, weapon, kDialX + 14, 346, 40, false);
        }
        if (name > 0.0f && gangs < 0.5f)
        {
            Shade(c, kDialX, 442, 210 * name, 44 * name, 0.6f);
            PanelText(c, pCar->GetCarStr(), kDialX, 442 - 24 * name, 48 * name, 0, 420);
        }
    }
    else if (have && out > 0.0f)
    {
        const f32 dim = gun.mDrawn ? 1.0f : 0.5f;
        Shade(c, kDialX, kDialY, 215 * out, 215 * out, 0.75f * dim);
        DrawSprite(c, static_cast<s16>(weapon + 85), kDialX, gun.mCounts ? 178.0f : 200.0f, 150 * out, palette_types_enum::sprites_2, 0, dim);
        if (gun.mCounts)
        {
            // The magazine is the arc, a mark for each round (up to thirty); it runs out from its end, and little of it is red.
            const s32 cells = gun.mSize > 30 ? 30 : (gun.mSize > 0 ? gun.mSize : 1);
            const f32 step = kSweep / static_cast<f32>(cells), gap = fminf(step * 0.28f, 2.6f);
            const s32 lit = gun.mIn && gun.mSize > 0 ? (gun.mRounds * cells + gun.mSize - 1) / gun.mSize : 0;
            const bool low = lit * 4 <= cells;
            for (s32 i = 0; i < cells; i++)
            {
                const f32 from = kFrom + step * static_cast<f32>(i) + gap * 0.5f;
                if (i < lit)
                {
                    Arc(c, kArcIn * out, kArcOut * out, from, from + step - gap, low ? 0.92f : 0.98f, low ? 0.22f : 0.80f, low ? 0.20f : 0.30f, dim);
                }
                else
                {
                    Arc(c, (kArcIn + 4) * out, (kArcOut - 4) * out, from, from + step - gap, 1, 1, 1, 0.18f);
                }
            }
            if (gun.mIn)
            {
                const f32 tall = 88.0f * out, wide = 11.0f * tall / 20.0f * (gun.mRounds > 99 ? 3.0f : (gun.mRounds > 9 ? 2.0f : 1.0f));
                PanelNumber(c, gun.mRounds, kDialX + wide * 0.5f, 246, tall, true);
            }
            const s32 belt = gun.mBelt > 999 ? 999 : gun.mBelt;
            const f32 wide = 11.0f * 44.0f / 20.0f * (belt > 99 ? 3.0f : (belt > 9 ? 2.0f : 1.0f));
            PanelNumber(c, belt, kDialX + wide * 0.5f, 346, 44 * out, true);
        }
        else
        {
            const u8 clips = pPlayer->mWeapons[weapon]->get_ammo_clips();
            const f32 wide = 11.0f * 72.0f / 20.0f * (clips > 99 ? 3.0f : (clips > 9 ? 2.0f : 1.0f));
            PanelAmmo(c, pPlayer, weapon, clips == 0xFF ? kDialX - 40 : kDialX - wide * 0.5f, 282, 72 * out, false);
        }
    }
    if (pHint)
    {
        const f32 beat = 1.0f + 0.05f * sinf(static_cast<f32>(SDL_GetTicks() % 100000) * 0.009f);
        Shade(c, kDialX, 436, 330, 58, 0.85f);
        PanelText(c, pHint, kDialX, 436 - 26 * beat, 52 * beat, 0, 590 * beat);
    }
    if (gangs > 0.0f)
    {
        DrawGangs(c, pPlayer, pCar || (have && out > 0.5f) ? 432.0f : kDialY, (pCar || (have && out > 0.5f) ? 1.0f : 1.5f) * gangs);
    }
    // The power-ups stand round the dial, up its outer sides; with no dial they lie in a row across the wrist.
    s32 count = 0;
    for (s32 i = 0; i < 17; i++)
    {
        count += i != power_up_indices::Armor_3 && pPlayer->mPowerUpTimers[i] && count < 6 ? 1 : 0;
    }
    const bool dial = pCar || (have && out > 0.5f);
    s32 slot = 0;
    for (s32 i = 0; i < 17 && slot < 6; i++)
    {
        if (i != power_up_indices::Armor_3 && pPlayer->mPowerUpTimers[i])
        {
            f32 x, y;
            Round((slot % 2 ? -1.0f : 1.0f) * (62.0f + 20.0f * static_cast<f32>(slot / 2)), 204, &x, &y);
            if (!dial)
            {
                x = kDialX + (static_cast<f32>(slot) - static_cast<f32>(count - 1) * 0.5f) * 78.0f;
                y = kDialY - (gangs > 0.0f ? 105.0f * gangs : 0.0f);
            }
            DrawSprite(c, static_cast<s16>(i + 141), x, y, 62, palette_types_enum::sprites_2, 0);
            slot++;
        }
    }
}
} // namespace

void DrawWrists()
{
    Player* pPlayer = gGame_0x40 ? gGame_0x40->mLocalPlayer : NULL;
    if (!pPlayer || !gHud_2B00 || !gViewCamera || !gGtx_0x106C || !gTextureCache_15D8)
    {
        return;
    }
    const bool open[2] = {PortVR::WristOpen(0), PortVR::WristOpen(1)};
    const f32 dt = WristSeconds();
    const f32 k = fminf(fminf(static_cast<f32>(gViewCamera->mScreenPxWidth) / (2.0f * kPanelW), static_cast<f32>(gViewCamera->mScreenPxHeight) / kPanelH), 1.0f);
    sPanelSlot = 0;
    for (s32 hand = 0; hand < 2; hand++)
    {
        Canvas c;
        c.mUi = k;
        c.mRight = (static_cast<f32>(hand) * kPanelW + kRight) * k;
        c.mTop = 0.0f;
        c.mBottom = kPanelH * k;
        // A shut one is not drawn, but it still sees what changes.
        hand ? DrawGunDial(c, pPlayer, open[1], dt) : DrawWatch(c, pPlayer, open[0], dt);
    }
    if (!open[0] && !open[1])
    {
        return;
    }
    PortVR::TakeWrist(PortPass3D::Renderer(), 2.0f * kPanelW * k, kPanelH * k);
}

// Ahead of the player: what to do while the gun has no magazine, for who does not look at his wrist.
void DrawWristHint()
{
    const PortVRPlay::Hint hint = PortVRPlay::Gun().mHint;
    if ((hint == PortVRPlay::kHintBelt || hint == PortVRPlay::kHintInsert) && !PortPauseMenu::IsOpen() && !gHud_2B00->mBrief.mCurrBriefs)
    {
        PanelText(MakeCanvas(), HintText(hint), 320, 372, 15, 0, 400);
    }
}

void DrawStatus(f32 scale, f32 canvasLeft, f32 canvasTop, f32 left, f32 top, f32 right, f32 bottom)
{
    Player* pPlayer = gGame_0x40 ? gGame_0x40->mLocalPlayer : NULL;
    if (!pPlayer || !gHud_2B00 || !gGtx_0x106C || !gTextureCache_15D8)
    {
        return;
    }
    Canvas c;
    c.mUi = scale;
    c.mRight = canvasLeft + kRight * scale;
    c.mTop = canvasTop;
    c.mBottom = canvasTop + 480.0f * scale;
    sPanelSlot = 0;
    const f32 middle = (left + right) * 0.5f, row = top + (bottom - top) * 0.27f;
    DrawHeads(c, 30, [&](s32 i, f32* pX, f32* pY) { *pX = left + 24.0f + 30.0f * static_cast<f32>(i); *pY = row; });
    DrawMoneySa(PartOf(c, kRight - 43.0f, kMoneyDollarTop + 8.0f, middle, row, 1.5f), pPlayer);
    DrawCount(c, 17, pPlayer->mLives.get_value(), right - 150.0f, row, 21);
    DrawCount(c, 18, pPlayer->mMultipliers.get_value(), right - 66.0f, row, 21);
    DrawGangs(c, pPlayer, top + (bottom - top) * 0.74f, 0.50f, middle);
}
