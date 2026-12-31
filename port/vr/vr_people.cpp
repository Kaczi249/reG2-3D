// reG2-3D, PLAN-VR: the people in the street and the player's hands (see vr_people.hpp).
#include "vr_people.hpp"

#if defined(REG2_VR)

#include "Game.hpp"
#include "Ped.hpp"
#include "Player.hpp"
#include "char.hpp"
#include "enums.hpp"
#include "ped_physics.hpp"
#include "saves.hpp"
#include "settings.hpp"
#include "winmain.hpp"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

using PortVRPlay::Scene;

namespace PortVRPeople
{
namespace
{
const float kStepsASecond = 30.0f;
const float kGunReach = 2.4f;    // cells: ten metres
const float kStrikeReach = 0.09f; // from the body's middle; a hand is stopped at about 0.05
const int kYieldSteps = 10;      // how long a gun has to be held at him
const int kFearSteps = 24;       // and how long after it he still stands there

const bool sDbg = getenv("REG2_VR_DEBUG") != nullptr;

// Somebody the player has to do with. The game's bodies are used again for others: the number says whether it is still he.
struct Person
{
    Ped* mPed = nullptr;
    u32 mId = 0;
    // The logic's steps.
    int mAimed = 0;     // for how long the gun has been held at him
    int mFear = 0;      // his hands are up for so long yet; counted down once the gun is off him
    bool mYields = false;
    int mPushed = 0;    // steps the shove still lasts
    Ang16 mPushWay;
    int mHeed = 0;      // he looks at the player for so long
    // The pictures.
    float mGaze = 0.0f; // seconds the player has looked at him
    float mWaveIn = 0.0f, mWaves = 0.0f; // seconds till he waves back, and for how long
    float mRaise = 0.0f, mGreet = 0.0f, mClock = 0.0f; // the pose: both hands up, one hand waving
    float mBlow[3] = {}; // what knocked him down (cells a second)
    float mBlowAge = 100.0f;
    float mIdle = 0.0f; // seconds nothing has happened between the two
    bool mAimedNow = false, mPushedNow = false;
    float mPushDir[2] = {};
};
Person sPeople[16];

// Who the last blow meets, for the game's own punch.
Person* spStruck;
int sStrikeSteps; // it is the hand's blow for so long
bool sBehind;     // it comes from behind him

bool Same(const Person& person, const Ped* pPed)
{
    return pPed && person.mPed == pPed && person.mId == pPed->mId && pPed->IsActive();
}

Person* Known(const Ped* pPed)
{
    for (Person& person : sPeople)
    {
        if (Same(person, pPed))
        {
            return &person;
        }
    }
    return nullptr;
}

Person* Meet(Ped* pPed)
{
    if (!pPed)
    {
        return nullptr;
    }
    if (Person* pKnown = Known(pPed))
    {
        return pKnown;
    }
    Person* pFree = nullptr;
    for (Person& person : sPeople)
    {
        // Whoever the game has taken away, else the one nothing has happened to for the longest.
        const bool gone = !person.mPed || !Same(person, person.mPed);
        if (gone || (!person.mYields && &person != spStruck && person.mIdle > 0.5f && (!pFree || person.mIdle > pFree->mIdle)))
        {
            pFree = &person;
        }
        if (gone)
        {
            break;
        }
    }
    if (!pFree)
    {
        return nullptr;
    }
    spStruck = spStruck == pFree ? nullptr : spStruck;
    *pFree = Person();
    pFree->mPed = pPed;
    pFree->mId = pPed->mId;
    return pFree;
}

bool OnHisFeet(const Ped* pPed)
{
    const Char* pChar = pPed->mGameObject;
    return pChar && !pPed->mCar && pPed->mPedState1 != ped_state_1::dead_9 && pPed->mPedState1 != ped_state_1::immobilized_8 &&
           pChar->mCharState != Char_B4_state::Jumping_15;
}

// Whether he gives in to a gun: somebody in the street who would run from a shot, on his own way and with nothing else to do.
// The police, the gangs, who is of a mission and who follows the player do as the game has them do.
bool Yields(const Ped* pPed)
{
    return OnHisFeet(pPed) && pPed->mPedType == ped_type::dummy_3 && pPed->mThreatReaction == threat_reaction_enum::run_away_3 &&
           pPed->mObjective == objectives_enum::no_obj_0 && pPed->mInternalObjective == objectives_enum::no_obj_0 &&
           !pPed->mPedGroup && !pPed->mSelectedWeapon && !pPed->mpGang && !pPed->IsOnFire() &&
           (pPed->mPedState1 == ped_state_1::walking_0 || pPed->mPedState1 == ped_state_1::standing_still_7);
}

bool HeldUp(const Person& person)
{
    return person.mYields && OnHisFeet(person.mPed) && person.mPed->mInternalObjective == objectives_enum::wait_on_foot_26;
}

float Along(const float a[3], const float b[3])
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

// Whether a place is before him or beside him, not behind his back.
bool Sees(const Ped* pPed, const float place[3])
{
    const float facing = static_cast<float>(pPed->mGameObject->mRotation.rValue) * 6.28318531f / 1440.0f;
    const float dx = place[0] - pPed->mCam.x.ToFloat(), dy = place[1] - pPed->mCam.y.ToFloat();
    return dx * sinf(facing) + dy * cosf(facing) > -0.2f * hypotf(dx, dy);
}

// The level's angle of a way, as the game counts it.
Ang16 WayOf(float x, float y)
{
    Ang16 way;
    way.rValue = static_cast<s16>((static_cast<int>(lrintf(atan2f(x, y) * 1440.0f / 6.28318531f)) + 1440) % 1440);
    return way;
}
} // namespace

void Reset()
{
    for (Person& person : sPeople)
    {
        person = Person();
    }
    spStruck = nullptr;
    sStrikeSteps = 0;
}

void Look(const Scene& scene, const Frame& frame)
{
    for (Person& person : sPeople)
    {
        person.mAimedNow = person.mPushedNow = false;
    }
    if (scene.mBodyAt)
    {
        for (const Hand& hand : frame.mHand)
        {
            // Laid on somebody and pushed on: he goes the way of the hand, as far as that is level.
            const float press = sqrtf(hand.mPress[0] * hand.mPress[0] + hand.mPress[1] * hand.mPress[1]);
            if (!hand.mOn || !hand.mTouches || press < 0.010f)
            {
                continue;
            }
            Person* pPerson = Meet(scene.mBodyAt(hand.mAt, 0.030f));
            if (pPerson)
            {
                pPerson->mPushedNow = true;
                pPerson->mPushDir[0] = hand.mPress[0] / press;
                pPerson->mPushDir[1] = hand.mPress[1] / press;
            }
        }
    }
    if (scene.mBodyOnRay)
    {
        for (int hand = 0; hand < 2; hand++)
        {
            Person* pPerson = frame.mGun[hand] ? Meet(scene.mBodyOnRay(frame.mGunAt[hand], frame.mGunWay[hand], kGunReach, 0.065f)) : nullptr;
            if (pPerson)
            {
                pPerson->mAimedNow = true;
            }
        }
        Ped* pSeen = scene.mBodyOnRay(frame.mEye, frame.mLook, 1.5f, 0.09f);
        for (Person& person : sPeople)
        {
            person.mGaze = pSeen && Same(person, pSeen) ? person.mGaze + scene.mDt : 0.0f;
        }
        Meet(pSeen);
    }
    if ((frame.mHand[0].mWaves || frame.mHand[1].mWaves) && scene.mBodies)
    {
        // Everybody ahead of him within ten metres who can see it, one after the other.
        Ped* pAhead[8];
        const int count = scene.mBodies(frame.mEye, frame.mLook, 2.5f, pAhead, 8);
        for (int i = 0; i < count; i++)
        {
            Person* pPerson = OnHisFeet(pAhead[i]) && Sees(pAhead[i], frame.mEye) && !pAhead[i]->IsPanicking() && !pAhead[i]->IsAttacking() && !pAhead[i]->mSelectedWeapon ? Meet(pAhead[i]) : nullptr;
            if (pPerson && !pPerson->mYields && pPerson->mWaves <= 0.0f)
            {
                pPerson->mWaves = 1.9f;
                pPerson->mWaveIn = 0.25f + 0.12f * static_cast<float>(pPerson->mId % 5u);
                if (sDbg)
                {
                    fprintf(stderr, "[people] %u waves back\n", pPerson->mId);
                }
            }
        }
    }
    const float dt = scene.mDt;
    for (Person& person : sPeople)
    {
        if (!person.mPed)
        {
            continue;
        }
        if (!Same(person, person.mPed))
        {
            person = Person();
            continue;
        }
        const bool up = HeldUp(person);
        person.mRaise += ((up ? 1.0f : 0.0f) - person.mRaise) * (1.0f - expf(-dt / 0.13f));
        const bool busy = up || !OnHisFeet(person.mPed) || person.mPed->IsPanicking();
        if (person.mWaves > 0.0f)
        {
            person.mWaveIn -= dt;
            person.mWaves = busy || !Sees(person.mPed, frame.mEye) ? 0.0f : person.mWaves - (person.mWaveIn <= 0.0f ? dt : 0.0f);
        }
        const bool greets = person.mWaves > 0.0f && person.mWaveIn <= 0.0f;
        person.mGreet += ((greets ? 1.0f : 0.0f) - person.mGreet) * (1.0f - expf(-dt / 0.14f));
        person.mClock += dt;
        person.mBlowAge += dt;
        const bool still = !up && !greets && !person.mAimedNow && !person.mPushedNow && person.mGaze <= 0.0f && person.mPushed <= 0 && person.mHeed <= 0 &&
                           person.mBlowAge > 2.0f && person.mWaves <= 0.0f;
        person.mIdle = still ? person.mIdle + dt : 0.0f;
        if (person.mIdle > 1.5f)
        {
            spStruck = spStruck == &person ? nullptr : spStruck;
            person = Person();
        }
    }
}

void Strike(const Scene& scene, const float at[3], const float speed[3])
{
    const float size = sqrtf(Along(speed, speed));
    sStrikeSteps = 8;
    spStruck = nullptr;
    // Where the fist is and will be in the next eighth of a second.
    for (int i = 0; i < 6 && scene.mBodyAt && !spStruck; i++)
    {
        const float t = 0.025f * static_cast<float>(i);
        const float place[3] = {at[0] + speed[0] * t, at[1] + speed[1] * t, at[2] + speed[2] * t};
        spStruck = Meet(scene.mBodyAt(place, kStrikeReach - 0.040f));
    }
    if (!spStruck)
    {
        if (sDbg)
        {
            fprintf(stderr, "[people] a blow into the air\n");
        }
        return;
    }
    // He goes over the way he is struck: a third of the hand's speed, and level for the most part.
    const float k = size > 0.01f ? fminf(fmaxf(size * 0.75f, 0.45f), 1.25f) / size : 0.0f;
    spStruck->mBlow[0] = speed[0] * k;
    spStruck->mBlow[1] = speed[1] * k;
    spStruck->mBlow[2] = fmaxf(speed[2] * k, 0.0f) * 0.5f;
    spStruck->mBlowAge = 0.0f;
    const Char* pChar = spStruck->mPed->mGameObject;
    const float facing = pChar ? static_cast<float>(pChar->mRotation.rValue) * 6.28318531f / 1440.0f : 0.0f;
    sBehind = speed[0] * sinf(facing) + speed[1] * cosf(facing) > 0.25f * size;
    if (sDbg)
    {
        fprintf(stderr, "[people] a blow strikes %u from %s at %.1f\n", spStruck->mId, sBehind ? "behind" : "the front", size);
    }
}

void Step(Ped* pPlayer, bool may)
{
    sStrikeSteps -= sStrikeSteps > 0 ? 1 : 0;
    for (Person& person : sPeople)
    {
        if (!Same(person, person.mPed))
        {
            continue;
        }
        Ped* pPed = person.mPed;
        Char* pChar = pPed->mGameObject;
        person.mHeed -= person.mHeed > 0 ? 1 : 0;
        person.mAimed = may && person.mAimedNow ? person.mAimed + 1 : 0;
        // The gun.
        if (person.mYields)
        {
            person.mFear = person.mAimed > 0 ? kFearSteps : person.mFear - 1;
            if (!HeldUp(person))
            {
                person.mYields = false; // shot at, run over, called away: the game has him now
            }
            else if (person.mFear <= 0 || !may)
            {
                // The gun is off him: he runs, as from a shot.
                person.mYields = false;
                pPed->SetObjective2(objectives_enum::flee_char_on_foot_till_safe_2);
                pPed->SetInternalTargetPed(pPlayer);
                pPed->SetPanicking();
                pPed->SetVoiceEventIfNotOnFire(3);
                if (sDbg)
                {
                    fprintf(stderr, "[people] %u runs\n", person.mId);
                }
            }
            else
            {
                pPed->mInternalObjectiveTimer = kFearSteps * 2;
                // He turns to who has the gun.
                const Ang16 to = WayOf(pPlayer->mCam.x.ToFloat() - pPed->mCam.x.ToFloat(), pPlayer->mCam.y.ToFloat() - pPed->mCam.y.ToFloat());
                int turn = (to.rValue - pChar->mRotation.rValue + 1440 + 720) % 1440 - 720;
                turn = turn > 48 ? 48 : (turn < -48 ? -48 : turn);
                pChar->mRotation.rValue = static_cast<s16>((pChar->mRotation.rValue + turn + 1440) % 1440);
                pPed->mTargetFacingAngle = pChar->mRotation; // a man who stands still is turned to this by the game
            }
        }
        else if (person.mAimed > kYieldSteps && Yields(pPed))
        {
            person.mYields = true;
            person.mFear = kFearSteps;
            pPed->SetObjective2(objectives_enum::wait_on_foot_26, kFearSteps * 2);
            pPed->SetVoiceEventIfNotOnFire(3);
            if (sDbg)
            {
                fprintf(stderr, "[people] %u raises his hands\n", person.mId);
            }
        }
        // The hand on him: the shove a body gets from one that walks into it, for as long as the hand pushes.
        const bool pushed = may && person.mPushedNow && OnHisFeet(pPed) && !pPed->mPlayer && pPed->mOccupation != ped_ocupation_enum::stand_still_bloke;
        if (pushed)
        {
            if (person.mPushed <= 0)
            {
                pPed->TriggerVoiceEventRateLimited();
                if (sDbg)
                {
                    fprintf(stderr, "[people] %u is pushed\n", person.mId);
                }
            }
            person.mPushed = 4;
            person.mPushWay = WayOf(person.mPushDir[0], person.mPushDir[1]);
            person.mHeed = 60;
        }
        if (person.mPushed > 0)
        {
            person.mPushed--;
            if (OnHisFeet(pPed))
            {
                pChar->mRepulsionTimer = 2;
                pChar->mRepulsionRotation = person.mPushWay;
            }
        }
    }
}
} // namespace PortVRPeople

