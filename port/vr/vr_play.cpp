// reG2-3D, PLAN-VR: the controllers in the game (see vr_play.hpp).
#include "vr_play.hpp"
#include "vr_menu.hpp"
#include "vr_people.hpp"

#if defined(REG2_VR)

#include "Car.hpp"
#include "CarPhysics.hpp"
#include "Frontend.hpp"
#include "Game.hpp"
#include "Hud.hpp"
#include "ObjectPool.hpp"
#include "Object_5C.hpp"
#include "Ped.hpp"
#include "Player.hpp"
#include "Weapon.hpp"
#include "driving.hpp"
#include "enums.hpp"
#include "../3D/frame3d.hpp"
#include "input_bits.hpp"
#include "models3d_draw.hpp"
#include "modmenu.hpp"
#include "particles.hpp"
#include "pause_menu.hpp"
#include "radio_dial.hpp"
#include "saves.hpp"
#include "settings.hpp"
#include "weapon_wheel.hpp"
#include "winmain.hpp"

#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool port_GameRunning();
bool port_QuitMessageShown();
bool port_MovieShowing();

using namespace PortVR;

namespace PortVRPlay
{
namespace
{
const float kWristPixel = 0.20f / 640.0f;     // metres a pixel of the wrists' panels, at VR HUD SIZE 100
const float kEmptyHand = 0.5f;                // seconds after a throw till the hand has the next one
const float kCellsPerMetre = 1.0f / 4.15f; // kMetresPerCell of frame3d.cpp
// The controls by their number (compat/src/pad.cpp).
enum
{
    kForward = 0,
    kBack = 1,
    kLeft = 2,
    kRight = 3,
    kAttack = 4,
    kEnterExit = 5,
    kHandbrakeJump = 6,
    kPrevWeapon = 7,
    kNextWeapon = 8,
    kHornTaunt = 9,
    kPrevStation = 13,
    kNextStation = 14,
    kSprint = 15,
    kWheel = 16,
    kPunch = 17,
    kAim = 19,
    kControls = 20,
};

const bool sDbg = getenv("REG2_VR_DEBUG") != nullptr;

Rig sRig;
bool sHaveRig;
bool sPutAway;           // seen from outside: draw or put away, for the next step
int sPutAwayWeapon = -1; // what was put away
unsigned sSeen;          // the headset's frame the edges below were read from
bool sGrip[2], sGripNew[2], sGripOff[2];
bool sTrigger[2];        // past the point a gun fires at
bool sButtonB, sMenuDown;
Uint64 sMenuSince, sStartUntil, sPulseUntil[kControls];
int sView; // PortVRPlay::View
// A button with two uses: a tap, told as it is let go, and a hold, told while it is still down.
struct TapHold
{
    bool mDown = false;
    Uint64 mSince = 0; // 0 once the hold was told, or when it was not pressed in the game
    bool mTap = false, mHeld = false;
    void Update(bool down, bool may, Uint64 now)
    {
        mTap = !down && mDown && mSince && may;
        mSince = !may ? 0 : (down && !mDown ? now : mSince);
        mHeld = down && mSince && now - mSince >= 450;
        mSince = mHeld ? 0 : mSince;
        mDown = down;
    }
};
TapHold sTapX, sTapY;
bool sStale[kControls];  // held since before it meant anything (Control)
bool sSprint;            // a click of the left stick, till the stick is let go
Fingers sFingers[2];
Swing sSwing[2];
Waving sWaving[2];
bool sWaves[2];          // this frame
bool sStrikes[2];        // a blow begins, for this frame's PlaceHands
Vec sHardest[2];         // the hand's greatest speed of the last moment: at the blow itself it is already stopped
float sHardestAge[2];
Vec sPressed[2];         // how far the player's own hand is past where it was stopped, in the level
int sBlowSteps;          // the steps a blow still holds the attack down
StickTurn sTurn;
SteeringWheel sSteer;
SteerFeel sFeel;
float sWheels;           // what the front wheels get of the steering wheel, -1 (right) .. 1 (left)
bool sByWheel;           // the wheel steers, else the stick
bool sWheelDrive;        // the wheel was the last to steer this car: WheelDrives
struct Still
{
    Vec mHub, mAxis, mUp, mRight;
    bool mOn = false;
};
Still sStill;            // where the wheel stands for the hands that turn it (StillWheel)
float sRimEase[2];       // 0 the hand is free .. 1 it is on the rim
Magazine sMagazine;
bool sPulling;           // the left hand has closed on the magazine in the gun
Vec sPullFrom;           // where it was from the well then
bool sMagazineAway = true; // the magazine in the hand has been away from the gun, so it may go in
// A magazine that falls: in the level's own measure.
struct Falling
{
    int mModel = -1;
    Vec mAt, mSpeed, mAhead, mTop;
    float mAge = 0.0f;
    bool mLies = false;
};
Falling sFalling;
int sDraw = -2;          // the weapon a hand has drawn from its holster, for the next step; -2 none, -1 the fists
bool sTwoHands;
float sTwoEase;
float sBodyYaw;          // the torso against the player's own space
float sPendingTurn;
Carry sCarry;            // the one gun he carries (VR CARRY)
enum
{
    kAskNothing = 0,
    kAskDraw,
    kAskStow,
    kAskEither,
};
int sCarryAsk;           // what a hand or the button asked of it, for the next step
bool sNextWas, sPrevWas;
Vec sPieFrom;            // where the right hand was as the weapon wheel came up
bool sPieWas;
RoomWalk sRoom;
Vec sRoomPush;
float sWasAt[3];
bool sHaveWas;
Vec sShown[2];           // where the hands are in the level, held off by what is solid
bool sShownOk[2];
Vec sInside[2];          // and where they are in the cabin, in the model's own measure
bool sInsideOk[2], sInsideTouch[2];
Solid sTouch[2];
bool sBarred[2];         // the gun's muzzle is in a wall
// The pair of pistols, each hand's gun on its own: its own trigger, its own time between two shots, its own way.
struct PairGun
{
    bool mStale = false; // the trigger is held since before it meant anything
    bool mTap = false;   // pulled since the last step, though it may be let go of by now
    int mDue = 0;        // the steps a shot still waits for the game to ask for it
    int mWait = 0;       // the steps till it may fire again
    float mKick = 0.0f, mKickSpeed = 0.0f; // the spring of its recoil
};
PairGun sPair[2];
bool sPairStep;          // this step's shots are the hands' own
bool sPairOdd;           // one round of the game's is a shot of each gun: every second shot takes it
int sFiring = -1;        // the hand whose shot is being made
struct
{
    int mHand = 0;
    Uint64 mAt = 0;
} sFlashes[4];           // the shots whose flash has not been drawn yet, the oldest first
int sFlashCount;
bool sNearHolster[2], sNearThing[2];
bool sGrab[2];           // a hand closed on something in the street, for the next step
float sGrabAt[2][3];
// The phones whose hooks the last frame drew, and the receiver he holds.
struct Phone
{
    int mId = 0;
    Vec mHook; // in the level
    bool mRings = false;
};
Phone sPhones[32];
bool sPhoneRang[32];      // for the log
int sPhoneCount;
struct Call
{
    int mHand = -1; // -1: no receiver is off its hook
    int mId = 0;
    Vec mMouth;     // the lower end of the receiver, in the level
    float mAtEar = 0.0f;
    bool mAnswer = false; // for the next step
};
Call sCall;
bool sAnswering;         // the game's touch of the phone comes from the hand
bool sSqueezed[2];       // the grips as they are: sGrip leaves out the hand that holds a receiver
// A cigarette, lit with the grip at the mouth; the hand's trigger draws on it, letting go of the grip throws it away.
struct Cigarette
{
    int mHand = -1;       // -1: he has none
    float mAge = 0.0f;    // since it was lit
    bool mAtMouth = false;
    bool mDraws = false;  // the trigger is pulled at the mouth
    float mBreath = 0.0f; // seconds of smoke he has drawn in
    Vec mLit;             // its two ends, in the level
};
Cigarette sSmoke;
float sExhale;           // seconds of breath still to go
Falling sStub;           // the one thrown away
struct Puff
{
    Vec mAt, mSpeed;
    float mAge = 0.0f, mLife = 0.0f, mFrom = 0.0f, mTo = 0.0f, mThick = 0.0f, mTurn = 0.0f;
    int mPicture = 0;
};
Puff sPuffs[96];
// The hand is taken: its grip and its trigger are not for anything else.
bool Holds(int hand)
{
    return sCall.mHand == hand || sSmoke.mHand == hand;
}
const float kReceiverHalf = 0.10f; // metres from the fist to the middle of either cup
bool sAtRadio, sRadioHeld, sAtBrake, sBrake;
float sBrakeFrom;
BrakeLever sLever;       // the handbrake's lever, where the vehicle has one
float sLeverEase[2];     // 0 the hand is free .. 1 it is on the grip
// The tank's gun, worked by hand (InGunRoom).
BrakeLever sFire;        // the lever on its breech
float sFireEase[2];
bool sAtGun;             // the right hand has that lever: its trigger fires too
bool sLoaded = true;     // a round is in the breech
int sShellHand = -1;     // the hand that has a round from the rack
float sShellGuide;       // how far that one is drawn into line with the breech
struct Tossed            // a round let go, or the empty case: in the player's own space, which goes with the room
{
    int mModel = -1;
    Vec mAt, mSpeed, mTop, mAhead;
    float mAge = 0.0f;
};
Tossed sTossed;
Vec sThrow;              // the way the hand last flew (a network game, where the game itself throws)
float sThrowAge = 1.0f;
Throwing sThrowing;      // the right hand's swing
bool sPinTrigger, sPinGrip; // the grenade is held by the trigger, by the grip
float sPinFor;           // for how long the trigger has held it
int sThrowSteps;         // a throw waits for the game's next step: the steps it still may
Vec sThrowSpeed;         // it, in the level, metres a second
float sThrowAt[3];
bool sThrowStow;         // GRIP: HOLD, the hand that threw is empty and goes on so
float sSinceThrow = 10.0f;
int sThrows;             // since the game was started
// What flies: it falls as a stone does, not as the game's own throws do (their fall grows quicker all the time).
struct Flight
{
    Object* mpThing = nullptr;
    const Sprite* mpSprite = nullptr;
    int mModel = 0, mAge = 0;
    Fix16 mSpeed, mFall;
};
Flight sFlights[8];
float sSinceDraw = 1.0f; // seconds since a holster was reached for
bool sAttackWas;

Cabin sCabin;
int sCabinAge = 1000;
bool sInCar, sHorn;
bool sAtDoor;            // the hand is at the inside handle
float sDark, sHoldDark, sVignette, sBoardFor;
Vec sSettle; // how far the head still is from the seat it has climbed into (or the pavement): that slides in under it
int sAway; // Scene::mAway, last frame's

// The controllers as the player has them: MOVE STICK changes the two sticks over.
bool ReadHands(Rig* pRig)
{
    if (!ReadRig(pRig))
    {
        return false;
    }
    if (PortSettings::VrStickRight())
    {
        Controller &left = pRig->mHand[0], &right = pRig->mHand[1];
        for (int i = 0; i < 2; i++)
        {
            const float stick = left.mStick[i];
            left.mStick[i] = right.mStick[i];
            right.mStick[i] = stick;
        }
        const bool click = left.mStickClick;
        left.mStickClick = right.mStickClick;
        right.mStickClick = click;
    }
    return true;
}

// A network game's weapons go by the game's own key presses alone, so there every weapon stays in the hand it is in.
bool OneGun()
{
    return PortSettings::VrCarry() == 0 && !IsNetworkGame() && sView == kViewEyes;
}

Player* Local()
{
    return gGame_0x40 ? gGame_0x40->mLocalPlayer : nullptr;
}

// The weapon in his hand on foot, -1 for the fists.
int WeaponInHand(Player* p)
{
    const int weapon = p && p->mPlayerPed && !p->mPlayerPed->get_car() ? p->mCurrWeaponIdx : -1;
    return weapon >= 0 && weapon < Magazine::kTypes && p->mWeapons[weapon] && p->mWeapons[weapon]->HasAmmo() ? weapon : -1;
}

// A pistol in each hand, and each hand fires its own. In a network game only key presses reach the others, and with one
// controller there is one trigger: there the pair fires together, as the game has it.
bool Pair()
{
    return sView == kViewEyes && !sInCar && !IsNetworkGame() && sRig.mHand[0].mOn && sRig.mHand[1].mOn &&
           WeaponInHand(Local()) == weapon_type::dual_pistol;
}

// The guns that count every round (Weapon::DecreaseAmmo); the others are counted in tens.
int RoundsLeft(const Weapon* pWeapon, int type)
{
    const int raw = pWeapon->get_ammo();
    const bool each = type == weapon_type::smg || type == weapon_type::silence_smg || type == weapon_type::flamethrower ||
                      type == weapon_type::shocker;
    return pWeapon->is_infinite_ammo() ? 9999 : (each ? raw : (raw + 9) / 10);
}

bool IsLong(int weapon)
{
    return weapon == weapon_type::smg || weapon == weapon_type::silence_smg || weapon == weapon_type::shotgun ||
           weapon == weapon_type::rocket || weapon == weapon_type::flamethrower || weapon == weapon_type::shocker;
}

bool IsThrown(int weapon)
{
    return weapon == weapon_type::molotov || weapon == weapon_type::grenade;
}

// The hand itself throws. In a network game only key presses reach the others, so there the game's own throw stays.
bool HandThrows(int weapon)
{
    return IsThrown(weapon) && !IsNetworkGame() && sView == kViewEyes;
}

bool IsBlow(int weapon)
{
    return weapon < 0 || weapon == weapon_type::electro_batton;
}

ReloadMode Reload()
{
    return sView == kViewEyes ? static_cast<ReloadMode>(PortSettings::VrReload()) : kReloadAuto;
}

void Pulse(int control)
{
    sPulseUntil[control] = SDL_GetTicks() + 120;
}

bool Pulsing(int control)
{
    return SDL_GetTicks() < sPulseUntil[control];
}

bool InMenu()
{
    return !port_GameRunning() || port_QuitMessageShown() || PortPauseMenu::IsOpen() || PortModMenu::IsOpen();
}

bool PieOpen()
{
    return PortWeaponWheel::Open() || PortRadioDial::Open();
}

// The places of ALL ON THE BODY: what hangs at each, and which of it the hand gets, the one it had there last.
struct Place
{
    Holster mAt;
    int mCount;
    int mTypes[6];
    int mLast;
};
Place sPlaces[] = {
    {kHipRight, 2, {weapon_type::pistol, weapon_type::dual_pistol}, -1},
    {Holster::kBack, 6, {weapon_type::smg, weapon_type::silence_smg, weapon_type::shotgun, weapon_type::rocket, weapon_type::flamethrower, weapon_type::shocker}, -1},
    {kChest, 2, {weapon_type::grenade, weapon_type::molotov}, -1},
    {kHipLeft, 1, {weapon_type::electro_batton}, -1},
};

Place* PlaceOf(int weapon)
{
    for (Place& place : sPlaces)
    {
        for (int i = 0; i < place.mCount; i++)
        {
            if (place.mTypes[i] == weapon)
            {
                return &place;
            }
        }
    }
    return nullptr;
}

// -2: nothing hangs there.
int WeaponAt(const Player* p, const Place& place)
{
    const auto has = [p](int type) { return type >= 0 && p->mWeapons[type] && p->mWeapons[type]->HasAmmo(); };
    int found = has(place.mLast) ? place.mLast : -2;
    for (int i = 0; found < 0 && i < place.mCount; i++)
    {
        found = has(place.mTypes[i]) ? place.mTypes[i] : -2;
    }
    return found;
}

// GRIP: HOLD, the gun is in the hand only while it is squeezed. Not in a network game (OneGun).
bool HoldToKeep()
{
    return PortSettings::VrGripHold() && !IsNetworkGame() && sView == kViewEyes;
}

// The gun in the hand goes back to where it hangs, at the next step.
void PutAway()
{
    if (OneGun())
    {
        sCarryAsk = kAskStow;
        return;
    }
    sDraw = -1;
    sSinceDraw = 0.0f;
    Buzz(1, 0.55f, 0.05f);
}

// Whether a hand is where the gun hangs.
bool AtGun(int hand)
{
    const Holster at = HolsterAt(sRig.mHand[hand].mGrip.mAt, sRig.mHead, sBodyYaw);
    return at == Holster::kBack || at == kHipRight;
}

// What lies in the street that a hand can take: a pickup within its reach, lower than the hand or as high.
Object* InReach(const float at[3])
{
    if (!gObject_2C_Pool)
    {
        return nullptr;
    }
    Object* pBest = nullptr;
    float best = 1.0f;
    for (Object* pObject = gObject_2C_Pool->GetFirstUsed(); pObject; pObject = pObject->mpNext)
    {
        Object& object = *pObject;
        if (object.mId == 0 || !object.mSprite || !object.mDefinition)
        {
            continue;
        }
        const int model = object.mModel;
        if (model != objects::secret_token_266 && !object.IsPickup())
        {
            continue;
        }
        const float dx = object.mSprite->mXy.x.ToFloat() - at[0], dy = object.mSprite->mXy.y.ToFloat() - at[1];
        const float above = at[2] - object.mSprite->mZpos.ToFloat();
        // What turns over the pavement is as large as a dustbin.
        const float away = sqrtf(dx * dx + dy * dy) / 0.28f;
        if (away < best && above > -0.08f && above < 0.38f)
        {
            best = away;
            pBest = &object;
        }
    }
    if (const char* pReach = sDbg ? getenv("REG2_VR_REACHDBG") : nullptr) // the things within so many cells
    {
        for (Object* p = gObject_2C_Pool->GetFirstUsed(); p; p = p->mpNext)
        {
            const float dx = p->mSprite ? p->mSprite->mXy.x.ToFloat() - at[0] : 9.0f, dy = p->mSprite ? p->mSprite->mXy.y.ToFloat() - at[1] : 9.0f;
            if (dx * dx + dy * dy < static_cast<float>(atof(pReach) * atof(pReach)))
            {
                fprintf(stderr, "[reach] model %d at %.2f %.2f z %.2f, the hand at %.2f %.2f z %.2f\n", static_cast<int>(p->mModel), dx + at[0], dy + at[1], p->mSprite->mZpos.ToFloat(), at[0], at[1], at[2]);
            }
        }
    }
    return pBest;
}

void ReachForHolster()
{
    Player* p = Local();
    if (!p || !p->mPlayerPed)
    {
        return;
    }
    if (OneGun())
    {
        // Behind the shoulder or at the hip, whichever the hand finds: the gun out of it, or back into it.
        if (AtGun(1))
        {
            sCarryAsk = PortSettings::VrGripHold() ? kAskDraw : kAskEither;
        }
        return;
    }
    // At its own place the gun in the hand is put away (with GRIP: HOLD as the hand lets go), at another one it is changed
    // for what hangs there. Which of several guns hangs there is the weapon wheel's to say: the last one in the hand.
    const int now = WeaponInHand(p);
    const Holster at = HolsterAt(sRig.mHand[1].mGrip.mAt, sRig.mHead, sBodyYaw);
    const Place* pOwn = PlaceOf(now);
    int want = -2;
    for (const Place& place : sPlaces)
    {
        if (place.mAt == at)
        {
            want = &place != pOwn ? WeaponAt(p, place) : (HoldToKeep() ? -2 : -1);
        }
    }
    if (sDbg && at != kNoHolster)
    {
        fprintf(stderr, "[vr] holster: weapon %d for %d\n", want, now);
    }
    if (want != -2)
    {
        sDraw = want;
        sSinceDraw = 0.0f;
        Buzz(1, 0.55f, 0.05f);
    }
}

int MagazineModel(int weapon);

// A magazine let go of, from the gun or from the hand: it drops to the ground and lies there for a while.
// `top` and `ahead`: the ways its upper end and its front look.
void LetFall(const Vec& at, const Vec& speed, const Vec& top, const Vec& ahead)
{
    const int model = MagazineModel(WeaponInHand(Local()));
    if (model < 0)
    {
        return;
    }
    const auto level = [](const PortPass3D::Vec3& v) { return Vec{v.mX, v.mY, v.mZ}; };
    sFalling = Falling();
    sFalling.mModel = model;
    sFalling.mAt = level(PlaceInLevel(at));
    sFalling.mSpeed = level(WayInLevel(Scale(speed, kCellsPerMetre)));
    sFalling.mAhead = level(WayInLevel(ahead));
    sFalling.mTop = level(WayInLevel(top));
    if (sDbg)
    {
        fprintf(stderr, "[vr] model %d falls from %.3f %.3f %.3f, its top %.2f %.2f %.2f\n", model, at.x, at.y, at.z, top.x, top.y, top.z);
    }
}

bool FallStep(Falling* pFalling, const Scene& scene, float lies, float outAt[3], float outAhead[3], float outTop[3])
{
    Falling& thing = *pFalling;
    if (thing.mModel < 0)
    {
        return false;
    }
    thing.mAge += scene.mDt;
    if (!thing.mLies)
    {
        thing.mSpeed.z -= 9.8f * kCellsPerMetre * scene.mDt;
        const Vec next = Add(thing.mAt, Scale(thing.mSpeed, scene.mDt));
        const float place[3] = {next.x, next.y, next.z};
        if (thing.mAge > 0.10f && scene.mSolid && scene.mSolid(place, 0.006f) != kFree)
        {
            thing.mLies = true; // on its side
            const Vec& lying = fabsf(thing.mTop.z) < 0.6f ? thing.mTop : thing.mAhead;
            const Vec flat = {lying.x, lying.y, 0.0f};
            thing.mTop = Length(flat) > 0.05f ? Unit(flat) : Vec{1.0f, 0.0f, 0.0f};
            thing.mAhead = {-thing.mTop.y, thing.mTop.x, 0.0f};
        }
        else
        {
            thing.mAt = next;
        }
    }
    if (thing.mAge > lies)
    {
        thing.mModel = -1;
        return false;
    }
    const Vec* pFrom[3] = {&thing.mAt, &thing.mAhead, &thing.mTop};
    float* pTo[3] = {outAt, outAhead, outTop};
    for (int i = 0; i < 3; i++)
    {
        pTo[i][0] = pFrom[i]->x;
        pTo[i][1] = pFrom[i]->y;
        pTo[i][2] = pFrom[i]->z;
    }
    return true;
}

void Fall(const Scene& scene, PortModels3DDraw::OwnBody* pBody)
{
    pBody->mLoose = FallStep(&sFalling, scene, 6.0f, pBody->mLooseAt, pBody->mLooseAhead, pBody->mLooseTop) ? sFalling.mModel : -1;
    pBody->mStub = FallStep(&sStub, scene, 12.0f, pBody->mStubAt, pBody->mStubAhead, pBody->mStubTop) ? sStub.mModel : -1;
}

// The gun he holds, as the magazine's place in it goes by it, and where the middle of a magazine that is in it is.
// It is the gun that is seen: behind the hand by its weight and kept off by what is solid (PlaceHands).
Pose sGunHeld;
bool sGunHeldOk;
Pose GunHeld()
{
    return sGunHeldOk && sView == kViewEyes ? sGunHeld : Pose{sRig.mHand[1].mGrip.mAt, sRig.mHand[1].mAim.mTurn};
}

// The magazine comes out of the gun and falls: the way it went in, and with the gun's own speed `speed`.
void FallOut(const Vec& speed)
{
    const int weapon = WeaponInHand(Local());
    const Pose gun = GunHeld();
    const Vec lies = LiesIn(WellOf(weapon)), front = {0.0f, lies.z, -lies.y};
    LetFall(MiddleIn(gun, weapon), Add(speed, Scale(WayOut(gun, weapon), weapon == weapon_type::rocket ? 1.1f : 0.4f)),
            Turn(gun.mTurn, lies), Turn(gun.mTurn, front));
}

// The ways a hand's fingers and thumb go. A fist does not stand square on what it holds: at a straight wrist the handle leans
// ahead, and where the controller points lies near the way of the forearm. Taken from the handle alone the hands hung down
// from the wrists.
void HandWays(const Controller& c, Vec* pFingers, Vec* pThumb)
{
    const Vec fingers0 = Turn(c.mGrip.mTurn, {0.0f, -1.0f, 0.0f}), thumb0 = Turn(c.mGrip.mTurn, {0.0f, 0.0f, -1.0f});
    *pFingers = Unit(Add(Scale(fingers0, 0.4f), Scale(Turn(c.mAim.mTurn, {0.0f, 0.0f, -1.0f}), 0.6f)));
    *pThumb = Unit(Add(Scale(thumb0, 0.4f), Scale(Turn(c.mAim.mTurn, {0.0f, 1.0f, 0.0f}), 0.6f)));
}

// Near the opening the magazine in the hand is drawn into line with it: by how much, and the way there.
float sGuide;
Vec sGuideWay;

// The button on the gun: the magazine drops out; with none in, the next one goes in by itself after a moment.
void PressEject()
{
    const bool in = sMagazine.In();
    if (!sMagazine.Eject(Reload()))
    {
        return;
    }
    Buzz(1, 0.7f, 0.06f);
    sPulling = false;
    if (in && !sMagazine.In())
    {
        FallOut(sRig.mHand[1].mSpeed);
    }
}

// The off hand: it pulls the magazine out of the gun, takes a full one from the belt and brings it to the gun.
void WorkMagazine()
{
    const Controller& left = sRig.mHand[0];
    const int weapon = WeaponInHand(Local());
    if (Pair() && Reload() != kReloadAuto && left.mOn && sRig.mHand[1].mOn)
    {
        // Both hands are taken: the two guns brought down to the belt load themselves there. Once each time, so that arms
        // that hang down with full guns do nothing; empty ones load there without being lifted first.
        static bool sWasUp = true;
        const auto down = [](int hand) { return AtBelt(sRig.mHand[hand].mGrip.mAt, sRig.mHead, sBodyYaw); };
        const bool both = down(0) && down(1);
        const int before = sMagazine.Rounds();
        if (both && (sWasUp || before <= 0) && sMagazine.Eject(kReloadSimple))
        {
            if (sDbg)
            {
                fprintf(stderr, "[vr] both guns load at the belt, %d rounds were in\n", before);
            }
            Buzz(0, 0.7f, 0.06f);
            Buzz(1, 0.7f, 0.06f);
        }
        sWasUp = !both;
        sPulling = false;
        sGuide = 0.0f;
        return;
    }
    if (Reload() != kReloadManual || MagazineSize(weapon) <= 0 || !left.mOn || !sRig.mHand[1].mOn)
    {
        sMagazine.Drop();
        sPulling = false;
        sGuide = 0.0f;
        return;
    }
    const Pose gun = GunHeld();
    const Vec off = Sub(left.mGrip.mAt, gun.mAt);
    const float held = FromMagazine(gun, weapon, left.mGrip.mAt);
    if (sGripNew[0])
    {
        if (sMagazine.In() && held < kWellPull)
        {
            sPulling = true;
            sPullFrom = off;
        }
        else if (fminf(held, Length(off)) > 0.20f && AtBelt(left.mGrip.mAt, sRig.mHead, sBodyYaw) &&
                 (!sMagazine.In() || sMagazine.Rounds() < MagazineSize(weapon)) && sMagazine.Take())
        {
            sMagazineAway = true;
            Buzz(0, 0.6f, 0.06f);
        }
    }
    sPulling = sPulling && sGrip[0] && sMagazine.In();
    if (sPulling)
    {
        // Out of the gun the way it went in: down, and a rocket backwards. The left hand also carries a long gun by the same place, so
        // there its trigger is squeezed too; nobody carries the launcher by its rear end.
        const float out = Dot(Sub(off, sPullFrom), WayOut(gun, weapon));
        if (out > 0.08f && (!IsLong(weapon) || weapon == weapon_type::rocket || sTrigger[0]) && sMagazine.Pull())
        {
            sPulling = sMagazineAway = sTwoHands = false;
            Buzz(0, 0.7f, 0.06f);
            Buzz(1, 0.4f, 0.04f);
        }
    }
    if (sMagazine.InHand())
    {
        // It is the end of the magazine that has to come to the opening, not the hand: two controllers cannot come that close.
        Vec fingers, thumb, way;
        HandWays(left, &fingers, &thumb);
        const bool turned = ToWell(gun, weapon, left.mGrip.mAt, thumb, fingers, &way);
        const float away = Length(way);
        sMagazineAway = sMagazineAway || away > 0.13f;
        const float was = sGuide;
        sGuide = turned && sMagazineAway ? fminf(fmaxf((kWellGuide - away) / (kWellGuide - kWellReach), 0.0f), 1.0f) : 0.0f;
        sGuideWay = way;
        if (was <= 0.0f && sGuide > 0.0f)
        {
            Buzz(0, 0.25f, 0.02f);
        }
        if (!sGrip[0])
        {
            LetFall(left.mGrip.mAt, left.mSpeed, thumb, fingers);
            sMagazine.Drop(); // no round is lost: they are still counted on the belt
        }
        else if (sMagazineAway && turned && away < kWellReach)
        {
            if (sMagazine.In())
            {
                FallOut({}); // the old one makes room
            }
            if (sMagazine.Insert())
            {
                Buzz(0, 0.9f, 0.07f);
                Buzz(1, 0.6f, 0.05f);
            }
        }
    }
    else
    {
        sGuide = 0.0f;
    }
}

// A bottle or a grenade in the right hand: the trigger or the grip holds it, and it flies as the hand lets go. A short pull
// of the trigger alone lobs it where the hand points.
void HoldThrown(int weapon, float dt)
{
    const Controller& c = sRig.mHand[1];
    sSinceThrow += dt;
    if (!c.mOn || !HandThrows(weapon))
    {
        sThrowing.Reset();
        sPinTrigger = sPinGrip = false;
        return;
    }
    sThrowing.Feed(c.mSpeed, dt);
    static bool sWas;
    const bool pulled = sTrigger[1] && !sWas;
    sWas = sTrigger[1];
    if (sThrowSteps > 0 || sSinceThrow < kEmptyHand || PieOpen())
    {
        sPinTrigger = sPinGrip = false;
        return;
    }
    if (pulled)
    {
        sPinTrigger = true;
        sPinFor = 0.0f;
        Buzz(1, 0.35f, 0.03f);
    }
    // The grip that drew it may throw it too, once the hand has had time to come back from the holster.
    sPinGrip = sGrip[1] && (sPinGrip || sSinceDraw > 0.5f);
    sPinFor += dt;
    const bool byTrigger = sPinTrigger && !sTrigger[1], byGrip = sGripOff[1] && sSinceDraw > 0.5f;
    sPinTrigger = sPinTrigger && !byTrigger;
    if (!byTrigger && !byGrip)
    {
        return;
    }
    Vec speed;
    const bool swung = sThrowing.LetGo(&speed);
    if (!swung && byTrigger && sPinFor < 0.35f)
    {
        speed = Throwing::Lob(Turn(c.mAim.mTurn, {0.0f, 0.0f, -1.0f}));
    }
    else if (!swung)
    {
        return; // it stays in the hand
    }
    const PortPass3D::Vec3 way = WayInLevel(speed), at = PlaceInLevel(c.mGrip.mAt);
    sThrowSpeed = {way.mX, way.mY, way.mZ};
    sThrowAt[0] = at.mX;
    sThrowAt[1] = at.mY;
    sThrowAt[2] = at.mZ;
    if (sShownOk[1])
    {
        sThrowAt[0] = sShown[1].x; // the hand held off by a wall
        sThrowAt[1] = sShown[1].y;
        sThrowAt[2] = sShown[1].z;
    }
    sThrowSteps = 8;
    sPinTrigger = sPinGrip = false;
    if (sDbg)
    {
        fprintf(stderr, "[vr] %s: %.1f m/s, up %.1f\n", swung ? "thrown" : "lobbed", Length(speed), speed.y);
    }
}

Vec Mouth()
{
    return Add(sRig.mHead.mAt, Turn(sRig.mHead.mTurn, {0.0f, -0.08f, -0.05f}));
}

// The hand that closes now is an empty one at the mouth.
bool MayLight(int hand)
{
    const Controller& c = sRig.mHand[hand];
    if (InMenu() || PieOpen() || sView != kViewEyes || sSmoke.mHand >= 0 || sCall.mHand == hand || Length(Sub(c.mGrip.mAt, Mouth())) > 0.14f)
    {
        return false;
    }
    if (sInCar)
    {
        return !sSteer.Held(hand) && sLever.Hand() != hand;
    }
    const int weapon = WeaponInHand(Local());
    return hand == 0 ? !sMagazine.InHand() && !sTwoHands && weapon != weapon_type::dual_pistol
                     : weapon != weapon_type::electro_batton && (IsBlow(weapon) || !sRig.mHand[0].mOn);
}

// Its trigger draws on the cigarette, so it is not the pedal.
bool DrawsWith(int hand)
{
    return sSmoke.mHand == hand && sSmoke.mDraws;
}

// The edges of what is held and pressed, once for each of the headset's frames.
void Poll(float dt)
{
    sHaveRig = ReadHands(&sRig);
    sGripNew[0] = sGripNew[1] = sGripOff[0] = sGripOff[1] = false;
    if (!sHaveRig || sRig.mFrame == sSeen)
    {
        return;
    }
    sSeen = sRig.mFrame;
    for (int hand = 0; hand < 2; hand++)
    {
        const Controller& c = sRig.mHand[hand];
        const bool was = sSqueezed[hand];
        sSqueezed[hand] = c.mOn && c.mInput.mSqueeze > (was ? 0.35f : 0.60f);
        if (sSqueezed[hand] && !was && MayLight(hand))
        {
            sSmoke = Cigarette();
            sSmoke.mHand = hand;
            Buzz(hand, 0.5f, 0.06f);
            if (sDbg)
            {
                fprintf(stderr, "[vr] the %s hand lights a cigarette\n", hand ? "right" : "left");
            }
        }
        const bool grip = sSqueezed[hand] && !Holds(hand);
        sGripNew[hand] = grip && !was;
        sGripOff[hand] = !grip && sGrip[hand] && !Holds(hand);
        sGrip[hand] = grip;
        const bool trigger = sTrigger[hand];
        sTrigger[hand] = c.mInput.mTrigger > (trigger ? 0.40f : 0.60f);
        PairGun& gun = sPair[hand];
        gun.mStale = sTrigger[hand] && (gun.mStale || !Playing() || PieOpen() || !Pair());
        gun.mTap = gun.mTap || (sTrigger[hand] && !trigger && !gun.mStale);
    }
    // The menu button: a tap is the pause, held it puts the view straight.
    const bool menu = sRig.mHand[0].mMenu || sRig.mHand[1].mMenu;
    const Uint64 now = SDL_GetTicks();
    if (menu && !sMenuDown)
    {
        sMenuSince = now;
    }
    if (menu && sMenuSince && now - sMenuSince > 700)
    {
        sMenuSince = 0;
        Straighten();
    }
    if (!menu && sMenuDown && sMenuSince)
    {
        sStartUntil = now + 120;
    }
    sMenuDown = menu;
    // Read in the menus too: a button that closed one is not a press in the game.
    const bool b = sRig.mHand[1].mSecondary, bNew = b && !sButtonB;
    sButtonB = b;
    // SteamVR keeps the left controller's menu button for its own dashboard, so X held is the pause as well; Y held is the
    // next view. What they do in the game they do as they are let go.
    const bool game = !InMenu();
    sTapX.Update(sRig.mHand[0].mPrimary, game, now);
    sTapY.Update(sRig.mHand[0].mSecondary, game, now);
    if (sTapX.mHeld)
    {
        sStartUntil = now + 120;
        Buzz(0, 0.5f, 0.05f);
    }
    if (sTapY.mHeld)
    {
        PortFrame3D::RequestViewToggle();
        Buzz(0, 0.5f, 0.05f);
    }
    if (sTapY.mTap)
    {
        Pulse(kEnterExit);
    }
    if (InMenu())
    {
        sPinTrigger = sPinGrip = false;
        return;
    }
    const Controller& left = sRig.mHand[0];
    if (left.mStickClick)
    {
        sSprint = true;
    }
    else if (left.mStick[0] * left.mStick[0] + left.mStick[1] * left.mStick[1] < 0.3f)
    {
        sSprint = false;
    }
    const bool pie = PieOpen();
    if (pie && !sPieWas)
    {
        sPieFrom = sRig.mHand[1].mGrip.mAt;
    }
    sPieWas = pie;
    if (sInCar)
    {
        if (sTapX.mTap)
        {
            Pulse(kNextStation);
        }
        return;
    }
    if (sView != kViewEyes)
    {
        if (sTapX.mTap)
        {
            sPutAway = true;
        }
        return;
    }
    // What the hand does out of the car: it opens a door, reaches for a weapon, changes the magazine, strikes.
    if (bNew)
    {
        PressEject();
    }
    WorkMagazine();
    if (sTapX.mTap && OneGun())
    {
        sCarryAsk = kAskEither;
    }
    HoldThrown(WeaponInHand(Local()), dt);
    if (sGripNew[1])
    {
        ReachForHolster();
    }
    else if (sGripOff[1] && HoldToKeep() && (OneGun() ? sCarry.Drawn() : WeaponInHand(Local()) >= 0))
    {
        // Thrown by the grip it has to leave the hand first.
        sThrowStow = sThrowSteps > 0;
        if (!sThrowStow)
        {
            PutAway();
        }
    }
    if (Place* pPlace = PlaceOf(WeaponInHand(Local())))
    {
        pPlace->mLast = WeaponInHand(Local());
    }
    // He cannot see behind his back: a tick says that the hand has found the gun, or the place for it.
    const bool atGun = OneGun() ? sCarry.Weapon() >= 0 && AtGun(1)
                                : Local() && HolsterAt(sRig.mHand[1].mGrip.mAt, sRig.mHead, sBodyYaw) == Holster::kBack && WeaponAt(Local(), sPlaces[1]) >= 0;
    if (atGun && !sNearHolster[1])
    {
        Buzz(1, 0.25f, 0.02f);
    }
    sNearHolster[1] = atGun;
    const int weapon = WeaponInHand(Local());
    for (int hand = 0; hand < 2; hand++)
    {
        const Controller& c = sRig.mHand[hand];
        const Vec away = Sub(c.mGrip.mAt, Add(sRig.mHead.mAt, {0.0f, -0.25f, 0.0f}));
        // A hand that comes back from the holster strikes nobody. With a gun drawn only a real blow counts, not the gun
        // coming up or a hand on its way to it.
        const bool busy = Holds(hand) || (hand == 1 && sSinceDraw < 0.5f) ||
                          (weapon >= 0 && weapon != weapon_type::electro_batton &&
                           (sSinceDraw < 0.7f || sGrip[hand] || sTrigger[hand] || Length(c.mSpeed) < 2.6f));
        sHardestAge[hand] += dt;
        if (Length(c.mSpeed) >= Length(sHardest[hand]) || sHardestAge[hand] > 0.15f)
        {
            sHardest[hand] = c.mSpeed;
            sHardestAge[hand] = 0.0f;
        }
        const bool touching = sTouch[hand] == kThing || sTouch[hand] == kBody;
        if (PortSettings::VrBlows() && c.mOn && sSwing[hand].Update(c.mSpeed, away, dt, touching) && !IsThrown(weapon) && !busy && !sWaving[hand].Going())
        {
            // A fist or the baton strikes; with a gun drawn it is the PUNCH control's blow.
            if (IsBlow(weapon))
            {
                sBlowSteps = 4;
            }
            else
            {
                Pulse(kPunch);
            }
            Buzz(hand, 0.6f, 0.06f);
            sStrikes[hand] = true;
        }
        // A greeting: the empty open hand beside the head.
        const Vec beside = Turn(Inverse(YawTurn(YawOf(sRig.mHead.mTurn))), Sub(c.mGrip.mAt, sRig.mHead.mAt));
        sWaves[hand] = sWaving[hand].Update(beside.x, c.mOn && !Holds(hand) && !sGrip[hand] && !sTrigger[hand] && (hand == 0 || weapon < 0) && beside.y > -0.22f &&
                                                          beside.z < 0.05f, dt);
    }
    const float speed = Length(sRig.mHand[1].mSpeed);
    sThrowAge += dt;
    sSinceDraw += dt;
    if (speed > 1.3f)
    {
        sThrow = Scale(sRig.mHand[1].mSpeed, 1.0f / speed);
        sThrowAge = 0.0f;
    }
}

void Shade(const Scene& scene, bool turning)
{
    const bool inside = sView == kViewEyes;
    const bool cut = sHoldDark > 0.0f || (inside && scene.mSitting && sBoardFor < 2.4f);
    sHoldDark = fmaxf(sHoldDark - scene.mDt, 0.0f);
    sBoardFor = scene.mBoarding ? sBoardFor + scene.mDt : 0.0f;
    const float dark = cut ? 1.0f : (scene.mBlocked && !scene.mInCar ? 0.9f : 0.0f);
    const float step = scene.mDt * (dark > sDark ? 6.0f : 3.0f);
    sDark += fmaxf(fminf(dark - sDark, step), -step);
    float edge = 0.0f;
    if (const int comfort = PortSettings::VrComfort())
    {
        edge = inside && scene.mBoarding ? 0.75f : (turning ? 0.65f : (inside && !scene.mInCar && scene.mWalking && sSprint ? 0.40f : 0.0f));
        if (comfort == 2)
        {
            // Strong: whenever the picture moves without the head.
            edge = sView != kViewAbove && !scene.mInCar && scene.mWalking && !sRoom.Walking() ? fmaxf(edge, 0.55f) : edge * 1.3f;
            edge = fminf(edge, 0.9f);
        }
    }
    sVignette += (edge - sVignette) * (1.0f - expf(-scene.mDt / 0.12f));
    SetShade(sDark, sVignette < 0.01f ? 0.0f : sVignette);
}

void Copy(float out[3], const PortPass3D::Vec3& v)
{
    out[0] = v.mX;
    out[1] = v.mY;
    out[2] = v.mZ;
}

PortPass3D::Vec3 Of(const float v[3])
{
    return {v[0], v[1], v[2]};
}

// A direction of the level in the player's own space.
Vec WayBack(const float way[3])
{
    const Vec zero = FromLevel({0.0f, 0.0f, 0.0f});
    return Scale(Sub(FromLevel(Of(way)), zero), kCellsPerMetre);
}

void LerpWay(float now[3], const float to[3], float k)
{
    float length = 0.0f;
    for (int i = 0; i < 3; i++)
    {
        now[i] += (to[i] - now[i]) * k;
        length += now[i] * now[i];
    }
    length = sqrtf(length);
    for (int i = 0; i < 3 && length > 1e-4f; i++)
    {
        now[i] /= length;
    }
}

// The hand on the car's middle side: a push at the radio is the next station, a grip there turns its dial; a grip low
// between the seats and a pull up is the handbrake in a vehicle without a lever (PullLever). `at` as SteeringWheel has it.
void Dashboard(const Vec at[2], const Vec& right)
{
    const int hand = sCabin.mSeatSide > 0.0f ? 1 : 0;
    const float in = hand ? 1.0f : -1.0f;
    const Controller& c = sRig.mHand[hand];
    const float beside = at[hand].x * in;
    const bool radio = c.mOn && !sSteer.Held(hand) && !sAtBrake && !sCabin.mGunRoom && sLever.Hand() != hand && beside > 0.27f && beside < 0.60f && at[hand].y > -0.20f &&
                       at[hand].y < 0.16f && at[hand].z > -0.20f && at[hand].z < 0.07f;
    if (radio && !sAtRadio && !sGrip[hand])
    {
        Pulse(kNextStation);
        Buzz(hand, 0.45f, 0.04f);
    }
    sAtRadio = radio;
    if (radio && sGripNew[hand])
    {
        sRadioHeld = true;
        Buzz(hand, 0.45f, 0.04f);
    }
    sRadioHeld = sRadioHeld && sGrip[hand];
    const Vec fromHead = Sub(c.mGrip.mAt, sRig.mHead.mAt);
    const float side = Dot(fromHead, right) * in;
    if (sCabin.mBrake.mTurn > 0.0f)
    {
        return;
    }
    if (sGripNew[hand] && !radio && !sSteer.Held(hand) && side > 0.10f && side < 0.48f && fromHead.y < -0.40f && fromHead.y > -0.95f)
    {
        sAtBrake = true;
        sBrakeFrom = c.mGrip.mAt.y;
        Buzz(hand, 0.4f, 0.04f);
    }
    sAtBrake = sAtBrake && sGrip[hand];
    const float pulled = c.mGrip.mAt.y - sBrakeFrom;
    const bool brake = sAtBrake && pulled > (sBrake ? 0.03f : 0.05f);
    if (brake != sBrake)
    {
        Buzz(hand, 0.6f, 0.05f);
    }
    sBrake = brake;
}

// A hand that works something in the cabin already.
bool HandBusy(int hand)
{
    return sSteer.Held(hand) || sLever.Hand() == hand || sFire.Hand() == hand || sShellHand == hand;
}

// A lever, the handbrake's or the one that fires the tank's gun: a hand closed at its grip has it, and pulls it up. The hand lies on it from the driver's side.
void PullLever(const Scene& scene, const Vec& right, const Lever& place, BrakeLever* pLever, float ease[2], PortModels3DDraw::OwnBody* pBody)
{
    if (place.mTurn <= 0.0f || !sCabin.mDriver)
    {
        pLever->Reset();
        ease[0] = ease[1] = 0.0f;
        return;
    }
    const Vec pin = FromLevel(Of(place.mPin));
    const Vec rest = Sub(FromLevel(Of(place.mGrip)), pin), end = Sub(FromLevel(Of(place.mPulled)), pin);
    const float length = Length(rest);
    const Vec along = Unit(rest), pull = Unit(Sub(end, Scale(along, Dot(end, along)))), across = CrossOf(along, pull);
    Vec at[2];
    bool squeeze[2], hold[2];
    for (int hand = 0; hand < 2; hand++)
    {
        const Vec off = Sub(sRig.mHand[hand].mGrip.mAt, pin);
        at[hand] = {Dot(off, along), Dot(off, pull), Dot(off, across)};
        squeeze[hand] = sGripNew[hand] && !HandBusy(hand) && !sAtDoor;
        hold[hand] = sRig.mHand[hand].mOn && sGrip[hand];
    }
    const int notch = pLever->Notch();
    const bool was = pLever->On();
    const bool took = pLever->Update(at, squeeze, hold, length, place.mTurn, scene.mDt);
    const int by = pLever->Hand();
    if (by >= 0 && took)
    {
        Buzz(by, 0.4f, 0.04f);
    }
    else if (by >= 0 && pLever->On() != was)
    {
        Buzz(by, 0.6f, 0.05f);
    }
    else if (by >= 0 && pLever->Notch() > notch)
    {
        Buzz(by, 0.3f, 0.015f); // the ratchet
    }
    const float turned = pLever->Pulled() * place.mTurn;
    const Vec bar = Add(Scale(along, cosf(turned)), Scale(pull, sinf(turned)));
    const Vec top = Sub(Scale(pull, cosf(turned)), Scale(along, sinf(turned)));
    const float seat = sCabin.mSeatSide > 0.0f ? 1.0f : -1.0f; // the driver on the left reaches to his right
    for (int hand = 0; hand < 2; hand++)
    {
        ease[hand] += ((by == hand ? 1.0f : 0.0f) - ease[hand]) * (1.0f - expf(-scene.mDt / 0.05f));
        PortModels3DDraw::OwnHand& own = pBody->mHand[hand];
        if (ease[hand] < 0.01f || !own.mOn)
        {
            continue;
        }
        // The palm on top, the fingers over the far side and round it, the thumb along it to the button.
        const float over = hand == (seat > 0.0f ? 1 : 0) ? seat : -seat;
        float to[3];
        Copy(to, PlaceInLevel(Add(pin, Scale(bar, length))));
        for (int i = 0; i < 3; i++)
        {
            own.mAt[i] += (to[i] - own.mAt[i]) * ease[hand];
        }
        Copy(to, WayInLevel(Unit(Sub(Scale(right, over * 0.80f), Scale(top, 0.60f)))));
        LerpWay(own.mFingers, to, ease[hand]);
        Copy(to, WayInLevel(bar));
        LerpWay(own.mThumb, to, ease[hand]);
        own.mRim = ease[hand];
    }
}

// The tank's gun by hand (VR RELOAD: BY HAND): a round is taken from the rack beside the gun and brought to the breech, which draws
// it in; the lever on the breech fires, and the empty case comes out. With the other settings it loads itself, as the game has it.
const int kShellModel = 28, kCaseModel = 29; // tools/models/propsmith/weapons.py, tank_shell
const float kShellHalf = 0.05f / kCellsPerMetre; // from the fist round its middle to its point
bool LoadsByHand()
{
    return sInCar && sCabin.mGunRoom && sCabin.mDriver && sCabinAge <= 2 && Reload() == kReloadManual;
}

void Toss(int model, const Vec& at, const Vec& speed, const Vec& top, const Vec& ahead)
{
    sTossed = Tossed();
    sTossed.mModel = model;
    sTossed.mAt = at;
    sTossed.mSpeed = speed;
    sTossed.mTop = top;
    sTossed.mAhead = ahead;
}

void WorkGun(const Scene& scene, const Vec& right, PortModels3DDraw::OwnBody* pBody)
{
    if (!sCabin.mGunRoom || !sCabin.mDriver)
    {
        sShellHand = -1;
        sTossed.mModel = -1;
        sLoaded = true;
        sAtGun = false;
        sFire.Reset();
        return;
    }
    PullLever(scene, right, sCabin.mFire, &sFire, sFireEase, pBody);
    sAtGun = sFire.Hand() == 1;
    const bool byHand = LoadsByHand();
    const Vec breech = FromLevel(Of(sCabin.mBreech)), back = Unit(WayBack(sCabin.mBack)), up = Unit(WayBack(sCabin.mTop)), ahead = Scale(back, -1.0f);
    if (!byHand)
    {
        sShellHand = -1;
        sLoaded = true;
    }
    const Vec first = FromLevel(Of(sCabin.mShells[0])), rack = Sub(FromLevel(Of(sCabin.mShells[1])), first);
    for (int hand = 0; byHand && sShellHand < 0 && hand < 2; hand++)
    {
        const Vec off = Sub(sRig.mHand[hand].mGrip.mAt, first);
        const float along = fmaxf(0.0f, fminf(1.0f, Dot(off, rack) / fmaxf(Dot(rack, rack), 1e-6f)));
        if (sRig.mHand[hand].mOn && sGripNew[hand] && !HandBusy(hand) && Length(Sub(off, Scale(rack, along))) < 0.15f)
        {
            sShellHand = hand;
            sShellGuide = 0.0f;
            Buzz(hand, 0.6f, 0.06f);
            if (sDbg)
            {
                fprintf(stderr, "[vr] the %s hand takes a shell\n", hand ? "right" : "left");
            }
        }
    }
    if (sShellHand >= 0)
    {
        const int hand = sShellHand;
        const Controller& c = sRig.mHand[hand];
        PortModels3DDraw::OwnHand& own = pBody->mHand[hand];
        Vec fingers, thumb;
        HandWays(c, &fingers, &thumb);
        // Near the breech it lies down in line with the bore, whichever way the fist is turned.
        const Vec off = Sub(c.mGrip.mAt, breech);
        const float out = Dot(off, back), side = Length(Sub(off, Scale(back, out)));
        const float away = side + fmaxf(0.0f, out - kShellHalf - 0.06f);
        const float guide = sLoaded ? 0.0f : fmaxf(0.0f, fminf(1.0f, (0.30f - away) / 0.16f));
        sShellGuide += (guide - sShellGuide) * (1.0f - expf(-scene.mDt / 0.05f));
        if (!c.mOn || !sGrip[hand])
        {
            Toss(kShellModel, c.mGrip.mAt, c.mSpeed, thumb, fingers);
            sShellHand = -1;
        }
        else if (!sLoaded && side < 0.12f && out < kShellHalf - 0.05f)
        {
            sLoaded = true;
            sShellHand = -1;
            Buzz(0, 0.6f, 0.05f);
            Buzz(1, 0.9f, 0.09f);
            if (sDbg)
            {
                fprintf(stderr, "[vr] the gun is loaded\n");
            }
        }
        else if (own.mOn)
        {
            float to[3];
            Copy(to, PlaceInLevel(Add(breech, Scale(back, fmaxf(out, 0.02f)))));
            for (int i = 0; i < 3; i++)
            {
                own.mAt[i] += (to[i] - own.mAt[i]) * sShellGuide;
            }
            Copy(to, WayInLevel(ahead));
            LerpWay(own.mThumb, to, sShellGuide);
            Copy(to, WayInLevel(Unit(Sub(hand ? Scale(right, -1.0f) : right, Scale(up, 0.4f)))));
            LerpWay(own.mFingers, to, sShellGuide);
            own.mHolds = kShellModel;
        }
    }
    if (sTossed.mModel >= 0)
    {
        sTossed.mAge += scene.mDt;
        sTossed.mSpeed.y -= 9.8f * scene.mDt;
        sTossed.mAt = Add(sTossed.mAt, Scale(sTossed.mSpeed, scene.mDt));
        if (sTossed.mAge > 0.55f)
        {
            sTossed.mModel = -1; // on the floor, out of sight
        }
        else
        {
            pBody->mLoose = sTossed.mModel;
            Copy(pBody->mLooseAt, PlaceInLevel(sTossed.mAt));
            Copy(pBody->mLooseAhead, WayInLevel(sTossed.mAhead));
            Copy(pBody->mLooseTop, WayInLevel(sTossed.mTop));
        }
    }
    if (byHand)
    {
        PortModels3DDraw::SetGun(sCabin.mHost, sFire.Pulled(), sLoaded);
    }
}

// The gun has fired: the case comes out of the breech backwards.
void GunWentOff()
{
    if (!LoadsByHand())
    {
        return;
    }
    sLoaded = false;
    const Vec back = Unit(WayBack(sCabin.mBack)), up = Unit(WayBack(sCabin.mTop));
    Toss(kCaseModel, Add(FromLevel(Of(sCabin.mBreech)), Scale(back, kShellHalf)), Add(Scale(back, 1.3f), Scale(up, 0.5f)), Scale(back, -1.0f), up);
    if (sDbg)
    {
        fprintf(stderr, "[vr] the gun has fired: it is empty\n");
    }
}

// The car rocks on its springs and the player's room does not: a hand held still was 3 to 5 degrees off on the wheel with each
// bump, and steered. So the turn is measured on a wheel that comes after the drawn one slowly while a hand holds it.
void StillWheel(const Vec& hub, const Vec& axis, const Vec& up, const Vec& right, float dt)
{
    if (!sStill.mOn || !sSteer.AnyHeld() || Length(Sub(hub, sStill.mHub)) > 0.30f || Dot(up, sStill.mUp) < 0.70f)
    {
        sStill = {hub, axis, up, right, true};
        return;
    }
    // Far off it comes sooner, but never at one stroke: that turned the wheel under the hands.
    const bool away = Length(Sub(hub, sStill.mHub)) > 0.07f || Dot(up, sStill.mUp) < 0.94f;
    const float k = 1.0f - expf(-dt / (away ? 0.25f : 1.0f));
    const auto after = [k](const Vec& now, const Vec& to) { return Add(now, Scale(Sub(to, now), k)); };
    sStill.mHub = after(sStill.mHub, hub);
    sStill.mAxis = Unit(after(sStill.mAxis, axis));
    sStill.mUp = Unit(after(sStill.mUp, up));
    sStill.mRight = Unit(after(sStill.mRight, right));
}

// The hands on the steering wheel, and what else they find in the cabin.
void InCabin(const Scene& scene, PortModels3DDraw::OwnBody* pBody)
{
    const Vec hub = FromLevel(Of(sCabin.mHub));
    const Vec axis = Unit(WayBack(sCabin.mAxis)), up = Unit(WayBack(sCabin.mUp));
    const Vec right = Scale(Unit(WayBack(sCabin.mLeft)), -1.0f);
    const float radius = sCabin.mRadius / kCellsPerMetre;
    PullLever(scene, right, sCabin.mBrake, &sLever, sLeverEase, pBody);
    if (sCabin.mBrake.mTurn > 0.0f)
    {
        sBrake = sLever.On();
        if (sLever.Hand() >= 0 || sLever.Pulled() > 0.0f)
        {
            PortModels3DDraw::SetBrake(sCabin.mHost, sLever.Pulled());
        }
    }
    WorkGun(scene, right, pBody);
    Vec at[2], still[2];
    bool hold[2];
    StillWheel(hub, axis, up, right, scene.mDt);
    static float sTold = 0.0f;
    if (sDbg && (sTold += scene.mDt) > 1.0f)
    {
        sTold = 0.0f;
        printf("[vr] steer angle %.3f share %.3f out %.3f wheels %.3f, by the wheel %d, modern %d\n", sSteer.Angle(), sSteer.Steer(), sFeel.Now(), sWheels, sWheelDrive, PortDriving::Modern());
        printf("[vr] wheel at %.3f %.3f %.3f axis %.2f %.2f %.2f radius %.3f held %d %d ease %.2f %.2f on %d\n", hub.x, hub.y, hub.z, axis.x,
               axis.y, axis.z, radius, sSteer.Held(0), sSteer.Held(1), sRimEase[0], sRimEase[1], pBody->mHand[1].mOn);
        if (sCabin.mGunRoom)
        {
            const Vec breech = FromLevel(Of(sCabin.mBreech)), shell = FromLevel(Of(sCabin.mShells[0])), fire = FromLevel(Of(sCabin.mFire.mGrip)), shot = FromLevel(Of(sCabin.mFire.mPulled));
            printf("[vr] breech at %.3f %.3f %.3f shells %.3f %.3f %.3f lever %.3f %.3f %.3f pulled %.3f %.3f %.3f share %.2f loaded %d shell in hand %d\n", breech.x, breech.y, breech.z, shell.x, shell.y, shell.z,
                   fire.x, fire.y, fire.z, shot.x, shot.y, shot.z, sFire.Pulled(), sLoaded, sShellHand);
        }
        const Vec grip = FromLevel(Of(sCabin.mBrake.mGrip)), end = FromLevel(Of(sCabin.mBrake.mPulled));
        printf("[vr] brake at %.3f %.3f %.3f pulled %.3f %.3f %.3f turn %.2f hand %d share %.2f on %d\n", grip.x, grip.y, grip.z, end.x, end.y, end.z,
               sCabin.mBrake.mTurn, sLever.Hand(), sLever.Pulled(), sBrake);
        fflush(stdout);
    }
    for (int hand = 0; hand < 2; hand++)
    {
        const Vec off = Sub(sRig.mHand[hand].mGrip.mAt, hub);
        at[hand] = {Dot(off, right), Dot(off, up), Dot(off, axis)};
        const Vec from = Sub(sRig.mHand[hand].mGrip.mAt, sStill.mHub);
        still[hand] = {Dot(from, sStill.mRight), Dot(from, sStill.mUp), Dot(from, sStill.mAxis)};
        hold[hand] = sRig.mHand[hand].mOn && sGrip[hand] && sCabin.mDriver && PortSettings::VrSteer() == 0 && !(sAtBrake && hand == (sCabin.mSeatSide > 0.0f ? 1 : 0)) && sLever.Hand() != hand && sFire.Hand() != hand && sShellHand != hand;
    }
    const float before = sSteer.Angle();
    const bool had[2] = {sSteer.Held(0), sSteer.Held(1)};
    sSteer.SetLock(static_cast<float>(PortSettings::VrWheelTurn()) * 0.01745329f);
    sSteer.Update(still, hold, radius, scene.mDt);
    if (fabsf(sSteer.Angle()) >= sSteer.Lock() && fabsf(before) < sSteer.Lock())
    {
        Buzz(0, 0.5f, 0.04f);
        Buzz(1, 0.5f, 0.04f);
    }
    if (sCabin.mDriver && (sSteer.AnyHeld() || sSteer.Angle() != 0.0f))
    {
        PortModels3DDraw::SetSteering(sCabin.mHost, -sSteer.Angle());
    }
    sHorn = false;
    for (int hand = 0; hand < 2; hand++)
    {
        if (sSteer.Held(hand) && !had[hand])
        {
            Buzz(hand, 0.45f, 0.04f);
        }
        // A hand laid on the middle of the wheel sounds the horn.
        sHorn = sHorn || (sCabin.mDriver && !HandBusy(hand) && sRig.mHand[hand].mOn && !sGrip[hand] && fabsf(at[hand].z) < 0.07f &&
                          at[hand].x * at[hand].x + at[hand].y * at[hand].y < radius * radius * 0.30f);
        sRimEase[hand] += ((sSteer.Held(hand) ? 1.0f : 0.0f) - sRimEase[hand]) * (1.0f - expf(-scene.mDt / 0.05f));
        PortModels3DDraw::OwnHand& own = pBody->mHand[hand];
        if (sRimEase[hand] < 0.01f || !own.mOn)
        {
            continue;
        }
        // On the rim the hand lies as a driver's does: the palm from outside or from behind, the fingers over the far
        // side, the thumb along the rim, and all of it turned round the rim, and a little across it, until it goes on
        // from the forearm.
        const float angle = sSteer.Held(hand) ? sSteer.RimAngle(hand) : atan2f(at[hand].y, at[hand].x);
        const float c = cosf(angle), s = sinf(angle);
        const Vec out = Add(Scale(right, c), Scale(up, s));
        const Vec along = Scale(Sub(Scale(up, c), Scale(right, s)), hand ? 1.0f : -1.0f);
        const Vec rim = Add(hub, Scale(out, radius));
        const Vec elbow = Add(sRig.mHead.mAt, {hand ? 0.26f : -0.26f, -0.48f, 0.02f});
        const Vec arm = Unit(Sub(rim, elbow));
        const float inward = fmaxf(-0.35f, fminf(0.80f, atan2f(-Dot(arm, out), -Dot(arm, axis))));
        const float across = fmaxf(-0.50f, fminf(0.50f, asinf(fmaxf(-1.0f, fminf(1.0f, Dot(arm, along))))));
        const Vec straight = Scale(Add(Scale(axis, cosf(inward)), Scale(out, sinf(inward))), -1.0f);
        const Vec fingers = Add(Scale(straight, cosf(across)), Scale(along, sinf(across)));
        const Vec thumb = Sub(Scale(along, cosf(across)), Scale(straight, sinf(across)));
        float to[3];
        Copy(to, PlaceInLevel(rim));
        for (int i = 0; i < 3; i++)
        {
            own.mAt[i] += (to[i] - own.mAt[i]) * sRimEase[hand];
        }
        Copy(to, WayInLevel(fingers));
        LerpWay(own.mFingers, to, sRimEase[hand]);
        Copy(to, WayInLevel(thumb));
        LerpWay(own.mThumb, to, sRimEase[hand]);
        own.mRim = sRimEase[hand];
    }
    if (sCabin.mDriver)
    {
        Dashboard(at, right);
    }
    // The inside handle: beside the seat, on the door's side. A tick says that the hand is at it; taken, it opens the door
    // and he gets out. A hand that reaches for the rim and misses it is not at the door.
    const int side = sCabin.mSeatSide > 0.0f ? 0 : 1;
    const float out = (side ? 1.0f : -1.0f);
    const Vec fromHead = Sub(sRig.mHand[side].mGrip.mAt, sRig.mHead.mAt);
    const float beside = Dot(fromHead, right) * out;
    const float rim = sqrtf(at[side].x * at[side].x + at[side].y * at[side].y) - radius;
    const bool offRim = !sCabin.mDriver || rim > 0.11f || fabsf(at[side].z) > 0.16f;
    const bool busy = HandBusy(side) || InMenu();
    const bool atDoor = sRig.mHand[side].mOn && !busy && offRim && beside > (sAtDoor ? 0.24f : 0.27f) && fromHead.y < -0.15f && fromHead.y > -0.75f;
    if (atDoor && sGripNew[side])
    {
        Pulse(kEnterExit);
        Buzz(side, 0.8f, 0.10f);
        if (sDbg)
        {
            fprintf(stderr, "[vr] the %s hand opens the door from inside\n", side ? "right" : "left");
        }
    }
    else if (atDoor && !sAtDoor && !sGrip[side])
    {
        Buzz(side, 0.3f, 0.03f);
    }
    sAtDoor = atDoor;
}

// A gun fired from one hand that the other can close round as well.
bool IsPistol(int weapon)
{
    return weapon == weapon_type::pistol;
}

// The gun steadied by the left hand: the barrel goes from the right hand to the left one. A pistol is held round the grip
// by both, and still points where the right one does.
Vec Steadied(const Scene& scene, const Vec& ahead, int weapon, bool* pHeld)
{
    const Vec from = sRig.mHand[1].mGrip.mAt, to = sRig.mHand[0].mGrip.mAt;
    const Vec line = Sub(to, from);
    const float along = Dot(line, ahead), length = Length(line);
    const float beside = Length(Sub(line, Scale(ahead, along)));
    if (sGripNew[0] && IsLong(weapon) && !sMagazine.InHand() && along > 0.10f && along < 0.65f && beside < 0.14f)
    {
        sTwoHands = true;
        Buzz(0, 0.4f, 0.04f);
    }
    if (IsPistol(weapon))
    {
        const bool shared = !sTwoHands && sGripNew[0] && !sMagazine.InHand() && length < 0.16f;
        if (shared)
        {
            Buzz(0, 0.3f, 0.03f);
        }
        sTwoHands = (sTwoHands || shared) && sGrip[0] && length < 0.24f && sRig.mHand[0].mOn;
        sTwoEase += ((sTwoHands ? 1.0f : 0.0f) - sTwoEase) * (1.0f - expf(-scene.mDt / 0.06f));
        *pHeld = sTwoHands;
        return ahead;
    }
    if (!sGrip[0] || !IsLong(weapon) || length < 0.08f || Dot(line, ahead) < 0.45f * length || !sRig.mHand[0].mOn)
    {
        sTwoHands = false;
    }
    sTwoEase += ((sTwoHands ? 1.0f : 0.0f) - sTwoEase) * (1.0f - expf(-scene.mDt / 0.06f));
    *pHeld = sTwoHands;
    return sTwoEase > 0.01f && length > 0.08f ? Unit(Add(Scale(ahead, 1.0f - sTwoEase), Scale(line, sTwoEase / length))) : ahead;
}

// The model of what the left hand brings from the belt (tools/models/propsmith/weapons.py).
int MagazineModel(int weapon)
{
    switch (weapon)
    {
        case weapon_type::pistol:
        case weapon_type::dual_pistol:
            return 20;
        case weapon_type::smg:
        case weapon_type::silence_smg:
            return 21;
        case weapon_type::shotgun:
            return 22;
        case weapon_type::rocket:
            return 23;
        case weapon_type::flamethrower:
            return 24;
        default:
            return -1;
    }
}

float sPanelOpen[2], sPanelLook[2];
bool sReadsWatch;

// The HUD on the wrists (vr_wrist.inl): each dial lies on its forearm behind the hand, on the back of the wrist, but slides
// round the arm to the side the eyes are on, and is tipped to them. So it is worn, not hung up, and still read from anywhere.
// It opens while the player looks that way. The left one is shut while that hand is at work on the gun.
void PlaceWrists(const Scene& scene, const Vec fingers[2])
{
    const Vec look = Turn(sRig.mHead.mTurn, {0.0f, 0.0f, -1.0f});
    const Vec top = Turn(sRig.mHead.mTurn, {0.0f, 1.0f, 0.0f}); // it stands straight for the eyes
    const Vec side = Turn(YawTurn(YawOf(sRig.mHead.mTurn)), {1.0f, 0.0f, 0.0f});
    const bool armed = !scene.mInCar && !IsBlow(WeaponInHand(Local()));
    for (int hand = 0; hand < 2; hand++)
    {
        const Controller& c = sRig.mHand[hand];
        const float outward = hand ? 1.0f : -1.0f;
        const Vec along = fingers[hand];
        const Vec wrist = Add(c.mGrip.mAt, Scale(along, -0.125f));
        const Vec to = Sub(wrist, sRig.mHead.mAt);
        const float away = Length(to);
        const Vec eye = away > 0.05f ? Scale(to, -1.0f / away) : Scale(look, -1.0f);
        const Vec thumb = Turn(c.mGrip.mTurn, {0.0f, 0.0f, -1.0f});
        const Vec back = Scale(CrossOf(along, thumb), outward);
        // Out of the arm: to the eyes and to the back of the hand; with a gun in it to the outer side, clear of the sights.
        const bool gun = hand == 1 && armed;
        Vec out = Add(Scale(eye, gun ? 0.45f : 0.75f), gun ? Scale(side, 0.85f) : Scale(back, 0.35f));
        if (scene.mInCar)
        {
            out = Add(out, Scale(side, outward * 0.9f)); // beside the wheel, not over it
        }
        out = Sub(out, Scale(along, Dot(out, along)));
        out = Length(out) > 0.05f ? Unit(out) : Vec{0.0f, 1.0f, 0.0f};
        const Vec at = Add(wrist, Scale(out, scene.mInCar ? 0.085f : (gun ? 0.075f : 0.05f)));
        const Vec face = Unit(Add(Scale(eye, 0.75f), Scale(out, 0.35f)));
        const float seen = Dot(look, Scale(eye, -1.0f));
        if (hand == 0)
        {
            sReadsWatch = seen > (sReadsWatch ? 0.93f : 0.955f); // the dial's middle within 17 degrees of the look's
        }
        const bool atGun = armed && sRig.mHand[1].mOn && Length(Sub(c.mGrip.mAt, sRig.mHand[1].mGrip.mAt)) < 0.26f;
        const bool busy = hand == 0 && (sTwoEase > 0.5f || sMagazine.InHand() || sPulling || atGun);
        const bool open = c.mOn && !busy && !InMenu() && !scene.mBoarding && !scene.mDown && away < 1.0f && away > 0.16f &&
                          seen > (scene.mInCar ? 0.72f : 0.78f) - (sPanelOpen[hand] > 0.5f ? 0.08f : 0.0f);
        sPanelOpen[hand] += ((open ? 1.0f : 0.0f) - sPanelOpen[hand]) * (1.0f - expf(-scene.mDt / 0.06f));
        // Half a second of a straight look brings the rest of it.
        const bool straight = open && seen > (sPanelLook[hand] > 0.5f ? 0.88f : 0.94f);
        sPanelLook[hand] = straight ? fminf(sPanelLook[hand] + scene.mDt, 1.0f) : fmaxf(sPanelLook[hand] - 2.0f * scene.mDt, 0.0f);
        // The dial stands at the wrist; the panel's own middle is lower.
        const float pixel = kWristPixel * PortSettings::VrHudSize() * 0.01f * sPanelOpen[hand];
        const Quat turn = Facing(Scale(face, -1.0f), top);
        const Vec middle = Add(at, Scale(Turn(turn, {0.0f, 1.0f, 0.0f}), pixel * (kWristDial - 0.5f * static_cast<float>(kWristTall))));
        SetWrist(hand, {middle, turn}, kWristPixel * static_cast<float>(kWristWide) * PortSettings::VrHudSize() * 0.01f, sPanelOpen[hand]);
    }
}
} // namespace

void Straighten()
{
    const float head = YawOf(sRig.mHead.mTurn);
    Recentre(true);
    sSettle = {};
    sPendingTurn += sInCar ? 0.0f : head;
    sBodyYaw = 0.0f;
    ReadHands(&sRig);
    Buzz(0, 0.6f, 0.08f);
}

namespace
{
// The weapon wheel comes up over the right hand and stays there while the hand points into it: a hand's breadth higher and a
// little further off, so that the hand does not cover it, and not so far from where he looks that he would have to search.
void PlacePie(float dt)
{
    static Pose sAt;
    static float sOut;
    if (!PortWeaponWheel::Open() || InMenu())
    {
        sOut = 0.0f;
        SetPie(Pose(), 0.0f, 0.0f);
        return;
    }
    if (sOut == 0.0f)
    {
        const Vec eyes = sRig.mHead.mAt, look = Turn(sRig.mHead.mTurn, {0.0f, 0.0f, -1.0f});
        const Vec flat = Turn(YawTurn(YawOf(sRig.mHead.mTurn)), {0.0f, 0.0f, -1.0f});
        const Vec at = sRig.mHand[1].mOn ? Add(sRig.mHand[1].mGrip.mAt, Add(Scale(flat, 0.08f), {0.0f, 0.17f, 0.0f})) : Add(eyes, Scale(look, 0.55f));
        Vec way = Unit(Sub(at, eyes));
        const float away = fmaxf(0.42f, fminf(0.70f, Length(Sub(at, eyes))));
        for (int i = 0; i < 20 && Dot(way, look) < 0.88f; i++) // 28 degrees
        {
            way = Unit(Add(way, Scale(look, 0.15f)));
        }
        sAt = {Add(eyes, Scale(way, away)), Facing(way, {0.0f, 1.0f, 0.0f})};
    }
    sOut = fminf(sOut + dt / 0.10f, 1.0f);
    SetPie(sAt, 0.34f, 0.4f + 0.6f * sOut);
}

// What the wheel in the hands gives the car.
void Steer(const Scene& scene)
{
    sByWheel = scene.mInCar && sView == kViewEyes && (sSteer.AnyHeld() || fabsf(sSteer.Angle()) > 0.05f || (sDbg && getenv("REG2_VR_FAKE_WHEEL")));
    // Hands that let go on a straight have not given the wheel up: the stick has to steer, or he gets out.
    if (!scene.mInCar || sView != kViewEyes || PortSettings::VrSteer())
    {
        sWheelDrive = false;
    }
    else if (sByWheel)
    {
        sWheelDrive = true;
    }
    else if (fabsf(sRig.mHand[0].mStick[0]) > 0.3f)
    {
        sWheelDrive = false;
    }
    if (!sByWheel)
    {
        sFeel.Reset();
        sWheels = 0.0f;
        return;
    }
    Player* p = Local();
    Car* pCar = p && p->mPlayerPed ? p->mPlayerPed->get_car() : nullptr;
    const CarPhysics* pBody = pCar ? pCar->mPhysics : nullptr;
    float speed = 0.0f;
    if (pBody)
    {
        const float x = pBody->mLinvel1.x.ToFloat(), y = pBody->mLinvel1.y.ToFloat();
        speed = sqrtf(x * x + y * y);
    }
    // Cells a step: 0.06 is a crawl, 0.22 as fast as most cars go.
    float angle = sSteer.Angle();
    if (const char* pTest = sDbg ? getenv("REG2_VR_FAKE_WHEEL") : nullptr)
    {
        angle = static_cast<float>(atof(pTest)) * 0.01745329f; // the test's, in degrees
    }
    // At the same angle of the front wheels and the same speed these turn a quarter more than the others (measured at 30 degrees
    // of the wheel): the two Land Roamers and the Truck Cab. And a smaller rim turns further for the same way of the hand.
    const s32 model = pCar ? pCar->mCarInfoIdx : -1;
    // The Schmidt (turn 1174) weighs half of what the others do and has a curve of its own (SteerFeel's `light`).
    const float light = model == 36 ? 1.0f : 0.0f;
    float calm = model == 22 || model == 30 || model == 63 ? 0.75f : 1.0f;
    calm *= fmaxf(0.7f, fminf(sCabin.mRadius / 0.044f, 1.0f));
    sWheels = -sFeel.Update(angle, sSteer.Lock(), (speed - 0.06f) / 0.16f, scene.mDt,
                            static_cast<float>(PortSettings::VrWheelDead()) * 0.01745329f, calm, light);
}
} // namespace

namespace
{
// What the hands were at, let go: he gets in or out, or he is seen from elsewhere.
void LetGo()
{
    sSteer.Reset();
    sRimEase[0] = sRimEase[1] = 0.0f;
    sLever.Reset();
    sLeverEase[0] = sLeverEase[1] = 0.0f;
    sFire.Reset();
    sFireEase[0] = sFireEase[1] = 0.0f;
    sShellHand = -1;
    sTossed.mModel = -1;
    sLoaded = true;
    sAtDoor = sHorn = sTwoHands = sAtRadio = sRadioHeld = sAtBrake = sBrake = sAtGun = false;
    sShownOk[0] = sShownOk[1] = sGrab[0] = sGrab[1] = sHaveWas = false;
    sTouch[0] = sTouch[1] = kFree;
    sInsideOk[0] = sInsideOk[1] = sInsideTouch[0] = sInsideTouch[1] = false;
    sBodyYaw = YawOf(sRig.mHead.mTurn);
    sMagazine.Drop();
    sPulling = false;
    sFalling.mModel = -1;
    sCall = Call();
}

// The frame's part from outside (VIEW behind the back and from above): the right stick turns the view behind him, and the
// player may lean about over the street, but not walk away from his place.
float Outside(const Scene& scene)
{
    const bool behind = sView == kViewBehind;
    float turn = 0.0f;
    bool turning = false;
    if (behind && !InMenu() && !PieOpen())
    {
        static const int kSnap[3] = {30, 45, 0};
        const int snap = kSnap[PortSettings::VrTurn()];
        const Controller& right = sRig.mHand[1];
        turn = sTurn.Update(fabsf(right.mStick[0]) > fabsf(right.mStick[1]) ? right.mStick[0] : 0.0f, snap, scene.mDt,
                            1.2f * static_cast<float>(PortSettings::VrTurnSpeed()));
        turning = snap == 0 && turn != 0.0f;
    }
    Vec middle = Leash({0.0f, 0.0f, 0.0f}, sRig.mHead.mAt, behind ? 0.30f : 0.10f);
    if (!behind)
    {
        // From above the player's room lies on its back, and his standing up or sitting down moved the eyes along the street: the
        // height is on the leash too, and the eyes stay over the character.
        const float up = sRig.mHead.mAt.y;
        middle.y = up > 0.10f ? up - 0.10f : (up < -0.10f ? up + 0.10f : 0.0f);
    }
    if (middle.x != 0.0f || middle.y != 0.0f || middle.z != 0.0f)
    {
        MoveOrigin(middle, 0.0f);
        ReadHands(&sRig);
    }
    sPendingTurn = 0.0f;
    sRoomPush = {};
    sHaveWas = false;
    sBarred[0] = sBarred[1] = false;
    for (int hand = 0; hand < 2; hand++)
    {
        SetWrist(hand, Pose(), 0.0f, 0.0f);
    }
    SetTag(Pose(), 0.0f, 0.0f);
    SetPie(Pose(), 0.0f, 0.0f);
    Steer(scene);
    Shade(scene, turning);
    return turn;
}
} // namespace

// A message that has come up over the wrist is felt there: two short shakes.
static void TellMessage()
{
    static const Hud_BriefEntry* spLast;
    static Uint64 sSecond;
    const Hud_BriefEntry* pNow = gHud_2B00 ? gHud_2B00->mBrief.mCurrBriefs : NULL;
    const Uint64 now = SDL_GetTicks();
    if (pNow != spLast)
    {
        spLast = pNow;
        sSecond = 0;
        if (pNow && !HudAhead())
        {
            Buzz(0, 0.7f, 0.09f);
            sSecond = now + 220;
        }
    }
    if (sSecond && now >= sSecond)
    {
        sSecond = 0;
        Buzz(0, 0.7f, 0.09f);
    }
}

float BeginFrame(const Scene& scene)
{
    if (!Running())
    {
        return 0.0f;
    }
    // From outside the character is in the middle: the HUD hangs wider, round him.
    SetHud((scene.mView == kViewEyes ? 1.9f : 2.7f) * PortSettings::VrHudSize() * 0.01f, PortSettings::VrHudAway() * 0.1f);
    // In the first-person view nothing hangs before the eyes but what waits for an answer, and the words of his end.
    SetHudAhead(scene.mView != kViewEyes || PortSettings::VrMessagesAhead() || InMenu() || PortRadioDial::Open() || sAway);
    SetBuzz(PortSettings::VrRumble() * 0.01f);
    TellMessage();
    SetHeight(scene.mView == kViewEyes ? PortSettings::VrHeight() * 0.01f : 0.0f);
    Poll(scene.mDt);
    sCabinAge += sCabinAge < 1000 ? 1 : 0;
    if (!sHaveRig)
    {
        return 0.0f;
    }
    if (scene.mView != sView)
    {
        // From one view to another behind a blink. What the player looks at now is straight ahead of him in the new one.
        sView = scene.mView;
        sDark = 1.0f;
        sHoldDark = 0.12f;
        Recentre(true);
        sSettle = {};
        ReadHands(&sRig);
        LetGo();
        sBlowSteps = sThrowSteps = 0;
        sDraw = -2;
        sThrowStow = sPinTrigger = sPinGrip = sPutAway = false;
        sPutAwayWeapon = -1;
        sSmoke = Cigarette();
        if (sDbg)
        {
            fprintf(stderr, "[vr] view %d\n", sView);
        }
    }
    if (sView != kViewEyes && scene.mAway != sAway)
    {
        // Seen from outside he stays where he is; the picture still takes the colour.
        sAway = scene.mAway;
        SetMood(sAway == 2 ? 0.02f : 0.42f, 0.02f, sAway == 2 ? 0.38f : 0.02f, sAway ? 0.40f : 0.0f);
    }
    if (scene.mAway != sAway)
    {
        // Out of the body and back into it behind a blink. The word itself hangs large ahead of him.
        sAway = scene.mAway;
        sDark = 1.0f;
        sHoldDark = 0.10f;
        Recentre(false);
        sSettle = {};
        ReadHands(&sRig);
        SetMood(sAway == 2 ? 0.02f : 0.42f, 0.02f, sAway == 2 ? 0.38f : 0.02f, sAway ? 0.62f : 0.0f);
    }
    if (sAway && sView == kViewEyes)
    {
        SetHud(4.4f * PortSettings::VrHudSize() * 0.01f, PortSettings::VrHudAway() * 0.1f + 0.7f);
        Shade(scene, false);
        return 0.0f;
    }
    if (sView != kViewEyes)
    {
        if (scene.mInCar != sInCar)
        {
            sInCar = scene.mInCar;
            sStale[kAttack] = sStale[kAim] = !sInCar;
            LetGo();
        }
        return Outside(scene);
    }
    if (scene.mInCar != sInCar)
    {
        // In or out: under cover of the dark the seat (or the pavement) comes under the head. Who sits facing ahead of the
        // place he began at keeps his forward; who has turned round in the room gets it where he looks now. Who has gone
        // through the door sees all of it: there is no dark, and what is left between the head and the seat slides away.
        sInCar = scene.mInCar;
        sStale[kAttack] = sStale[kAim] = !sInCar;
        const float head = YawOf(sRig.mHead.mTurn);
        const bool round = sInCar && fabsf(head) > 0.9f;
        if ((scene.mBoarding || sBoardFor > 0.0f) && !round && PortSettings::VrComfort() < 2 && Length(sRig.mHead.mAt) < 0.6f)
        {
            sSettle = sRig.mHead.mAt;
        }
        else
        {
            Recentre(round);
            ReadHands(&sRig);
            sSettle = {};
            sDark = 1.0f;
            sHoldDark = 0.14f;
        }
        LetGo();
        if (sDbg)
        {
            fprintf(stderr, "[vr] %s\n", sInCar ? "in the car: the seat is under the head" : "on foot");
        }
    }
    if (sDbg)
    {
        static int sWas = -1;
        const int now = (scene.mBoarding ? 1 : 0) | (scene.mSitting ? 2 : 0) | (scene.mDown ? 4 : 0) | (scene.mBlocked ? 8 : 0);
        if (now != sWas)
        {
            fprintf(stderr, "[vr] %s%s%s%s%s\n", now & 1 ? "boarding " : "", now & 2 ? "sitting " : "", now & 4 ? "down " : "",
                    now & 8 ? "head in a wall " : "", now ? "" : "on his own");
            sWas = now;
        }
    }
    if (Length(sSettle) > 0.002f)
    {
        const Vec by = Scale(sSettle, 1.0f - expf(-scene.mDt / 0.15f));
        sSettle = Sub(sSettle, by);
        MoveOrigin(by, 0.0f);
        ReadHands(&sRig);
    }
    float turn = sPendingTurn;
    sPendingTurn = 0.0f;
    bool turning = false;
    sRoomPush = {};
    if (!scene.mInCar && !scene.mBoarding && !InMenu() && !PieOpen())
    {
        static const int kSnap[3] = {30, 45, 0};
        const int snap = kSnap[PortSettings::VrTurn()];
        const Controller& right = sRig.mHand[1];
        const float by = sTurn.Update(fabsf(right.mStick[0]) > fabsf(right.mStick[1]) ? right.mStick[0] : 0.0f, snap, scene.mDt,
                                      1.2f * static_cast<float>(PortSettings::VrTurnSpeed()));
        turning = snap == 0 && by != 0.0f;
        turn += by;
        const Controller& left = sRig.mHand[0];
        const bool stick = left.mStick[0] * left.mStick[0] + left.mStick[1] * left.mStick[1] > 0.04f;
        const bool room = PortSettings::VrRoomWalk() && !scene.mDown;
        const float step[3] = {scene.mAt[0] - sWasAt[0], scene.mAt[1] - sWasAt[1], 0.0f};
        if (room)
        {
            // His own steps about the room walk the character after him. As that one comes along, the room moves the other
            // way under it, so that the walls the player has walked up to stay where they are.
            const bool known = sHaveWas && fabsf(step[0]) + fabsf(step[1]) < 0.2f;
            const Vec went = known ? Scale(WayBack(step), 1.0f / kCellsPerMetre) : Vec();
            const Vec came = RoomStep(sRig.mHead.mAt, went);
            if (sRoom.Walking() && !stick)
            {
                MoveOrigin(came, 0.0f);
                ReadHands(&sRig);
            }
            sRoomPush = sRoom.Update(sRig.mHead.mAt, stick, Length(came), Length(Sub(went, came)), scene.mDt);
        }
        // Where he cannot follow (a wall, a car), and without ROOM WALK, his place comes along past the leash's end.
        const Vec middle = Leash({0.0f, 0.0f, 0.0f}, sRig.mHead.mAt, room ? 0.45f : 0.30f);
        if (middle.x != 0.0f || middle.z != 0.0f)
        {
            MoveOrigin(middle, 0.0f);
            ReadHands(&sRig);
        }
    }
    if (scene.mGunRoom && !InMenu() && !PieOpen())
    {
        // The turret, and the room in it. Always evenly, whatever TURNING says: a gun laid by steps of 30 degrees hits nothing.
        const float x = sRig.mHand[1].mStick[0];
        const float by = sTurn.Update(fabsf(x) > fabsf(sRig.mHand[1].mStick[1]) ? x * fabsf(x) : 0.0f, 0, scene.mDt, 1.2f);
        turning = by != 0.0f;
        turn += by;
    }
    memcpy(sWasAt, scene.mAt, sizeof(sWasAt));
    sHaveWas = !scene.mInCar;
    PlacePie(scene.mDt);
    Steer(scene);
    Shade(scene, turning);
    return turn;
}

void SetCabin(const Cabin& cabin)
{
    sCabin = cabin;
    sCabinAge = 0;
}

bool HeadOut(const Scene& scene, float radius)
{
    if (!sHaveRig || scene.mInCar || scene.mBoarding || !scene.mSolid)
    {
        return false;
    }
    // The furthest place on the way from the character's own middle to the head that is out of the wall.
    const Vec head = sRig.mHead.mAt;
    float free = 0.0f, barred = 1.0f;
    const auto blocked = [&](float k) {
        float at[3];
        Copy(at, PlaceInLevel({head.x * k, head.y, head.z * k}));
        return scene.mSolid(at, radius) == kLevel;
    };
    if (head.x * head.x + head.z * head.z < 1e-4f || blocked(0.0f))
    {
        return false;
    }
    for (int i = 0; i < 7; i++)
    {
        const float k = (free + barred) * 0.5f;
        (blocked(k) ? barred : free) = k;
    }
    MoveOrigin({head.x * (1.0f - free), 0.0f, head.z * (1.0f - free)}, 0.0f);
    return true;
}

namespace
{
const float kHandRadius = 0.0105f; // cells: a fist of four and a half centimetres

struct Around
{
    const Scene* mScene;
    float mRadius;
};
bool Barred(const Vec& at, void* pWith)
{
    const Around& around = *static_cast<const Around*>(pWith);
    const float place[3] = {at.x, at.y, at.z};
    return around.mScene->mSolid(place, around.mRadius) != kFree;
}

Vec InLevel(const Vec& at)
{
    const PortPass3D::Vec3 place = PlaceInLevel(at);
    return {place.mX, place.mY, place.mZ};
}

Vec WayOf(const Vec& way)
{
    const PortPass3D::Vec3 out = WayInLevel(way);
    return {out.mX, out.mY, out.mZ};
}

bool LineFree(const Vec& from, const Vec& to, Around* pAround)
{
    const Vec line = Sub(to, from);
    const int count = static_cast<int>(Length(line) / 0.009f) + 1;
    for (int i = 1; i <= count; i++)
    {
        if (Barred(Add(from, Scale(line, static_cast<float>(i) / static_cast<float>(count))), pAround))
        {
            return false;
        }
    }
    return true;
}

// The same in the seat: the dashboard, the doors, the roof, the panes and the seats of his own car. The hand is a fist and,
// as far as it is open, the fingers before it. What it holds or works (the rim, the lever, the radio, the door's handle) goes
// by where the player's own hand is, so nothing gets out of reach.
Vec StoppedInside(const Scene& scene, int hand, const Vec& fingers)
{
    const Vec wanted = InLevel(sRig.mHand[hand].mGrip.mAt);
    if (!PortSettings::VrCollision() || !sCabin.mCage || sCabinAge > 2 || scene.mBoarding || !sRig.mHand[hand].mOn)
    {
        sInsideOk[hand] = sInsideTouch[hand] = false;
        return wanted;
    }
    const Vec left = {sCabin.mLeft[0], sCabin.mLeft[1], sCabin.mLeft[2]}, top = {sCabin.mTop[0], sCabin.mTop[1], sCabin.mTop[2]},
              back = {sCabin.mBack[0], sCabin.mBack[1], sCabin.mBack[2]};
    const Vec car = {sCabin.mCar[0], sCabin.mCar[1], sCabin.mCar[2]};
    const float inv = 1.0f / sCabin.mScale;
    const auto within = [&](const Vec& way) { return Vec{Dot(way, left) * inv, Dot(way, top) * inv, Dot(way, back) * inv}; };
    const PortVR::Cage& cage = *sCabin.mCage;
    const float step = 0.0036f * inv;
    const Vec to = within(Sub(wanted, car));
    const PortVR::Cage::Ball fist = {{}, 0.0095f * inv};
    const Vec start = {sCabin.mFree[0], sCabin.mFree[1], sCabin.mFree[2]};
    Vec at = sInsideOk[hand] && Length(Sub(sInside[hand], to)) < 0.17f * inv && cage.Free(sInside[hand], fist.mRadius * 0.98f) ? sInside[hand] : start;
    at = cage.Slide(at, to, step, &fist, 1);
    if (Length(Sub(at, to)) > 0.004f * inv)
    {
        // Held up by something it went behind: straight from before the seat it may get nearer.
        const Vec other = cage.Slide(start, to, step, &fist, 1);
        at = Length(Sub(other, to)) < Length(Sub(at, to)) - 0.004f * inv ? other : at;
    }
    sInside[hand] = at;
    sInsideOk[hand] = true;
    // The fingers grow out of the fist, for them to come out on this side of what is before them.
    const float open = fmaxf(0.0f, fminf(1.0f, fmaxf(sFingers[hand].mOpen[0], sFingers[hand].mOpen[1])));
    const float reach = (0.045f + 0.045f * open) * kCellsPerMetre * inv;
    const Vec ahead = Scale(within(WayOf(fingers)), sCabin.mScale);
    PortVR::Cage::Ball balls[2] = {fist, {{}, 0.0052f * inv}};
    for (int i = 1; i <= 8; i++)
    {
        balls[1].mOff = Scale(ahead, reach * static_cast<float>(i) / 8.0f);
        Vec next = at;
        if (!cage.Out(&next, balls, 2))
        {
            break;
        }
        at = next;
    }
    const float off = Length(Sub(at, to)) * sCabin.mScale;
    static float sTold[2];
    if (sDbg && (sTold[hand] += scene.mDt) > 0.5f)
    {
        sTold[hand] = 0.0f;
        printf("[vr] cabin %s at %.3f %.3f %.3f off %.3f m in it %.4f %.4f\n", hand ? "right" : "left", at.x, at.y, at.z, off / kCellsPerMetre,
               cage.Depth(at, balls[0].mRadius, nullptr), cage.Depth(Add(at, balls[1].mOff), balls[1].mRadius, nullptr));
    }
    const bool busy = HandBusy(hand) || InMenu();
    const bool touch = !busy && off > (sInsideTouch[hand] ? 0.0008f : 0.0024f);
    if (touch && !sInsideTouch[hand])
    {
        Buzz(hand, 0.25f, 0.02f);
        if (sDbg)
        {
            fprintf(stderr, "[vr] the %s hand touches the cabin\n", hand ? "right" : "left");
        }
    }
    sInsideTouch[hand] = touch;
    return Add(car, Scale(Add(Add(Scale(left, at.x), Scale(top, at.y)), Scale(back, at.z)), sCabin.mScale));
}

// The hand stops at a wall, a car, a lamp post, a body, and slides along it. In the level's own measure.
Vec Stopped(const Scene& scene, int hand, const Vec& fingers)
{
    const Vec wanted = InLevel(sRig.mHand[hand].mGrip.mAt);
    const Vec chest = InLevel(Add(sRig.mHead.mAt, {0.0f, -0.28f, 0.0f}));
    Around around = {&scene, kHandRadius};
    const Solid was = sTouch[hand];
    sTouch[hand] = kFree;
    if (scene.mInCar)
    {
        sShownOk[hand] = false;
        sPressed[hand] = {};
        return StoppedInside(scene, hand, fingers);
    }
    if (!PortSettings::VrCollision() || !scene.mSolid || scene.mBoarding || scene.mDown || Barred(chest, &around))
    {
        sShownOk[hand] = false;
        sPressed[hand] = {};
        return wanted;
    }
    sPressed[hand] = {};
    if (LineFree(chest, wanted, &around))
    {
        sShown[hand] = wanted;
        sShownOk[hand] = true;
        return wanted;
    }
    if (!sShownOk[hand] || Length(Sub(wanted, sShown[hand])) > 0.17f || Barred(sShown[hand], &around))
    {
        sShown[hand] = chest; // it lost its way: again from the body
    }
    sShown[hand] = SlideTo(sShown[hand], wanted, 0.0036f, Barred, &around);
    sShownOk[hand] = true;
    const float place[3] = {sShown[hand].x, sShown[hand].y, sShown[hand].z};
    sPressed[hand] = Sub(wanted, sShown[hand]);
    if (Length(Sub(wanted, sShown[hand])) > 0.002f)
    {
        const Solid now = scene.mSolid(place, kHandRadius * 1.7f);
        sTouch[hand] = now == kFree ? was : now;
        if (was == kFree && sTouch[hand] != kFree)
        {
            Buzz(hand, sTouch[hand] == kBody ? 0.55f : 0.35f, 0.03f);
            if (sDbg)
            {
                fprintf(stderr, "[vr] the %s hand touches %s\n", hand ? "right" : "left",
                        sTouch[hand] == kLevel ? "the level" : (sTouch[hand] == kThing ? "a thing" : "a body"));
            }
        }
    }
    return sShown[hand];
}

// What the whole of a gun is in, moved by `by` (the player's own space). A body stops it as a wall does, but is shot all the same.
struct GunAround
{
    const Scene* mScene;
    Vec mPoint[kBulkPoints]; // in the level
    int mCount;
    float mRadius;
    bool mBodies;
    int mLast; // the one that was in something the last time: it most likely is again
};
bool GunIn(const Vec& by, void* pWith)
{
    GunAround& gun = *static_cast<GunAround*>(pWith);
    const Vec off = Scale(WayOf(by), kCellsPerMetre);
    for (int i = -1; i < gun.mCount; i++)
    {
        const int which = i < 0 ? gun.mLast : i;
        if (i == gun.mLast)
        {
            continue;
        }
        const Vec at = Add(gun.mPoint[which], off);
        const float place[3] = {at.x, at.y, at.z};
        const Solid solid = gun.mScene->mSolid(place, gun.mRadius);
        if (solid != kFree && (gun.mBodies || solid != kBody))
        {
            gun.mLast = which;
            return true;
        }
    }
    return false;
}

// What is between the level's place of a hand and the player's own of it, in his own space (metres).
Vec InRoom(const Vec& way)
{
    const float k = 1.0f / kCellsPerMetre;
    return {Dot(way, WayOf({1.0f, 0.0f, 0.0f})) * k, Dot(way, WayOf({0.0f, 1.0f, 0.0f})) * k, Dot(way, WayOf({0.0f, 0.0f, 1.0f})) * k};
}

// The gun at `gun`, the hand that holds it at `at` in the level: how far walls, cars, posts and people keep it off (metres, the
// player's own space). *pBarred: it finds no room, and does not fire.
Vec KeptOff(const Scene& scene, int hand, int weapon, const Pose& gun, const Vec& at, bool* pBarred)
{
    static Vec sLast[2];
    *pBarred = false;
    Vec room[kBulkPoints];
    GunAround around = {&scene, {}, PointsOf(BulkOf(weapon), gun, room), fmaxf(BulkOf(weapon).mThick * kCellsPerMetre, 0.0050f), true, 0};
    if (around.mCount <= 0)
    {
        sLast[hand] = {};
        return {};
    }
    for (int i = 0; i < around.mCount; i++)
    {
        around.mPoint[i] = Add(at, Scale(WayOf(Sub(room[i], gun.mAt)), kCellsPerMetre));
    }
    const float kMost = 0.30f;
    Vec by;
    bool clear = WayClear(gun, kMost, GunIn, &around, sLast[hand], &by);
    if (!clear)
    {
        around.mBodies = false; // in a crowd: only what stands for good counts
        clear = WayClear(gun, kMost, GunIn, &around, sLast[hand], &by);
    }
    if (!clear)
    {
        by = Turn(gun.mTurn, {0.0f, 0.0f, kMost});
        *pBarred = true;
    }
    sLast[hand] = by;
    return by;
}

// The thick line of the gun in a hand, as it is seen.
struct GunLine
{
    Vec mRear, mMuzzle;
    float mThick = 0.0f;
};
GunLine LineOf(int weapon, const Pose& gun)
{
    const GunBulk& bulk = BulkOf(weapon);
    return {Add(gun.mAt, Turn(gun.mTurn, {0.0f, bulk.mUp, bulk.mBehind})), Add(gun.mAt, Turn(gun.mTurn, {0.0f, bulk.mUp, -bulk.mAhead})), bulk.mThick};
}

// A hand over something it can take feels it, and takes it when it closes.
void ForThings()
{
    for (int hand = 0; hand < 2; hand++)
    {
        float at[3];
        Copy(at, PlaceInLevel(sRig.mHand[hand].mGrip.mAt));
        const bool free = sRig.mHand[hand].mOn && !(hand == 0 && (sMagazine.InHand() || sTwoHands)) && !IsNetworkGame();
        const bool close = free && InReach(at) != nullptr;
        if (close && !sNearThing[hand])
        {
            Buzz(hand, 0.25f, 0.02f);
        }
        sNearThing[hand] = close;
        if (close && sGripNew[hand] && !(hand == 1 && OneGun() && AtGun(1)))
        {
            sGrab[hand] = true;
            memcpy(sGrabAt[hand], at, sizeof(at));
        }
    }
}

// The phones: a hand that closes on a receiver takes it off the hook; at the ear of a phone that rings it answers. Let go of,
// or taken further than its cord goes, it is back on the hook.
void ForReceivers(const Scene& scene, PortModels3DDraw::OwnBody* pBody, bool armed)
{
    static bool sNear[2];
    const float kCord = 0.36f; // cells from the hook: a metre and a half
    const bool may = !scene.mInCar && !scene.mBoarding && !scene.mDown && !IsNetworkGame() && !PortSaves::Replaying();
    if (sCall.mHand >= 0)
    {
        const int hand = sCall.mHand;
        const Phone* pPhone = nullptr;
        for (int i = 0; i < sPhoneCount; i++)
        {
            pPhone = sPhones[i].mId == sCall.mId ? &sPhones[i] : pPhone;
        }
        const Controller& c = sRig.mHand[hand];
        if (!may || !pPhone || !sSqueezed[hand] || !c.mOn || Length(Sub(InLevel(c.mGrip.mAt), pPhone->mHook)) > kCord)
        {
            if (sDbg)
            {
                fprintf(stderr, "[vr] the receiver is back on its hook\n");
            }
            sCall = Call();
            Buzz(hand, 0.4f, 0.04f);
        }
        else
        {
            Vec fingers, thumb;
            HandWays(c, &fingers, &thumb);
            const Vec cup = Add(c.mGrip.mAt, Scale(thumb, kReceiverHalf));
            float away = 1.0f;
            for (const float side : {-0.075f, 0.075f})
            {
                away = fminf(away, Length(Sub(cup, Add(sRig.mHead.mAt, Turn(sRig.mHead.mTurn, {side, -0.02f, 0.08f})))));
            }
            const bool was = sCall.mAtEar > 0.2f;
            sCall.mAtEar = away < (was ? 0.17f : 0.13f) ? sCall.mAtEar + scene.mDt : 0.0f;
            if (!was && sCall.mAtEar > 0.2f)
            {
                Buzz(hand, 0.3f, 0.03f);
                if (sDbg)
                {
                    fprintf(stderr, "[vr] the receiver is at the ear%s\n", pPhone->mRings ? ", the phone rings" : "");
                }
            }
            sCall.mAnswer = pPhone->mRings && sCall.mAtEar > 0.2f;
        }
    }
    for (int hand = 0; hand < 2 && may && sCall.mHand < 0 && !InMenu(); hand++)
    {
        // The right hand is the gun's, unless there is no other one.
        const Controller& c = sRig.mHand[hand];
        const bool free = c.mOn && (hand == 0 ? !sMagazine.InHand() && !sTwoHands : !armed || !sRig.mHand[0].mOn);
        const Phone* pBest = nullptr;
        float best = 0.045f;
        for (int i = 0; i < sPhoneCount && free; i++)
        {
            const float away = Length(Sub(InLevel(c.mGrip.mAt), sPhones[i].mHook));
            if (away < best)
            {
                best = away;
                pBest = &sPhones[i];
            }
        }
        if (pBest && !sNear[hand])
        {
            Buzz(hand, 0.25f, 0.02f);
        }
        sNear[hand] = pBest != nullptr;
        if (sDbg && sGripNew[hand] && sPhoneCount > 0)
        {
            const Vec at = InLevel(c.mGrip.mAt);
            fprintf(stderr, "[vr] the %s hand closes at %.2f %.2f z %.2f, %s, %d phones\n", hand ? "right" : "left", at.x, at.y, at.z,
                    free ? "free" : "busy", sPhoneCount);
        }
        if (pBest && sGripNew[hand])
        {
            sCall = Call();
            sCall.mHand = hand;
            sCall.mId = pBest->mId;
            sGrip[hand] = sGripNew[hand] = sGrab[hand] = false;
            Buzz(hand, 0.7f, 0.05f);
            if (sDbg)
            {
                fprintf(stderr, "[vr] the %s hand takes the receiver of phone %d\n", hand ? "right" : "left", sCall.mId);
            }
        }
    }
    sPhoneCount = 0; // the frame that is drawn now notes them again
    if (sCall.mHand < 0)
    {
        return;
    }
    PortModels3DDraw::OwnHand& own = pBody->mHand[sCall.mHand];
    own.mHolds = 25; // tools/models/propsmith/street.py, receiver
    own.mGun = false;
    pBody->mNoGun = pBody->mNoGun || sCall.mHand == 1;
    for (float& open : own.mOpen)
    {
        open = 0.0f;
    }
    const float half = kReceiverHalf * 1.33f * kCellsPerMetre;
    sCall.mMouth = {own.mAt[0] - own.mThumb[0] * half, own.mAt[1] - own.mThumb[1] * half, own.mAt[2] - own.mThumb[2] * half};
}

// The cigarette in the hand: where its ends are, what the trigger draws, and the flight of the one he lets go of.
void ForCigarette(const Scene& scene, PortModels3DDraw::OwnBody* pBody, bool armed)
{
    if (sSmoke.mHand < 0)
    {
        return;
    }
    const int hand = sSmoke.mHand;
    const Controller& c = sRig.mHand[hand];
    PortModels3DDraw::OwnHand& own = pBody->mHand[hand];
    // The two ends from the middle of the fist, in the hand's own measure (weapons.py, cigarette): across the palm, up along
    // the hand and back from the thumb.
    const Vec fingers = {own.mFingers[0], own.mFingers[1], own.mFingers[2]}, thumb = {own.mThumb[0], own.mThumb[1], own.mThumb[2]};
    const Vec across = Scale(Unit(CrossOf(fingers, thumb)), hand ? 1.0f : -1.0f);
    const Vec fist = {own.mAt[0], own.mAt[1], own.mAt[2]};
    const auto end = [&](float x, float y) { return Add(fist, Add(Scale(across, x), Scale(fingers, y))); };
    const Vec bite = end(-0.0094f, 0.0075f);
    sSmoke.mLit = end(-0.0260f, 0.0158f);
    sSmoke.mAge += scene.mDt;
    const bool taken = hand == 1 ? armed && sRig.mHand[0].mOn : own.mGun || sMagazine.InHand();
    if (!sSqueezed[hand] || !c.mOn || taken)
    {
        sStub = Falling();
        sStub.mModel = 27;
        sStub.mAt = Scale(Add(bite, sSmoke.mLit), 0.5f);
        const PortPass3D::Vec3 speed = WayInLevel(Scale(c.mSpeed, kCellsPerMetre));
        sStub.mSpeed = {speed.mX, speed.mY, speed.mZ};
        sStub.mAhead = Unit(Sub(sSmoke.mLit, bite));
        sStub.mTop = thumb;
        sExhale = fmaxf(sExhale, sSmoke.mBreath > 0.15f ? 0.35f + 0.6f * sSmoke.mBreath : 0.0f);
        sSmoke = Cigarette();
        Buzz(hand, 0.3f, 0.03f);
        if (sDbg)
        {
            fprintf(stderr, "[vr] the cigarette is thrown away\n");
        }
        return;
    }
    if (!own.mOn)
    {
        return; // he climbs into a car: his arms are the game's
    }
    sSmoke.mAtMouth = Length(Sub(c.mGrip.mAt, Mouth())) < (sSmoke.mAtMouth ? 0.20f : 0.16f);
    const bool draws = sTrigger[hand] && (sSmoke.mDraws || sSmoke.mAtMouth) && !InMenu();
    if (draws && !sSmoke.mDraws)
    {
        Buzz(hand, 0.2f, 0.05f);
        if (sDbg)
        {
            fprintf(stderr, "[vr] he draws on the cigarette\n");
        }
    }
    if (draws && sSmoke.mAtMouth)
    {
        sSmoke.mBreath = fminf(sSmoke.mBreath + scene.mDt, 2.0f);
    }
    else if (sSmoke.mBreath > 0.0f)
    {
        sExhale = sSmoke.mBreath > 0.15f ? 0.35f + 0.6f * sSmoke.mBreath : 0.0f;
        sSmoke.mBreath = 0.0f;
        if (sDbg)
        {
            fprintf(stderr, "[vr] he breathes the smoke out\n");
        }
    }
    sSmoke.mDraws = draws;
    own.mHolds = 26;
    own.mGun = false;
    pBody->mNoGun = pBody->mNoGun || hand == 1;
    const float open[5] = {0.35f, 0.35f, 0.05f, -0.10f, 0.25f};
    memcpy(own.mOpen, open, sizeof(open));
}

// The people in the street: whom the hands strike, push and greet, whom the gun is held at (vr_people.cpp).
void ForPeople(const Scene& scene, const PortModels3DDraw::OwnBody& body, int weapon, const Vec aim[2])
{
    const bool may = !scene.mInCar && !scene.mBoarding && !scene.mDown && !InMenu() && !PieOpen() && !IsNetworkGame() && !PortSaves::Replaying();
    PortVRPeople::Frame frame;
    for (int hand = 0; hand < 2 && may; hand++)
    {
        const Controller& c = sRig.mHand[hand];
        PortVRPeople::Hand& own = frame.mHand[hand];
        own.mOn = c.mOn && body.mHand[hand].mOn;
        if (!own.mOn)
        {
            continue;
        }
        own.mOpen = !sGrip[hand] && !Holds(hand) && !body.mHand[hand].mGun;
        own.mTouches = sTouch[hand] == kBody;
        own.mWaves = sWaves[hand];
        memcpy(own.mAt, body.mHand[hand].mAt, sizeof(own.mAt));
        Copy(own.mSpeed, WayInLevel(Scale(c.mSpeed, kCellsPerMetre)));
        own.mPress[0] = sPressed[hand].x;
        own.mPress[1] = sPressed[hand].y;
        own.mPress[2] = sPressed[hand].z;
        if (sStrikes[hand])
        {
            float speed[3];
            Copy(speed, WayInLevel(Scale(sHardest[hand], kCellsPerMetre)));
            PortVRPeople::Strike(scene, own.mAt, speed);
        }
    }
    sStrikes[0] = sStrikes[1] = sWaves[0] = sWaves[1] = false;
    Copy(frame.mEye, PlaceInLevel(sRig.mHead.mAt));
    Copy(frame.mLook, WayInLevel(Turn(sRig.mHead.mTurn, {0.0f, 0.0f, -1.0f})));
    for (int hand = 0; hand < 2; hand++)
    {
        const PortModels3DDraw::OwnHand& own = body.mHand[hand];
        frame.mGun[hand] = may && weapon >= 0 && !IsBlow(weapon) && !IsThrown(weapon) && own.mOn && !sBarred[hand] && (hand == 1 || own.mGun);
        Copy(frame.mGunWay[hand], WayInLevel(aim[hand]));
        memcpy(frame.mGunAt[hand], own.mAt, sizeof(frame.mGunAt[hand]));
    }
    Scene seen = scene;
    if (!may)
    {
        seen.mBodyAt = nullptr;
        seen.mBodyOnRay = nullptr;
        seen.mBodies = nullptr;
    }
    PortVRPeople::Look(seen, frame);
}

// A shot of one gun of the pair kicks that gun alone: the spring of the body's own recoil (frame3d.cpp, mKick).
float KickOf(PairGun* pGun, float dt)
{
    const float kPull = 6.2831853f * 4.6f;
    for (float left = fminf(dt, 0.1f); left > 0.0f; left -= 0.005f)
    {
        const float step = fminf(left, 0.005f);
        pGun->mKickSpeed -= (kPull * kPull * pGun->mKick + 2.0f * 0.55f * kPull * pGun->mKickSpeed) * step;
        pGun->mKick += pGun->mKickSpeed * step;
    }
    return pGun->mKick;
}

// The left hand and the gun in the right one do not go through each other, nor do the two pistols. A hand at work on the gun (it
// carries it, pulls at its magazine or brings one) is let through.
void KeepApart(const Scene& scene, int weapon, const Vec& fingers, const bool guns[2], Pose shown[2], PortModels3DDraw::OwnBody* pBody, Vec moved[2])
{
    static bool sTouching;
    static float sFree = 1.0f; // 0 while the hand is at work
    const bool works = sTwoHands || sPulling || sMagazine.InHand();
    sFree += ((works ? 0.0f : 1.0f) - sFree) * (1.0f - expf(-scene.mDt / 0.06f));
    if (!PortSettings::VrCollision() || !guns[1] || !pBody->mHand[0].mOn || scene.mInCar)
    {
        sTouching = false;
        return;
    }
    const GunLine right = LineOf(weapon, shown[1]);
    Vec push;
    if (guns[0])
    {
        const GunLine left = LineOf(weapon, shown[0]);
        push = Apart(right.mRear, right.mMuzzle, right.mThick, left.mRear, left.mMuzzle, left.mThick);
    }
    else
    {
        const Vec fist = Add(sRig.mHand[0].mGrip.mAt, InRoom(moved[0]));
        const float open = fmaxf(0.0f, fminf(1.0f, fmaxf(sFingers[0].mOpen[0], sFingers[0].mOpen[1]))); // the fingers, as far as they are out
        push = Scale(Apart(right.mRear, right.mMuzzle, right.mThick, fist, Add(fist, Scale(fingers, 0.11f * open)), 0.034f), sFree);
    }
    const auto move = [&](int hand, const Vec& by) {
        const Vec level = Scale(WayOf(by), kCellsPerMetre);
        moved[hand] = Add(moved[hand], level);
        pBody->mHand[hand].mAt[0] += level.x;
        pBody->mHand[hand].mAt[1] += level.y;
        pBody->mHand[hand].mAt[2] += level.z;
        shown[hand].mAt = Add(shown[hand].mAt, by);
    };
    if (guns[0])
    {
        move(0, Scale(push, 0.5f));
        move(1, Scale(push, -0.5f));
        sGunHeld = shown[1];
    }
    else
    {
        // The lighter gives way: a fist can push a pistol aside, and goes round a launcher.
        const float gives = 0.55f / (0.55f + BulkOf(weapon).mKilos);
        move(0, Scale(push, 1.0f - gives));
        move(1, Scale(push, -gives));
        sGunHeld = shown[1];
    }
    const bool touching = Length(push) > (sTouching ? 0.001f : 0.004f);
    if (touching && !sTouching)
    {
        Buzz(0, 0.30f, 0.025f);
        Buzz(1, 0.30f, 0.025f);
        if (sDbg)
        {
            fprintf(stderr, "[vr] the left hand touches the gun\n");
        }
    }
    sTouching = touching;
}

// The gun in its holster, on the back or at the hip.
void HangGun(PortModels3DDraw::OwnBody* pBody)
{
    if (!OneGun() || sCarry.Drawn() || sCarry.Weapon() < 0 || sCarry.Weapon() > weapon_type::dual_pistol)
    {
        return;
    }
    const bool back = PortSettings::VrHolster() == 0;
    const Quat torso = YawTurn(sBodyYaw);
    Vec at = back ? Vec{0.12f, -0.24f, 0.31f} : Vec{0.225f, -0.70f, 0.10f};
    const Vec ahead = back ? Vec{-0.45f, -0.89f, 0.0f} : Vec{0.0f, -0.98f, -0.18f};
    const Vec top = back ? Vec{0.89f, -0.45f, 0.0f} : Vec{0.0f, 0.18f, -0.98f};
    if (const char* pDebug = sDbg ? getenv("REG2_VR_STOWAT") : nullptr)
    {
        sscanf(pDebug, "%f,%f,%f", &at.x, &at.y, &at.z); // the test's: ahead of the eyes, to see how it hangs
    }
    pBody->mStowed = sCarry.Weapon();
    Copy(pBody->mStowAt, PlaceInLevel(Add(sRig.mHead.mAt, Turn(torso, at))));
    Copy(pBody->mStowAhead, WayInLevel(Turn(torso, ahead)));
    Copy(pBody->mStowTop, WayInLevel(Turn(torso, top)));
}
} // namespace

bool PlaceHands(const Scene& scene, PortPass3D::Camera* pAim, PortPass3D::Camera* pLeft)
{
    if (!Running() || !EyesReady() || !ReadHands(&sRig))
    {
        return false;
    }
    const int weapon = WeaponInHand(Local());
    const bool armed = !scene.mInCar && !IsBlow(weapon);
    const bool baton = !scene.mInCar && weapon == weapon_type::electro_batton;
    PortModels3DDraw::OwnBody body;
    Vec aim[2] = {{0.0f, 0.0f, -1.0f}, {0.0f, 0.0f, -1.0f}};
    Vec moved[2]; // how far what is solid keeps the hands from where the player's own are
    static bool sPushed[2];
    static Heft sHeft[2];
    static Vec sOff[2]; // how far the guns are kept off, eased
    Pose shown[2];      // the guns as they are seen, in the player's own space
    bool guns[2] = {};
    const bool pair = !scene.mInCar && Pair();
    Vec along[2];
    for (int hand = 0; hand < 2; hand++)
    {
        const Controller& c = sRig.mHand[hand];
        PortModels3DDraw::OwnHand& own = body.mHand[hand];
        // While he climbs in or out and while he lies on the ground his arms do what the game has them do.
        own.mOn = c.mOn && !scene.mBoarding && !scene.mDown;
        own.mGun = own.mOn && ((hand == 1 && (armed || baton)) || (hand == 0 && weapon == weapon_type::dual_pistol && !scene.mInCar));
        if (hand == 1 && HandThrows(weapon) && sSinceThrow < kEmptyHand)
        {
            own.mGun = false; // it has just flown off
            body.mNoGun = true;
        }
        const bool gun = (hand == 1 && armed) || (hand == 0 && weapon == weapon_type::dual_pistol && !scene.mInCar);
        Vec fingers, thumb;
        HandWays(c, &fingers, &thumb);
        if (gun)
        {
            // A barrel goes where the controller points.
            fingers = Turn(c.mAim.mTurn, {0.0f, 0.0f, -1.0f});
            thumb = Turn(c.mAim.mTurn, {0.0f, 1.0f, 0.0f});
            if (hand == 1)
            {
                bool steadied = false;
                fingers = Steadied(scene, fingers, weapon, &steadied);
            }
        }
        Vec at = Stopped(scene, hand, fingers);
        guns[hand] = gun && c.mOn && !IsThrown(weapon) && BulkOf(weapon).mAhead > 0.0f;
        if (guns[hand])
        {
            // Its weight: the gun comes after the hand, and the fist stays on it.
            const Pose held = {c.mGrip.mAt, Facing(fingers, thumb)};
            shown[hand] = sHeft[hand].Step(held, BulkOf(weapon).mKilos, hand == 1 ? sTwoEase : 0.0f, scene.mDt);
            fingers = Turn(shown[hand].mTurn, {0.0f, 0.0f, -1.0f});
            thumb = Turn(shown[hand].mTurn, {0.0f, 1.0f, 0.0f});
            at = Add(at, Scale(WayOf(Sub(shown[hand].mAt, c.mGrip.mAt)), kCellsPerMetre));
        }
        else
        {
            sHeft[hand].Reset();
        }
        if (gun)
        {
            aim[hand] = fingers;
        }
        if (hand == 0)
        {
            // The magazine slides into line with the well; once it is in, the hand eases back to where the player has his own.
            static float sLine;
            static Vec sLineWay;
            sLine += ((sMagazine.InHand() ? sGuide : 0.0f) - sLine) * (1.0f - expf(-scene.mDt / 0.05f));
            sLineWay = sGuide > 0.0f ? sGuideWay : sLineWay;
            if (sLine > 0.005f)
            {
                const MagazineWell& well = WellOf(weapon);
                if (well.mTurned || well.mRound)
                {
                    const Quat turn = GunHeld().mTurn;
                    const Vec lies = LiesIn(well);
                    Vec top = Turn(turn, lies), front = Turn(turn, {0.0f, lies.z, -lies.y});
                    if (well.mRound)
                    {
                        // However the hand is turned about it; a tank also either end first.
                        top = !well.mTurned && Dot(thumb, top) < 0.0f ? Scale(top, -1.0f) : top;
                        front = Unit(Sub(fingers, Scale(top, Dot(fingers, top))));
                    }
                    fingers = Unit(Add(Scale(fingers, 1.0f - sLine), Scale(front, sLine)));
                    thumb = Unit(Add(Scale(thumb, 1.0f - sLine), Scale(top, sLine)));
                }
                const PortPass3D::Vec3 way = WayInLevel(sLineWay);
                const float k = sLine * kCellsPerMetre;
                at = Add(at, {way.mX * k, way.mY * k, way.mZ * k});
            }
        }
        if (guns[hand] && PortSettings::VrCollision() && scene.mSolid && !scene.mBoarding && !scene.mDown)
        {
            // The whole of the gun stops at what is solid. Where it finds no room within an arm's give, it does not fire.
            const Vec off = KeptOff(scene, hand, weapon, shown[hand], at, &sBarred[hand]);
            const bool pushed = Length(off) > 0.004f;
            if (pushed && !sPushed[hand])
            {
                Buzz(hand, 0.35f, 0.03f);
            }
            if (sDbg && pushed != sPushed[hand])
            {
                fprintf(stderr, "[vr] the %s gun is %s: %.3f %.3f %.3f%s\n", hand ? "right" : "left", pushed ? "kept off" : "clear", off.x, off.y, off.z,
                        sBarred[hand] ? ", no room" : "");
            }
            sPushed[hand] = pushed;
            // Out at once, back a little softer: it does not shake on an edge.
            const bool out = Length(off) >= Length(sOff[hand]);
            sOff[hand] = Add(sOff[hand], Scale(Sub(off, sOff[hand]), 1.0f - expf(-scene.mDt / (out ? 0.018f : 0.060f))));
        }
        else
        {
            sPushed[hand] = sBarred[hand] = false;
            sOff[hand] = {};
        }
        at = Add(at, Scale(WayOf(sOff[hand]), kCellsPerMetre));
        own.mKicks = pair;
        own.mKick = pair ? KickOf(&sPair[hand], scene.mDt) : 0.0f;
        moved[hand] = Sub(at, InLevel(c.mGrip.mAt));
        own.mAt[0] = at.x;
        own.mAt[1] = at.y;
        own.mAt[2] = at.z;
        along[hand] = fingers;
        Copy(own.mFingers, WayInLevel(fingers));
        Copy(own.mThumb, WayInLevel(thumb));
        EaseFingers(&sFingers[hand], FingersFor(c.mInput, own.mGun || (hand == 0 && (sMagazine.InHand() || sTwoHands))), scene.mDt);
        memcpy(own.mOpen, sFingers[hand].mOpen, sizeof(own.mOpen));
        if (guns[hand])
        {
            shown[hand].mAt = Add(c.mGrip.mAt, InRoom(moved[hand]));
        }
    }
    sGunHeldOk = guns[1];
    sGunHeld = shown[1];
    KeepApart(scene, weapon, along[0], guns, shown, &body, moved);
    if (sTwoEase > 0.01f && body.mHand[0].mOn)
    {
        // The left hand lies under the barrel, wherever along it the player holds it.
        const float along = Dot(Sub(sRig.mHand[0].mGrip.mAt, sRig.mHand[1].mGrip.mAt), aim[1]);
        const Vec under = Add(sRig.mHand[1].mGrip.mAt, Add(Scale(aim[1], along), Scale(Turn(GunHeld().mTurn, {0, 1, 0}), 0.02f)));
        float to[3];
        Copy(to, PlaceInLevel(under));
        for (int i = 0; i < 3; i++)
        {
            to[i] += i == 0 ? moved[1].x : (i == 1 ? moved[1].y : moved[1].z);
            body.mHand[0].mAt[i] += (to[i] - body.mHand[0].mAt[i]) * sTwoEase;
        }
        // And its palm lies on the gun as in the game's own hold, however the controller is turned.
        body.mHand[0].mSupport = armed && (IsPistol(weapon) || IsLong(weapon)) ? sTwoEase : 0.0f;
        for (int f = 0; f < 5; f++)
        {
            body.mHand[0].mOpen[f] *= 1.0f - body.mHand[0].mSupport; // no trigger there for the first finger
        }
    }
    body.mHand[0].mHolds = sMagazine.InHand() ? MagazineModel(weapon) : -1;
    ForReceivers(scene, &body, armed);
    ForCigarette(scene, &body, armed || baton);
    // The launcher's one round is the rocket itself: fired, it is no longer in the tube.
    body.mGunOpen = armed && MagazineSize(weapon) > 0 && (!sMagazine.In() || (weapon == weapon_type::rocket && sMagazine.Rounds() <= 0));
    Fall(scene, &body);
    if (scene.mInCar)
    {
        if (sCabinAge <= 2 && !scene.mBoarding)
        {
            InCabin(scene, &body);
        }
    }
    else
    {
        // The body stands under the head and comes round after it. A crouch lowers it with the eyes.
        // Hands held out to one side bring the shoulders along.
        const float head = YawOf(sRig.mHead.mTurn);
        float hands = 0.0f;
        if (sRig.mHand[0].mOn && sRig.mHand[1].mOn)
        {
            const Vec out = Sub(Scale(Add(sRig.mHand[0].mGrip.mAt, sRig.mHand[1].mGrip.mAt), 0.5f), sRig.mHead.mAt);
            const float gap = WrapAngle(atan2f(-out.x, -out.z) - head), reach = sqrtf(out.x * out.x + out.z * out.z);
            hands = fabsf(gap) < 1.6f ? gap * 0.40f * fminf(reach / 0.30f, 1.0f) : 0.0f;
        }
        sBodyYaw = FollowYaw(sBodyYaw, WrapAngle(head + hands), scene.mWalking, scene.mDt);
        const float yaw = scene.mYaw + sBodyYaw;
        const PortPass3D::Vec3 at = PlaceInLevel(sRig.mHead.mAt);
        body.mPlace = !scene.mBoarding && !scene.mDown;
        body.mAngle = yaw;
        body.mX = at.mX - sinf(yaw) * 0.026f;
        body.mY = at.mY - cosf(yaw) * 0.026f;
        body.mSink = fminf(fmaxf(-sRig.mHead.mAt.y * kCellsPerMetre, 0.0f), 0.17f);
        HangGun(&body);
        if (!scene.mBoarding && !scene.mDown && !InMenu())
        {
            ForThings();
        }
        if (!scene.mBoarding && scene.mOnCar && !InMenu())
        {
            for (int hand = 0; hand < 2; hand++)
            {
                float place[3];
                Copy(place, PlaceInLevel(sRig.mHand[hand].mGrip.mAt));
                if (sGripNew[hand] && scene.mOnCar(place))
                {
                    if (sDbg)
                    {
                        fprintf(stderr, "[vr] the %s hand opens a car's door\n", hand ? "right" : "left");
                    }
                    Pulse(kEnterExit);
                    Buzz(hand, 0.8f, 0.10f);
                }
            }
        }
    }
    ForPeople(scene, body, weapon, aim);
    PlaceWrists(scene, along);
    PortModels3DDraw::SetOwnBody(body);
    const auto along3d = [&](int hand, const Vec& way, PortPass3D::Camera* pOut) {
        const Quat turn = Facing(way, {0.0f, 1.0f, 0.0f});
        pOut->mEye = PlaceInLevel(Add(sRig.mHand[hand].mGrip.mAt, Scale(Turn(guns[hand] ? shown[hand].mTurn : sRig.mHand[hand].mAim.mTurn, {0.0f, 1.0f, 0.0f}), 0.05f)));
        pOut->mEye.mX += moved[hand].x;
        pOut->mEye.mY += moved[hand].y;
        pOut->mEye.mZ += moved[hand].z;
        pOut->mRight = WayInLevel(Turn(turn, {1.0f, 0.0f, 0.0f}));
        pOut->mUp = WayInLevel(Turn(turn, {0.0f, 1.0f, 0.0f}));
        pOut->mFwd = WayInLevel(way);
    };
    if (armed && body.mHand[1].mOn && pAim)
    {
        // What the gun points at, not what the eyes look at. A bottle or a grenade goes the way the hand threw it: see
        // ThrowAs, and in a network game the game's own throw is aimed that way here.
        const Vec way = IsThrown(weapon) && !HandThrows(weapon) && sThrowAge < 0.30f ? sThrow : aim[1];
        along3d(1, way, pAim);
    }
    if (scene.mGunRoom && sCabinAge <= 2 && pAim)
    {
        // The tank's gun points ahead in its room, wherever he looks.
        pAim->mEye = Of(sCabin.mBreech);
        pAim->mRight = {-sCabin.mLeft[0], -sCabin.mLeft[1], -sCabin.mLeft[2]};
        pAim->mUp = Of(sCabin.mTop);
        pAim->mFwd = {-sCabin.mBack[0], -sCabin.mBack[1], -sCabin.mBack[2]};
    }
    if (!pair || !body.mHand[0].mOn || !pLeft)
    {
        return false;
    }
    along3d(0, aim[0], pLeft);
    return true;
}

float WalkYaw()
{
    if (!sHaveRig || !Running() || sView == kViewAbove)
    {
        return 0.0f; // from above up the stick is up the map
    }
    if (sInCar || sView != kViewEyes)
    {
        return YawOf(sRig.mHead.mTurn); // nobody walks there: it is where the roof gun turns to
    }
    return PortSettings::VrMoveHand() && sRig.mHand[0].mOn ? YawOf(sRig.mHand[0].mAim.mTurn) : YawOf(sRig.mHead.mTurn);
}

bool AimStick(float out[2])
{
    out[0] = out[1] = 0.0f;
    if (!sHaveRig || !Running() || sView != kViewAbove || InMenu() || PieOpen())
    {
        return false;
    }
    const float *pAim = sRig.mHand[1].mStick, *pWalk = sRig.mHand[0].mStick;
    const bool aims = pAim[0] * pAim[0] + pAim[1] * pAim[1] > 0.16f;
    const float* pWay = aims ? pAim : (!sInCar && pWalk[0] * pWalk[0] + pWalk[1] * pWalk[1] > 0.09f ? pWalk : nullptr);
    if (pWay)
    {
        out[0] = pWay[0];
        out[1] = pWay[1];
    }
    return aims;
}

bool Playing()
{
    return Running() && sHaveRig && !InMenu();
}

bool Used()
{
    Rig rig;
    if (!Running() || !ReadHands(&rig))
    {
        return false;
    }
    SetMenu(port_GameRunning() && PortPauseMenu::IsOpen());
    PortVRMenu::Point(rig);
    for (const Controller& c : rig.mHand)
    {
        if (c.mInput.mTrigger > 0.3f || c.mInput.mSqueeze > 0.5f || fabsf(c.mStick[0]) > 0.4f || fabsf(c.mStick[1]) > 0.4f ||
            c.mStickClick || c.mPrimary || c.mSecondary || c.mMenu)
        {
            return true;
        }
    }
    return false;
}

bool Skips()
{
    return Running() && !port_GameRunning() &&
           (port_MovieShowing() || (gFrontend && (gFrontend->mCurrentPageIdx == MENUPAGE_PLAY_INTRO || gFrontend->mCurrentPageIdx == MENUPAGE_CREDITS)));
}

namespace
{
// X and Y still held from the game as a menu comes up are not presses in it.
bool sOldX, sOldY;
void HoldOver(const Rig& rig, bool menu)
{
    sOldX = rig.mHand[0].mPrimary && (!menu || sOldX);
    sOldY = rig.mHand[0].mSecondary && (!menu || sOldY);
}
} // namespace

bool Button(int button)
{
    Rig rig;
    if (!Running() || !ReadHands(&rig))
    {
        return false;
    }
    const bool menu = InMenu();
    HoldOver(rig, menu);
    if (button == SDL_GAMEPAD_BUTTON_START)
    {
        return SDL_GetTicks() < sStartUntil || (menu && !port_GameRunning() && rig.mHand[0].mMenu);
    }
    if (!menu)
    {
        return false; // in the game each control is asked for by itself (Control)
    }
    switch (button)
    {
        case SDL_GAMEPAD_BUTTON_SOUTH:
            if (Skips())
            {
                for (const Controller& c : rig.mHand)
                {
                    if (c.mInput.mTrigger > 0.6f || c.mPrimary || c.mSecondary || c.mMenu || c.mStickClick)
                    {
                        return true;
                    }
                }
                return false;
            }
            // The trigger clicks where the hand points; off the menu it takes the chosen row, as A does.
            return rig.mHand[1].mPrimary || (rig.mHand[1].mInput.mTrigger > 0.6f && !PortVRMenu::Pointing());
        case SDL_GAMEPAD_BUTTON_EAST:
            return rig.mHand[1].mSecondary;
        case SDL_GAMEPAD_BUTTON_WEST:
            return rig.mHand[0].mPrimary && !sOldX;
        case SDL_GAMEPAD_BUTTON_NORTH:
            return rig.mHand[0].mSecondary && !sOldY;
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
            return rig.mHand[0].mInput.mSqueeze > 0.6f;
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
            return rig.mHand[1].mInput.mSqueeze > 0.6f;
        default:
            return false;
    }
}

float Axis(int axis)
{
    Rig rig;
    if (!Running() || !ReadHands(&rig))
    {
        return 0.0f;
    }
    const bool menu = InMenu(), pie = PieOpen();
    const float* pLeft = rig.mHand[0].mStick;
    float right[2] = {rig.mHand[1].mStick[0], rig.mHand[1].mStick[1]};
    if (!menu && PortWeaponWheel::Open() && sPieWas && right[0] * right[0] + right[1] * right[1] < 0.1f)
    {
        // The hand itself points into the weapon wheel: ten centimetres from where it was as the wheel came up.
        const Vec off = Turn(Inverse(YawTurn(YawOf(rig.mHead.mTurn))), Sub(rig.mHand[1].mGrip.mAt, sPieFrom));
        right[0] = fmaxf(fminf(off.x / 0.10f, 1.0f), -1.0f);
        right[1] = fmaxf(fminf(off.y / 0.10f, 1.0f), -1.0f);
    }
    float walk[2] = {pLeft[0], pLeft[1]};
    if (menu && !PortVRMenu::MovesMap())
    {
        // reG2-3D (turn 1182): either stick goes through a menu, one way at a time: a push up or down that leans aside
        // changes no value on its way.
        const float* pMost = fmaxf(fabsf(right[0]), fabsf(right[1])) > fmaxf(fabsf(pLeft[0]), fabsf(pLeft[1])) ? right : pLeft;
        const bool up = fabsf(pMost[1]) >= fabsf(pMost[0]);
        walk[0] = up ? 0.0f : pMost[0];
        walk[1] = up ? pMost[1] : 0.0f;
        // Held up or down it goes on by itself, nine rows a second, as the menus take a press and not a hold.
        static Uint64 sSince;
        static int sWay;
        const Uint64 now = SDL_GetTicks();
        const int way = fabsf(walk[1]) > 0.5f ? (walk[1] > 0.0f ? 1 : -1) : 0;
        sSince = way != sWay ? now : sSince;
        sWay = way;
        if (way && now > sSince + 400 && (now - sSince - 400) % 110 < 45)
        {
            walk[1] = 0.0f;
        }
    }
    if (!menu && !sInCar && (sRoomPush.x != 0.0f || sRoomPush.y != 0.0f))
    {
        // His steps about the room (RoomWalk), as the stick would say them: against the way it walks by (WalkYaw).
        const float yaw = WalkYaw(), c = cosf(yaw), s = sinf(yaw);
        walk[0] = sRoomPush.x * c + sRoomPush.y * s;
        walk[1] = sRoomPush.y * c - sRoomPush.x * s;
    }
    switch (axis)
    {
        case SDL_GAMEPAD_AXIS_LEFTX:
            return sInCar && !menu ? 0.0f : walk[0];
        case SDL_GAMEPAD_AXIS_LEFTY:
            return sInCar && !menu ? 0.0f : -walk[1];
        case SDL_GAMEPAD_AXIS_RIGHTX:
            return menu || pie ? right[0] : 0.0f;
        case SDL_GAMEPAD_AXIS_RIGHTY:
            return menu || pie ? -right[1] : 0.0f;
        default:
            return 0.0f;
    }
}

namespace
{
// The steering, -1 (right) .. 1 (left): the wheel in the hands as BeginFrame worked it out for this frame, else the left
// stick, which steers as a pad's does.
float Steering()
{
    if (sByWheel)
    {
        return sWheels;
    }
    const float x = sRig.mHand[0].mStick[0];
    return fabsf(x) > 0.2f ? (x > 0.0f ? -1.0f : 1.0f) * (fabsf(x) - 0.2f) / 0.8f : 0.0f;
}

// Less than this is no steering at all.
float SteerFrom()
{
    return sByWheel ? 0.002f : 0.03f;
}
} // namespace

namespace
{
// The weapon ATTACK fires in a vehicle.
int GunInUse()
{
    const Player* p = Local();
    return p ? p->mCurrWeaponIdx : -1;
}

bool Held(int control)
{
    const Controller& left = sRig.mHand[0];
    const Controller& right = sRig.mHand[1];
    // From above the right stick aims, from behind it turns the view: the weapons are on the grips there, and a push up or
    // down behind him is a weapon too, as it is from the eyes.
    const bool outside = sView != kViewEyes;
    const bool upDown = sView != kViewAbove && fabsf(right.mStick[1]) > 0.85f && fabsf(right.mStick[0]) < 0.35f && !PieOpen();
    const bool sideways = !outside && !(sInCar && sCabin.mGunRoom && sCabinAge <= 2) && fabsf(right.mStick[0]) > 0.7f && fabsf(right.mStick[1]) < 0.5f && !PieOpen();
    if (outside && !PieOpen() && (control == kPrevWeapon || control == kNextWeapon) && sGrip[control == kNextWeapon ? 1 : 0])
    {
        return true;
    }
    if (sInCar)
    {
        switch (control)
        {
            case kForward:
                return right.mInput.mTrigger > 0.06f && !sAtGun && !DrawsWith(1);
            case kBack:
                return left.mInput.mTrigger > 0.06f && !DrawsWith(0);
            case kLeft:
                return Steering() > SteerFrom();
            case kRight:
                return Steering() < -SteerFrom();
            case kAttack:
                return (right.mPrimary || sFire.On() || (sAtGun && right.mInput.mTrigger > 0.30f)) && (sLoaded || GunInUse() != weapon_type::tank_main_gun);
            case kHandbrakeJump:
                return right.mSecondary || sBrake;
            case kPrevWeapon:
                return upDown && right.mStick[1] < 0.0f;
            case kNextWeapon:
                return upDown && right.mStick[1] > 0.0f;
            case kHornTaunt:
                return right.mStickClick || sHorn;
            case kPrevStation:
                return sideways && right.mStick[0] < 0.0f;
            case kNextStation:
                return sRadioHeld || (sideways && right.mStick[0] > 0.0f);
            case kWheel:
                return left.mStickClick;
            default:
                return false;
        }
    }
    switch (control)
    {
        case kAttack:
            return sTrigger[1];
        case kPunch:
            return outside && right.mSecondary;
        case kHandbrakeJump:
            return right.mPrimary;
        case kPrevWeapon:
            return upDown && right.mStick[1] < 0.0f;
        case kNextWeapon:
            return upDown && right.mStick[1] > 0.0f;
        case kHornTaunt:
            return left.mStickClick && left.mStick[0] * left.mStick[0] + left.mStick[1] * left.mStick[1] < 0.09f; // standing
        case kSprint:
            return sSprint;
        case kWheel:
            return right.mStickClick;
        case kAim:
            return sTrigger[0] && !Pair(); // there it fires the left gun
        default:
            return false;
    }
}
} // namespace

bool Control(int control)
{
    if (!Running() || !sHaveRig || control < 0 || control >= kControls)
    {
        return false;
    }
    // A press begun in a menu, or the gas still held as he gets out, is not the game's: it waits for the next one.
    const bool held = Held(control);
    if (control == kAttack && !sInCar && HandThrows(WeaponInHand(Local())))
    {
        // The hand throws by itself (HoldThrown). The trigger still held as the last one is gone fires no other gun.
        sStale[control] = held;
        return Playing() && Pulsing(control);
    }
    sStale[control] = held && (sStale[control] || !Playing() || (control == kAttack && !sInCar && Holds(1)) || (control == kAim && sSmoke.mHand == 0));
    return Playing() && (Pulsing(control) || (held && !sStale[control]));
}

bool Drive(float* pForward, float* pBackward, float* pSteer)
{
    if (!Playing() || !sInCar)
    {
        return false;
    }
    const float forward = sAtGun || DrawsWith(1) ? 0.0f : sRig.mHand[1].mInput.mTrigger, back = DrawsWith(0) ? 0.0f : sRig.mHand[0].mInput.mTrigger;
    const float steer = fabsf(Steering());
    // The ORIGINAL handling needs three fifths of a stick's way to begin with (port_UpdatePad); not with the wheel (SteersFinely).
    const float least = PortDriving::Modern() || sByWheel ? 0.0f : 0.6f;
    *pForward = forward > 0.06f ? fminf((forward - 0.06f) / 0.90f, 1.0f) : 1.0f;
    *pBackward = back > 0.06f ? fminf((back - 0.06f) / 0.90f, 1.0f) : 1.0f;
    *pSteer = steer > SteerFrom() ? fminf(least + (1.0f - least) * steer, 1.0f) : 1.0f;
    return true;
}

bool SteersFinely(const Car* pCar)
{
    if (!sByWheel || !pCar || !Playing() || !sInCar || bStartNetworkGame || PortSaves::Replaying())
    {
        return false;
    }
    const Player* p = Local();
    return p && p->mPlayerPed && p->mPlayerPed->get_car() == pCar;
}

bool WheelDrives()
{
    return sWheelDrive && sInCar && Playing();
}

namespace
{
const int kQuarter = 71; // as Ang16::Fix16_To_Ang16 counts them
int sTurnLeft[3];
} // namespace

int WholeTurn(int of, int raw)
{
    const int all = raw + sTurnLeft[of];
    sTurnLeft[of] = all % kQuarter;
    return all / kQuarter;
}

float TurnLeft()
{
    return sByWheel && sInCar ? static_cast<float>(sTurnLeft[0]) / kQuarter : 0.0f;
}

void Rumble(float low, float high, int ms)
{
    // The road's own shake comes every step: one short buzz after another.
    static Uint64 sNext;
    const Uint64 now = SDL_GetTicks();
    const float strength = fmaxf(low, high * 0.8f);
    if (!Running() || strength < 0.03f || (ms <= 0 && now < sNext))
    {
        return;
    }
    sNext = now + 60;
    const float seconds = ms > 0 ? static_cast<float>(ms) * 0.001f : 0.07f;
    for (int hand = 0; hand < 2; hand++)
    {
        Buzz(hand, ms > 0 ? strength : strength * 0.6f, seconds);
    }
}

namespace
{
// The one gun: what the hand, the button and the keys asked, and where the game's own choice (the wheel, a pickup) goes.
unsigned int CarryStep(Player* p, unsigned int inputs)
{
    bool has[Carry::kTypes];
    for (int i = 0; i < Carry::kTypes; i++)
    {
        has[i] = !PortWeaponWheel::Cut(i) && p->mWeapons[i] && p->mWeapons[i]->HasAmmo();
    }
    const bool forced = p->mKfWeaponMode != 0;
    int want = sCarry.Step(p->mCurrWeaponIdx, has, forced);
    const bool next = (inputs & input_bit::NextWeapon) != 0, prev = (inputs & input_bit::PrevWeapon) != 0;
    if (!forced)
    {
        const bool was = sCarry.Drawn();
        const int before = sCarry.Weapon();
        if ((next && !sNextWas) || (prev && !sPrevWas))
        {
            sCarry.Next(next ? 1 : -1, has);
        }
        const int ask = sCarryAsk == kAskEither ? (was ? kAskStow : kAskDraw) : sCarryAsk;
        if (ask == kAskDraw && !was)
        {
            if (sCarry.Weapon() < 0)
            {
                sCarry.Next(1, has); // an empty holster: the first of what he has
            }
            sCarry.Draw();
        }
        else if (ask == kAskStow)
        {
            sCarry.Stow();
        }
        if (was != sCarry.Drawn() || before != sCarry.Weapon())
        {
            sSinceDraw = 0.0f;
            Buzz(1, 0.55f, 0.05f);
            sBlowSteps = 0;
            inputs &= ~input_bit::Attack;
            if (sDbg)
            {
                fprintf(stderr, "[vr] weapon %d %s\n", sCarry.Weapon(), sCarry.Drawn() ? "in the hand" : "in the holster");
            }
        }
        want = sCarry.Step(want, has, false);
        inputs &= ~(input_bit::PrevWeapon | input_bit::NextWeapon);
    }
    sNextWas = next;
    sPrevWas = prev;
    sCarryAsk = kAskNothing;
    if (want != p->mCurrWeaponIdx)
    {
        p->mCurrWeaponIdx = static_cast<s16>(want);
        inputs &= ~input_bit::Attack;
    }
    return inputs;
}
} // namespace

int Carried(int current)
{
    return Running() && OneGun() && !sInCar && current < 0 && sCarry.Weapon() >= 0 ? sCarry.Weapon() : current;
}

// The vehicle's gun in both hands: each shot of the cannon and the machine guns, the push of the water, a mine let go.
static void FeelCarGun(const Player* p, bool attack)
{
    static int sWeapon = -1, sAmmo;
    const int weapon = p->mCurrWeaponIdx;
    const Weapon* pWeapon = weapon >= weapon_type::car_bomb && weapon < static_cast<int>(GTA2_COUNTOF(p->mWeapons)) ? p->mWeapons[weapon] : nullptr;
    const int ammo = pWeapon ? pWeapon->mAmmo : 0;
    if (pWeapon && weapon == sWeapon)
    {
        const bool water = weapon == weapon_type::fire_truck_gun || weapon == weapon_type::fire_truck_flamethrower;
        const bool heavy = weapon == weapon_type::tank_main_gun;
        if (heavy && ammo < sAmmo)
        {
            GunWentOff();
        }
        if (ammo < sAmmo || (water && attack))
        {
            Buzz(0, heavy ? 1.0f : (water ? 0.2f : 0.5f), heavy ? 0.18f : 0.04f);
            Buzz(1, heavy ? 1.0f : (water ? 0.2f : 0.5f), heavy ? 0.18f : 0.04f);
        }
    }
    sWeapon = weapon;
    sAmmo = ammo;
}

bool ThrowFrom(const Ped* pPed, float at[3])
{
    const Player* p = Local();
    if (sThrowSteps <= 0 || !Running() || !p || pPed != p->mPlayerPed)
    {
        return false;
    }
    memcpy(at, sThrowAt, sizeof(sThrowAt));
    return true;
}

void ThrowAs(const Ped* pPed, Object* pThing)
{
    const Player* p = Local();
    if (sThrowSteps <= 0 || !Running() || !p || pPed != p->mPlayerPed || !pThing || !pThing->mObj3c)
    {
        return;
    }
    // Metres a second to cells a step; his own walk goes along.
    const float k = kCellsPerMetre / 30.0f;
    Fix16_Point way(Fix16(sThrowSpeed.x * k), Fix16(sThrowSpeed.y * k));
    if (pPed->mGameObject)
    {
        way.x += pPed->mGameObject->mVelocityVector.x;
        way.y += pPed->mGameObject->mVelocityVector.y;
    }
    pThing->mObj3c->mSpeed = Fix16(0);
    pThing->SetMovementVector(way);
    pThing->mObj3c->mZSpeed = Fix16(sThrowSpeed.z * k);
    pThing->mObj3c->mbAirborne = 1;
    Flight* pFlight = &sFlights[0];
    for (Flight& flight : sFlights)
    {
        pFlight = flight.mAge > pFlight->mAge || !flight.mpThing ? &flight : pFlight;
        if (!flight.mpThing)
        {
            break;
        }
    }
    *pFlight = Flight();
    pFlight->mpThing = pThing;
    pFlight->mpSprite = pThing->mSprite;
    pFlight->mModel = pThing->mModel;
    sThrowSteps = 0;
    sSinceThrow = 0.0f;
    sThrows++;
    Buzz(1, 0.7f, 0.06f);
}

// Each step before the game moves things: a stone's fall, and a grenade that comes down hops on.
static void Fly()
{
    // 9.8 metres a second each second, in cells a step each step; UpdatePhysics adds the game's own bit of fall (8 units).
    const int kFall = static_cast<int>(9.8f * kCellsPerMetre / 900.0f * 16384.0f);
    for (Flight& flight : sFlights)
    {
        Object* pThing = flight.mpThing;
        if (!pThing)
        {
            continue;
        }
        if (pThing->mSprite != flight.mpSprite || !flight.mpSprite || pThing->mModel != flight.mModel || !pThing->mObj3c || ++flight.mAge > 150)
        {
            flight = Flight();
            continue;
        }
        Object_3C& body = *pThing->mObj3c;
        const bool stopped = body.mSpeed.mValue == 0 && body.mZSpeed.mValue == 0 && !body.mbAirborne;
        if (stopped && flight.mModel == objects::grenade_obj_183 && flight.mFall.mValue < -330)
        {
            // The game stops dead what comes down no quicker than this; a grenade keeps some of its way.
            body.mSpeed.mValue = flight.mSpeed.mValue * 45 / 100;
            body.mZSpeed.mValue = -flight.mFall.mValue * 35 / 100;
            body.mbAirborne = 1;
        }
        if (body.mbAirborne)
        {
            body.mZAccel.mValue = -kFall + 8;
        }
        if (sDbg)
        {
            fprintf(stderr, "[vr] flight %d: %.2f %.2f z %.3f speed %.4f fall %.4f\n", flight.mAge, pThing->mSprite->mXy.x.ToFloat(),
                    pThing->mSprite->mXy.y.ToFloat(), pThing->mSprite->mZpos.ToFloat(), body.mSpeed.ToFloat(), body.mZSpeed.ToFloat());
        }
        flight.mSpeed = body.mSpeed;
        flight.mFall = body.mZSpeed;
    }
}

// The level's objects are gone: nothing thrown in the last one is followed into the next.
void NotePhone(int id, const float hook[3], bool ringing)
{
    int at = 0;
    while (at < sPhoneCount && sPhones[at].mId != id)
    {
        at++;
    }
    if (at >= static_cast<int>(sizeof(sPhones) / sizeof(sPhones[0])))
    {
        return;
    }
    sPhoneCount = at == sPhoneCount ? at + 1 : sPhoneCount;
    sPhones[at] = {id, {hook[0], hook[1], hook[2]}, ringing};
    if (sDbg && ringing != sPhoneRang[at])
    {
        sPhoneRang[at] = ringing;
        fprintf(stderr, "[vr] phone %d %s, its hook at %.2f %.2f z %.2f\n", id, ringing ? "rings" : "is still", hook[0], hook[1], hook[2]);
    }
}

bool ReceiverHeld(int id, float mouth[3])
{
    if (sCall.mHand < 0 || sCall.mId != id)
    {
        return false;
    }
    mouth[0] = sCall.mMouth.x;
    mouth[1] = sCall.mMouth.y;
    mouth[2] = sCall.mMouth.z;
    return true;
}

void DrawSmoke(float dt)
{
    if (!Running() || !sHaveRig || sView != kViewEyes)
    {
        return;
    }
    dt = fminf(dt, 0.1f);
    static int sNext;
    static float sWisp, sBreath;
    static Vec sHeadWas;
    static unsigned sSeed = 1;
    const auto any = [] {
        sSeed = sSeed * 1664525u + 1013904223u;
        return static_cast<float>(sSeed >> 16) / 32767.5f - 1.0f; // -1..1
    };
    const auto puff = [&](const Vec& at, const Vec& speed, float life, float from, float to, float thick, int picture) {
        Puff& p = sPuffs[sNext++ % 96];
        p.mPicture = picture;
        p.mAt = at;
        p.mSpeed = speed;
        p.mAge = 0.0f;
        p.mLife = life;
        p.mFrom = from;
        p.mTo = to;
        p.mThick = thick;
        p.mTurn = any() * 3.14f;
    };
    const auto emit = [](const Vec& at, float size, float r, float g, float b, float a, int texture, bool light, float turn) {
        PortParticles::Quad q = {};
        q.mX = at.x;
        q.mY = at.y;
        q.mZ = at.z;
        q.mWidth = q.mHeight = size;
        q.mAngle = turn;
        q.mColour[0] = r;
        q.mColour[1] = g;
        q.mColour[2] = b;
        q.mColour[3] = a;
        q.mTexture = static_cast<u8>(texture);
        q.mAdditive = light;
        PortParticles::Emit(q);
    };
    const Vec head = InLevel(sRig.mHead.mAt);
    // In a car the air goes along with him.
    const Vec along = sInCar ? Sub(head, sHeadWas) : Vec{0.0f, 0.0f, 0.0f};
    sHeadWas = head;
    const bool holds = sSmoke.mHand >= 0, glows = sStub.mModel >= 0 && sStub.mAge < 8.0f;
    sWisp += dt;
    if ((holds || glows) && sWisp > 0.07f)
    {
        sWisp = 0.0f;
        const Vec from = holds ? sSmoke.mLit : Add(sStub.mAt, Scale(sStub.mAhead, 0.0093f));
        puff(from, {any() * 0.006f, any() * 0.006f, 0.060f + any() * 0.012f}, 1.5f, 0.006f, 0.034f, 0.20f, 0);
    }
    if (sExhale > 0.0f)
    {
        sExhale -= dt;
        sBreath += dt;
        for (; sBreath > 0.03f; sBreath -= 0.03f)
        {
            const PortPass3D::Vec3 way = WayInLevel(Turn(sRig.mHead.mTurn, {any() * 0.28f, -0.22f + any() * 0.20f, -1.0f}));
            const Vec go = {way.mX, way.mY, way.mZ};
            puff(Add(InLevel(Mouth()), Scale(go, 0.022f)), Scale(go, 0.27f + any() * 0.12f), 1.9f + any() * 0.5f, 0.012f, 0.10f + any() * 0.03f, 0.20f,
                 0);
        }
    }
    for (Puff& p : sPuffs)
    {
        if (p.mLife <= 0.0f)
        {
            continue;
        }
        p.mAge += dt;
        if (p.mAge >= p.mLife)
        {
            p.mLife = 0.0f;
            continue;
        }
        // The air holds it back; warm, it climbs.
        p.mSpeed = Scale(p.mSpeed, expf(-dt * 1.6f));
        p.mSpeed.z += 0.035f * dt;
        p.mAt = Add(Add(p.mAt, along), Scale(p.mSpeed, dt));
        const float k = p.mAge / p.mLife;
        emit(p.mAt, p.mFrom + (p.mTo - p.mFrom) * sqrtf(k), 0.80f, 0.80f, 0.83f, p.mThick * fminf(k * 12.0f, 1.0f) * (1.0f - k), p.mPicture, false, p.mTurn + 0.5f * k);
    }
    if (holds || glows)
    {
        const float draw = holds ? fminf(sSmoke.mBreath * 4.0f, 1.0f) : 0.0f;
        const Vec at = holds ? sSmoke.mLit : Add(sStub.mAt, Scale(sStub.mAhead, 0.0093f));
        emit(at, 0.004f + 0.008f * draw, 1.0f, 0.36f, 0.08f, 0.35f + 0.55f * draw, 11, true, 0.0f);
    }
    if (holds && sSmoke.mAge < 0.7f)
    {
        // The lighter's flame.
        const float size = 0.011f * fminf((0.7f - sSmoke.mAge) * 5.0f, 1.0f);
        emit(Add(sSmoke.mLit, {0.0f, 0.0f, size * 0.35f}), size, 1.0f, 0.75f, 0.35f, 0.9f,
             1, true, 0.0f);
    }
}

bool AnswersByHand(const Ped* pPed)
{
    const Player* p = Local();
    return Running() && sHaveRig && !sAnswering && sView == kViewEyes && !IsNetworkGame() && !PortSaves::Replaying() && p && p->mPlayerPed == pPed &&
           (sRig.mHand[0].mOn || sRig.mHand[1].mOn);
}

void ResetLevel()
{
    sCall = Call();
    sSmoke = Cigarette();
    sStub = Falling();
    sExhale = 0.0f;
    for (Puff& p : sPuffs)
    {
        p.mLife = 0.0f;
    }
    sPhoneCount = 0;
    for (Flight& flight : sFlights)
    {
        flight = Flight();
    }
    sThrowing.Reset();
    sThrowSteps = 0;
    sThrowStow = false;
    sPinTrigger = sPinGrip = false;
    PortVRPeople::Reset();
}

bool OnlyKnocksDown(const Ped* pPed)
{
    const Player* p = Local();
    return Running() && p && pPed == p->mPlayerPed && !IsNetworkGame() && !PortSaves::Replaying();
}

bool TwoGuns(const Ped* pPed)
{
    const Player* p = Local();
    return sPairStep && p && pPed == p->mPlayerPed;
}

bool GunFires(int hand)
{
    PairGun& gun = sPair[hand];
    if (!sPairStep || gun.mDue <= 0 || gun.mWait > 0)
    {
        return false;
    }
    gun.mDue = 0;
    sFiring = hand;
    return true;
}

bool GunFired(int wait)
{
    PairGun& gun = sPair[sFiring];
    gun.mWait = wait + 1;
    gun.mKickSpeed = 1.87f * 6.2831853f * 4.6f;
    Buzz(sFiring, 0.7f, 0.05f);
    if (sDbg)
    {
        fprintf(stderr, "[vr] the %s pistol fires\n", sFiring ? "right" : "left");
    }
    if (sFlashCount == 4)
    {
        memmove(&sFlashes[0], &sFlashes[1], sizeof(sFlashes[0]) * 3);
        sFlashCount--;
    }
    sFlashes[sFlashCount].mHand = sFiring;
    sFlashes[sFlashCount++].mAt = SDL_GetTicks();
    sFiring = -1;
    sPairOdd = !sPairOdd;
    return !sPairOdd;
}

int FiringHand()
{
    return sFiring;
}

int TakeFlash()
{
    // One that was never drawn is not the next shot's.
    while (sFlashCount > 0)
    {
        const auto flash = sFlashes[0];
        memmove(&sFlashes[0], &sFlashes[1], sizeof(sFlashes[0]) * 3);
        sFlashCount--;
        if (SDL_GetTicks() - flash.mAt < 200)
        {
            return flash.mHand;
        }
    }
    return -1;
}

namespace
{
// The triggers of the pair, for this step: the attack is asked of the game while a gun has a shot to fire, and which gun
// it is the game asks back (port/patches/Weapon.cpp.patch).
unsigned int PairStep(const Player* p, unsigned int inputs, bool may, ReloadMode mode)
{
    // An attack from elsewhere (the keyboard) is the right gun's.
    const bool other = (inputs & input_bit::Attack) && !sTrigger[1];
    const bool ready = p->mWeapons[weapon_type::dual_pistol]->mReloadTimer == 0;
    inputs &= ~static_cast<unsigned int>(input_bit::Attack);
    bool click = false;
    for (int hand = 0; hand < 2; hand++)
    {
        PairGun& gun = sPair[hand];
        const bool pulled = (sTrigger[hand] && !gun.mStale && !PieOpen()) || gun.mTap || (hand == 1 && other);
        const bool begun = gun.mTap;
        gun.mTap = false;
        // The game's own timer runs from the last shot of either: at its end both may fire (the INSTANT RELOAD cheat ends
        // it at once).
        gun.mWait = ready || gun.mWait <= 0 ? 0 : gun.mWait - 1;
        const bool full = hand == 0 && (sMagazine.InHand() || sPulling);
        if (!may || full || sBarred[hand] || !sMagazine.CanFire(mode))
        {
            gun.mDue = 0;
            if (begun && may && !full)
            {
                Buzz(hand, 0.25f, 0.02f);
                click = click || !sMagazine.CanFire(mode);
            }
            continue;
        }
        gun.mDue = pulled ? 3 : gun.mDue - (gun.mDue > 0 && gun.mWait == 0 ? 1 : 0);
        if (gun.mDue > 0)
        {
            inputs |= input_bit::Attack;
        }
    }
    if (click && sMagazine.EjectEmpty(mode))
    {
        FallOut(sRig.mHand[1].mSpeed);
    }
    return inputs;
}
} // namespace

unsigned int InputWord(unsigned int inputs)
{
    sPairStep = false;
    sFiring = -1;
    Player* p = Local();
    Fly();
    if (p && OnlyKnocksDown(p->mPlayerPed))
    {
        PortVRPeople::Step(p->mPlayerPed, Playing() && sView == kViewEyes && !p->mPlayerPed->get_car() && !p->mDisableAllControls && !p->mWastedOrBusted);
    }
    if (!Playing() || !p || !p->mPlayerPed || PortSaves::Replaying() || !sRig.mHand[1].mOn)
    {
        sDraw = -2;
        sThrowSteps = 0;
        sThrowStow = false;
        sBlowSteps = sCarryAsk = 0;
        sGrab[0] = sGrab[1] = false;
        return inputs;
    }
    const float kStep = 1.0f / 30.0f;
    if (p->mPlayerPed->get_car())
    {
        sThrowSteps = 0;
        sThrowStow = false;
        FeelCarGun(p, (inputs & input_bit::Attack) != 0);
        return inputs;
    }
    const bool may = !IsNetworkGame() && !p->mDisableAllControls && !p->mWastedOrBusted;
    if (sPutAway)
    {
        // X, seen from outside: the gun goes away, and comes out again.
        sPutAway = false;
        const int now = p->mCurrWeaponIdx;
        if (may && !p->mKfWeaponMode && now >= 0)
        {
            sPutAwayWeapon = now;
            sDraw = -1;
        }
        else if (may && !p->mKfWeaponMode)
        {
            const auto has = [&](int i) { return i >= 0 && i <= weapon_type::dual_pistol && !PortWeaponWheel::Cut(i) && p->mWeapons[i] && p->mWeapons[i]->HasAmmo(); };
            int draw = has(sPutAwayWeapon) ? sPutAwayWeapon : -1;
            for (int i = 0; draw < 0 && i <= weapon_type::dual_pistol; i++)
            {
                draw = has(i) ? i : -1;
            }
            sDraw = draw >= 0 ? draw : -2;
        }
    }
    for (int hand = 0; hand < 2; hand++)
    {
        // What the hand closed on, as if he had walked over it: the game's own touch of the thing.
        Object* pThing = sGrab[hand] && may ? InReach(sGrabAt[hand]) : nullptr;
        sGrab[hand] = false;
        if (pThing && p->mPlayerPed->GetSprite())
        {
            if (sDbg)
            {
                fprintf(stderr, "[vr] the %s hand takes object %d\n", hand ? "right" : "left", static_cast<int>(pThing->mModel));
            }
            pThing->HandleImpact(p->mPlayerPed->GetSprite());
            Buzz(hand, 0.7f, 0.06f);
        }
    }
    if (sCall.mAnswer && may && p->mPlayerPed->GetSprite())
    {
        // The game's own touch of the phone, as if he had walked into it.
        sCall.mAnswer = false;
        for (Object* pObject = gObject_2C_Pool ? gObject_2C_Pool->GetFirstUsed() : nullptr; pObject; pObject = pObject->mpNext)
        {
            if (pObject->mId == sCall.mId && pObject->mSprite && pObject->mDefinition)
            {
                sAnswering = true;
                pObject->HandleImpact(p->mPlayerPed->GetSprite());
                sAnswering = false;
                if (sDbg)
                {
                    fprintf(stderr, "[vr] phone %d (object %d) answered: %d\n", sCall.mId, static_cast<int>(pObject->mModel), static_cast<int>(pObject->mTouchedResult));
                }
                break;
            }
        }
    }
    if (OneGun() && may)
    {
        inputs = CarryStep(p, inputs);
    }
    else
    {
        sCarryAsk = kAskNothing;
    }
    if (sDraw != -2)
    {
        // As the weapon wheel's own switch: at once, in a single player's game and not over a kill frenzy's weapon.
        if (may && !p->mKfWeaponMode && (sDraw < 0 || (p->mWeapons[sDraw] && p->mWeapons[sDraw]->HasAmmo())))
        {
            p->mCurrWeaponIdx = static_cast<s16>(sDraw);
            inputs &= ~(input_bit::PrevWeapon | input_bit::NextWeapon | input_bit::Attack);
        }
        sDraw = -2;
    }
    const int weapon = WeaponInHand(p);
    if (sThrowSteps > 0)
    {
        // The attack let go of with a charge is the game's throw (Weapon::ChuckThrowable). The charge is also what the
        // fuse has burnt, of 96: from here about two seconds are left of it, and none of it burns in the hand.
        if (may && HandThrows(weapon) && --sThrowSteps > 0)
        {
            p->mThrowCharge = 32;
            inputs &= ~input_bit::Attack;
        }
        else
        {
            sThrowSteps = 0;
            p->mThrowCharge = 0;
        }
    }
    else if (sThrowStow)
    {
        sThrowStow = false;
        PutAway();
    }
    const int rounds = weapon >= 0 ? RoundsLeft(p->mWeapons[weapon], weapon) : 0;
    const int before = sMagazine.Rounds();
    static int sBeforeWeapon = -1;
    // A frenzy's gun has no end of rounds and is not for reloading.
    const ReloadMode mode = p->mKfWeaponMode ? kReloadAuto : Reload();
    sMagazine.Update(weapon, rounds, mode, kStep);
    if (weapon == sBeforeWeapon && weapon >= 0 && sMagazine.Rounds() < before)
    {
        if (!Pair())
        {
            Buzz(1, IsLong(weapon) ? 0.85f : 0.7f, 0.05f);
        }
        if (sTwoHands || (weapon == weapon_type::dual_pistol && !Pair()))
        {
            Buzz(0, 0.5f, 0.05f);
        }
    }
    sBeforeWeapon = weapon;
    if (sBlowSteps > 0)
    {
        sBlowSteps--;
        if (IsBlow(weapon))
        {
            inputs |= input_bit::Attack;
        }
    }
    if (Pair())
    {
        sPairStep = true;
        sAttackWas = false;
        return PairStep(p, inputs, may, mode);
    }
    sPair[0].mDue = sPair[1].mDue = 0;
    sPair[0].mTap = sPair[1].mTap = false;
    const bool attack = (inputs & input_bit::Attack) != 0;
    if (attack && ((sBarred[1] && weapon >= 0) || !sMagazine.CanFire(mode)))
    {
        inputs &= ~input_bit::Attack;
        // The click of an empty gun: its magazine drops out. The flamethrower's tank does as its last flame goes out, the trigger
        // still held.
        if (!sAttackWas || weapon == weapon_type::flamethrower)
        {
            if (!sAttackWas || (sMagazine.In() && sMagazine.Rounds() <= 0))
            {
                Buzz(1, 0.25f, 0.02f);
            }
            if (sMagazine.EjectEmpty(mode))
            {
                FallOut(sRig.mHand[1].mSpeed);
            }
        }
    }
    sAttackWas = attack;
    return inputs;
}

GunState Gun()
{
    GunState gun;
    Player* p = Local();
    if (!p)
    {
        return gun;
    }
    if (LoadsByHand() && !sLoaded && GunInUse() == weapon_type::tank_main_gun && p->mWeapons[weapon_type::tank_main_gun])
    {
        gun.mHint = sShellHand >= 0 ? kHintBreech : kHintShell;
        return gun;
    }
    gun.mWeapon = WeaponInHand(p);
    gun.mDrawn = gun.mWeapon >= 0;
    if (!gun.mDrawn && OneGun() && !sInCar)
    {
        gun.mWeapon = sCarry.Weapon();
    }
    if (gun.mDrawn && HandThrows(gun.mWeapon))
    {
        gun.mHint = kHintThrow;
        gun.mLearnt = sThrows >= 2;
    }
    gun.mSize = MagazineSize(gun.mWeapon);
    gun.mCounts = gun.mDrawn && !p->mKfWeaponMode && Reload() != kReloadAuto && gun.mSize > 0;
    if (!gun.mCounts)
    {
        return gun;
    }
    gun.mIn = sMagazine.In();
    gun.mRounds = sMagazine.Rounds();
    gun.mBelt = sMagazine.Belt();
    gun.mHint = sMagazine.Changing() > 0.0f                        ? kHintWait
                : sMagazine.InHand()                               ? kHintInsert
                : Pair() && gun.mRounds <= 0 && gun.mBelt > 0 ? kHintBoth
                : !gun.mIn && Reload() == kReloadManual            ? kHintBelt
                : gun.mIn && gun.mRounds <= 0 && gun.mBelt > 0     ? kHintEject
                                                                   : kNoHint;
    return gun;
}

float WristLook(int hand)
{
    return sPanelLook[hand != 0];
}

bool ReadsWatch()
{
    return sReadsWatch && sPanelOpen[0] > 0.03f;
}

bool PiePointer(float out[2])
{
    out[0] = Axis(SDL_GAMEPAD_AXIS_RIGHTX);
    out[1] = Axis(SDL_GAMEPAD_AXIS_RIGHTY);
    const float reach = sqrtf(out[0] * out[0] + out[1] * out[1]);
    if (reach > 1.0f)
    {
        out[0] /= reach;
        out[1] /= reach;
    }
    return reach > 0.30f;
}

bool WristHud()
{
    return Running() && EyesReady() && sView == kViewEyes;
}
} // namespace PortVRPlay

#endif // REG2_VR