namespace PortVRPlay
{
Ped* Struck(const Ped* pBy, Ped* pNearest)
{
    if (!OnlyKnocksDown(pBy) || PortVRPeople::sStrikeSteps <= 0)
    {
        return pNearest;
    }
    const PortVRPeople::Person* pStruck = PortVRPeople::spStruck;
    return pStruck && PortVRPeople::Same(*pStruck, pStruck->mPed) && PortVRPeople::OnHisFeet(pStruck->mPed) ? pStruck->mPed : nullptr;
}

bool StruckFromBehind(const Ped* pPed)
{
    return PortVRPeople::sStrikeSteps > 0 && PortVRPeople::sBehind && PortVRPeople::spStruck && PortVRPeople::spStruck->mPed == pPed;
}

bool Regards(const Ped* pPed)
{
    const PortVRPeople::Person* pPerson = PortVRPeople::Known(pPed);
    const Player* pPlayer = gGame_0x40 ? gGame_0x40->mLocalPlayer : nullptr;
    return pPerson && pPlayer && OnlyKnocksDown(pPlayer->mPlayerPed) && (pPerson->mYields || pPerson->mGaze > 0.35f || pPerson->mHeed > 0 || pPerson->mGreet > 0.05f || pPerson->mWaves > 0.0f);
}

void PoseOf(const Ped* pPed, PortPedPhysics::Motion* pMotion)
{
    const PortVRPeople::Person* pPerson = PortVRPeople::Known(pPed);
    if (!pPerson)
    {
        return;
    }
    pMotion->mHandsUp = pPerson->mRaise > 0.01f ? pPerson->mRaise : 0.0f;
    pMotion->mWave = pPerson->mGreet > 0.01f ? pPerson->mGreet : 0.0f;
    pMotion->mWaveTurn = pMotion->mWave > 0.0f ? sinf(pPerson->mClock * 11.0f) : 0.0f;
    if (pPerson->mBlowAge < 0.8f)
    {
        memcpy(pMotion->mBlow, pPerson->mBlow, sizeof(pMotion->mBlow));
    }
}
} // namespace PortVRPlay

#endif // REG2_VR
