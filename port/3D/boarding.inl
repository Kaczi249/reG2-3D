// reG2-3D: the way into a car, out of it and out of somebody else's hands, one unbroken motion (included by frame3d.cpp).
//
// The game plays it in steps: a sprite frame for two to six ticks, each at a spot of its own beside the door
// (CarDoorAlignmentSolver), and a body that is gone with the last of them. The keys of those frames (ped_clips.hpp) stay what
// the body goes through, at the game's own pace. Here is what lies between them: the body goes from each spot to the next as its
// pose goes from key to key, slides over the sill onto the seat the rider then sits on (AddRider), and comes off that seat on
// the way out. Only a picture: nothing of it is written back to the game.

constexpr float kRiderScale = 0.95f;  // tools/models/pedclips.py RIDER, and SEAT below
constexpr float kSeatHeight = 0.14f;

// Where the car with these people stands (AddCar's own numbers) and its place in the renderer's list.
struct RiderCar
{
    const PortModels3D::Model* mModel;
    int mHost;
    float mX, mY, mZ, mScale, mAngle;
    float mTilt[2];
    float mFade;
    float mSteering; // its steering wheel's turn (CarSteering)
    float mTurn = 0.0f, mShift[2] = {0.0f, 0.0f}; // a room that turns with the turret: by how much, and where that puts its origin (TurnRoom)
};

// The last picture of a car: its doors, its height over its sprite, and how it leans.
struct BoardCar
{
    const void* mKey;
    int mLastFrame;
    int mIndex; // the model's number (PortModels3D::FindCar)
    RiderCar mCar;
    float mLift; // mCar.mZ over the car's sprite
    float mDoors[4];
    // A door somebody is on his way through stands open that far, whatever the game's own does: it shuts it on a man thrown out
    // before the thief is in, and opens it only as fast as the driver is already past it.
    float mWant[4];
    int mWantFrame;
    // Whoever is being pulled out of it, and where his chest was drawn.
    int mVictimFrame;
    float mVictim[3];
};
BoardCar sBoardCars[kKeptStates];

void NoteBoardCar(const Car* pCar, int model, const RiderCar& car, const float doors[4])
{
    BoardCar& note = KeptState(sBoardCars, pCar);
    note.mLastFrame = sFrameCounter;
    note.mIndex = model;
    note.mCar = car;
    note.mLift = car.mZ - SpriteZ(pCar->mCarSprite);
    memcpy(note.mDoors, doors, sizeof(note.mDoors));
}

// The car as it stands in this frame, with what the last picture of it said; null for one that was not drawn just now.
BoardCar* BoardCarNow(Car* pCar)
{
    if (!pCar || !pCar->mCarSprite)
    {
        return nullptr;
    }
    for (BoardCar& note : sBoardCars)
    {
        if (note.mKey == pCar && note.mLastFrame && sFrameCounter - note.mLastFrame <= 2 && note.mCar.mModel)
        {
            note.mCar.mX = ToF(pCar->mCarSprite->mXy.x);
            note.mCar.mY = ToF(pCar->mCarSprite->mXy.y);
            note.mCar.mZ = SpriteZ(pCar->mCarSprite) + note.mLift;
            note.mCar.mAngle = ToF(pCar->mCarSprite->mRotation.rValue) * kAng16ToRadians;
            return &note;
        }
    }
    return nullptr;
}

float WantedDoor(const Car* pCar, int door)
{
    for (const BoardCar& note : sBoardCars)
    {
        if (note.mKey == pCar && note.mLastFrame && note.mWantFrame && sFrameCounter - note.mWantFrame <= 2)
        {
            return note.mWant[door];
        }
    }
    return 0.0f;
}

void WantDoor(BoardCar* pNote, int door, float open)
{
    if (pNote->mWantFrame != sFrameCounter)
    {
        memset(pNote->mWant, 0, sizeof(pNote->mWant));
        pNote->mWantFrame = sFrameCounter;
    }
    pNote->mWant[door & 3] = fmaxf(pNote->mWant[door & 3], open);
}

// A place in a car's model (x to its left, y up, -z ahead) in the level, `drop` cells lower: the car's own turn and lean, as
// models.vert.glsl gives them to its metal.
void PlaceInCar(const RiderCar& car, const float at[3], float drop, float out[3])
{
    const float x = at[0] * car.mScale, y = -at[2] * car.mScale, z = at[1] * car.mScale - drop;
    const float ct = cosf(car.mTilt[0]), st = sinf(car.mTilt[0]), cr = cosf(car.mTilt[1]), sr = sinf(car.mTilt[1]);
    const float ty = y * ct - z * st, tz = y * st + z * ct;
    const float tx = x * cr + tz * sr, c = cosf(car.mAngle), s = sinf(car.mAngle);
    out[0] = car.mX + tx * c + ty * s;
    out[1] = car.mY - tx * s + ty * c;
    out[2] = car.mZ - x * sr + tz * cr;
}

// The driver's hands on the rim, a little above its middle on both sides. They go round with it as far as his arms reach;
// past that the rim runs on through them, as in a real turn of the wheel.
void GripWheel(const PortModels3D::Model& model, const std::array<float, 3>& seat, float scale, float steering,
               PortModels3DDraw::PedClipPlay* pClip);

// What a body does on its seat: its hands on the wheel or in its lap.
void SeatClip(const RiderCar& car, size_t seat, PortModels3DDraw::PedClipPlay* pClip)
{
    const std::array<float, 3>& at = car.mModel->mSeats[seat];
    pClip->mFrom = -1;
    pClip->mMix = 1.0f;
    if (seat != 0)
    {
        pClip->mClip = PedClips::kRide;
        pClip->mAt = 0.0f;
        return;
    }
    // The keys stand on a grid (pedclips.py): the wheel .088 and .145 over the cushion, .130 and .055 ahead of it. He
    // leans to the wheel sooner than the grid says, for his hands to go round with it (GripWheel).
    pClip->mClip = PedClips::kDriveNear;
    pClip->mFrom = PedClips::kDriveFar;
    pClip->mAt = pClip->mFromAt = Clamp01((car.mModel->mSteeringWheel[1] - at[1] - 0.088f) / 0.057f);
    pClip->mMix = Clamp01((0.080f - (at[2] - car.mModel->mSteeringWheel[2])) / 0.030f);
    GripWheel(*car.mModel, at, car.mScale, car.mSteering, pClip);
}

// A fare gets into the back; everybody else beside the driver first.
size_t FirstPassengerSeat(const Car* pCar, const PortModels3D::Model& model)
{
    const PedListNode* pNode = pCar->mPassengersList.mpFirstPed;
    const bool fare = pNode && pNode->mCharPed && pNode->mCharPed->get_occupation() == ped_ocupation_enum::taxi_customer_7;
    return fare && model.mSeats.size() >= 4 ? 3 : 1;
}

// Who sat where, and since when: a body that gets out starts from there, and one that got in is still settling.
struct SeatNote
{
    const void* mKey; // the Ped
    int mLastFrame;
    const Car* mCar;
    int mSeat;
    f64 mSince;   // PortInterp::DrawTime() as he began to climb in
    int mDoor;    // the one he came through
    bool mWalked; // on his feet, through a door that is high enough: nothing is left to do on the seat
};
SeatNote sSeatNotes[kKeptStates];

float BoardEase(float x)
{
    x = Clamp01(x);
    return x * x * (3.0f - 2.0f * x);
}

// The ticks the way in takes from the first frame beside the seat (four frames of two), and the ones after it in which the
// legs come in and the hands go to the wheel.
constexpr float kClimbTicks = 8.0f;
float SettlePose(float ticks) { return BoardEase((ticks - 4.0f) / 8.0f); }
float SettleHands(float ticks) { return BoardEase((ticks - 10.0f) / 6.0f); }
// The door shuts behind him, drawn to by the arm on its side.
float SettleDoor(float ticks) { return 1.0f - BoardEase((ticks - 6.5f) / 5.0f); }
float SettleArm(float ticks) { return BoardEase((ticks - 2.0f) / 3.0f) * (1.0f - BoardEase((ticks - 9.0f) / 3.0f)); }

struct BoardSpot
{
    float mAt[3];
    float mAngle;
};

// Where a body on a door is drawn.
struct BoardPose
{
    bool mOn = false;
    BoardSpot mSpot = {};
    float mSit = 0.0f; // 0 on the road .. 1 on the seat
    float mPose = 1.0f; // how much of the clip there is over his walk
    float mTilt[2] = {};
    bool mJump = false; // not from where the last frame left it
};

BoardSpot SpotAtDoor(Car* pCar, int door, int phase, float z, float angle)
{
    Fix16 x(0), y(0);
    Ang16 turn(0);
    turn.rValue = static_cast<s16>(-1);
    CarDoorAlignmentSolver(static_cast<u8>(phase), pCar, static_cast<u8>(door), x, y, turn);
    return {{ToF(x), ToF(y), z}, turn.rValue == -1 ? angle : ToF(turn.rValue) * kAng16ToRadians};
}

float WrapAngle(float a)
{
    while (a > 3.14159265f)
    {
        a -= 6.28318531f;
    }
    while (a <= -3.14159265f)
    {
        a += 6.28318531f;
    }
    return a;
}

// `turn` is the way round to go when the two look opposite ways (a right-hand door): past the car, not past the street.
BoardSpot BetweenSpots(const BoardSpot& a, const BoardSpot& b, float t, float turn)
{
    BoardSpot out;
    for (int i = 0; i < 3; i++)
    {
        out.mAt[i] = a.mAt[i] + (b.mAt[i] - a.mAt[i]) * t;
    }
    float way = WrapAngle(b.mAngle - a.mAngle);
    if (fabsf(way) > 2.6f && way * turn < 0.0f)
    {
        way += turn > 0.0f ? 6.28318531f : -6.28318531f;
    }
    out.mAngle = a.mAngle + way * t;
    return out;
}

// A hand on something in the level; the renderer reaches for it from the pose (ReachFor).
struct BoardReach
{
    float mAt[3] = {};
    float mWeight = 0.0f;
    bool mRight = false; // the right hand
};

void ReachDoor(const BoardCar& note, int door, bool rightHand, float weight, BoardReach* pReach)
{
    float handle[3];
    if (weight > 0.0f && PortModels3DDraw::DoorHandle(note.mIndex, door & 3, note.mDoors[door & 3], handle))
    {
        PlaceInCar(note.mCar, handle, 0.0f, pReach->mAt);
        pReach->mWeight = weight;
        pReach->mRight = rightHand;
    }
}

// The reach in the body's own space, for a body drawn at `at` (x, y, z, facing).
void SetReach(const BoardReach& reach, const float at[4], float scale, PortModels3DDraw::PedClipPlay* pClip)
{
    const float dx = reach.mAt[0] - at[0], dy = reach.mAt[1] - at[1], c = cosf(at[3]), s = sinf(at[3]);
    pClip->mReach = reach.mWeight;
    pClip->mReachRight = reach.mRight;
    pClip->mReachAt[0] = (dx * c - dy * s) / scale;
    pClip->mReachAt[1] = (reach.mAt[2] - at[2]) / scale;
    pClip->mReachAt[2] = -(dx * s + dy * c) / scale;
}

void NoteOwnBoarding(const Ped* pPed, const Car* pCar, const RiderCar* pSeats, bool in, float sit, float z)
{
    if (!gGame_0x40 || !gGame_0x40->mDrawPlayer || gGame_0x40->mDrawPlayer->GetCameraModePed() != pPed)
    {
        return;
    }
    sOwnBoarding.mFrame = sFrameCounter;
    sOwnBoarding.mCar = pCar;
    sOwnBoarding.mSit = sit;
    sOwnBoarding.mIn = in;
    sOwnBoarding.mAngle = ToF(pCar->mCarSprite->mRotation.rValue) * kAng16ToRadians;
    // The head goes down before the body goes in, and comes up after it is out: under the roof's edge.
    sOwnBoarding.mLow = BoardEase(sit * (in ? 2.0f : 1.6f));
    sOwnBoarding.mEye = 0.0f;
    if (pSeats && pSeats->mModel->mHasEye)
    {
        float eye[3];
        PlaceInCar(*pSeats, pSeats->mModel->mEye, 0.0f, eye);
        sOwnBoarding.mEye = eye[2] - z;
    }
}

// What is left of the way in once he is on the seat: the legs over the sill, the door shut, the hands to the wheel.
void Settle(BoardCar* pNote, const SeatNote& note, float ticks, PortModels3DDraw::PedClipPlay* pClip, BoardReach* pReach)
{
    if (note.mWalked)
    {
        return;
    }
    if (SettlePose(ticks) < 1.0f)
    {
        pClip->mOver = PedClips::kEnterSeat;
        pClip->mOverAt = 3.0f;
        pClip->mOverMirror = (note.mDoor & 1) != 0;
        pClip->mOverMix = 1.0f - SettlePose(ticks);
    }
    pClip->mHoldMix = SettleHands(ticks);
    if (pNote && ticks < 14.0f)
    {
        WantDoor(pNote, note.mDoor, SettleDoor(ticks));
        ReachDoor(*pNote, note.mDoor, (note.mDoor & 1) != 0, SettleArm(ticks), pReach);
    }
}

// Up over the side of what has no door (a tank) and down through its roof: the height over the straight way to the seat, by
// how far he is on it.
float OverTheTop(const RiderCar& car, const float onSeat[3], float sit)
{
    float top = 0.0f;
    for (const PortModels3D::Mesh& mesh : car.mModel->mMeshes)
    {
        top = fmaxf(top, mesh.mMax[1]);
    }
    const float rise = fmaxf(car.mZ + top * car.mScale - onSeat[2], 0.0f);
    return rise * BoardEase(sit * 2.5f) * (1.0f - BoardEase((sit - 0.65f) / 0.35f));
}

// A bus: its door is as high as a man, and the game walks him in and out by the plain walk frames, two ticks each on the way
// in and one on the way out. He goes on from the last spot of them to the seat. Its driver is thrown out as any other is.
bool BoardOnFoot(Char* pChar, Car* pCar, BoardCar* pNote, const RiderCar* pSeats, size_t seat, const BoardSpot& onSeat, float tick,
                 float z, float own, int lastState, int lastFrame, PortModels3DDraw::PedClipPlay* pPlay, BoardPose* pOut, BoardReach* pReach)
{
    Ped* pPed = pChar->mpPed;
    const int door = static_cast<int>(pPed->get_target_car_door()), frame = static_cast<int>(pChar->mAnimationFrame);
    const int state = static_cast<int>(pChar->mAnimationState);
    const auto spot = [&](int phase)
    {
        BoardSpot at = SpotAtDoor(pCar, door, phase, z, own);
        at.mAngle = own;
        return at;
    };
    pOut->mJump = lastState >= 0 && (lastState != state || (frame != lastFrame && frame != lastFrame + 1));
    pOut->mPose = 0.0f;
    pPlay->mClip = PedClips::kEnterDoor;
    pPlay->mAt = 0.0f;
    const bool out = state == Char_Anim_state::Exiting_Car_7;
    if (!out && frame >= 9)
    {
        // Beside the door and turned as at a car's: to the front, or to the back on the right-hand side.
        const float c = cosf(pNote ? pNote->mCar.mAngle : own), s = sinf(pNote ? pNote->mCar.mAngle : own);
        pOut->mSpot = spot(9);
        const bool left = pNote && (pOut->mSpot.mAt[0] - pNote->mCar.mX) * c - (pOut->mSpot.mAt[1] - pNote->mCar.mY) * s > 0.0f;
        const float at = static_cast<float>(frame - 9) + (frame > 9 ? Clamp01(tick / 3.0f) : Clamp01((tick - 1.0f) / 2.0f));
        if (pNote)
        {
            const float side = left ? 0.04f : -0.04f, back = -0.12f;
            pOut->mSpot.mAt[0] += side * c + back * s;
            pOut->mSpot.mAt[1] += -side * s + back * c;
            pOut->mSpot.mAngle = pNote->mCar.mAngle + (left ? 0.0f : 3.14159265f);
            WantDoor(pNote, door, 1.0f);
            if (sFrameCounter - pNote->mVictimFrame <= 2)
            {
                memcpy(pReach->mAt, pNote->mVictim, sizeof(pReach->mAt));
                pReach->mWeight = BoardEase(at / 0.6f) * (1.0f - BoardEase((at - 2.7f) / 0.8f));
            }
        }
        pPlay->mClip = PedClips::kCarjack;
        pPlay->mAt = fminf(at, 3.0f);
        pOut->mPose = 1.0f;
        NoteOwnBoarding(pPed, pCar, pSeats, true, 0.0f, z);
        return true;
    }
    if (!out && !pPed->get_enter_car_as_passenger() && pCar->mDriver && !pCar->mDriver->mGameObject)
    {
        pOut->mSpot = spot(7); // the driver first
        NoteOwnBoarding(pPed, pCar, pSeats, true, 0.0f, z);
        return true;
    }
    const float ticks = out ? static_cast<float>(frame) + (frame < 8 ? fminf(tick, 1.0f) : 0.0f)
                            : static_cast<float>(frame) * 2.0f + (frame < 8 ? fminf(tick, 2.0f) : 0.0f);
    const float way = fminf(out ? ticks : ticks * 0.5f, 7.0f);
    const int step = way >= 7.0f ? 6 : static_cast<int>(way);
    pOut->mSpot = BetweenSpots(spot(out ? step : 7 - step), spot(out ? step + 1 : 6 - step), way - static_cast<float>(step), 1.0f);
    if (pSeats)
    {
        pOut->mSit = out ? 1.0f - BoardEase(ticks / 7.0f) : BoardEase((ticks - 5.0f) / 11.0f);
        pOut->mSpot = BetweenSpots(pOut->mSpot, onSeat, pOut->mSit, 1.0f);
        SeatClip(*pSeats, seat, pPlay);
        // He sits down over the last of the way, and is on his feet at once.
        pOut->mPose = BoardEase((pOut->mSit - 0.35f) / 0.65f);
        pPlay->mHoldMix = BoardEase((pOut->mPose - 0.6f) / 0.4f);
        if (!out)
        {
            SeatNote& note = KeptState(sSeatNotes, pPed);
            note.mLastFrame = sFrameCounter;
            note.mCar = pCar;
            note.mSeat = static_cast<int>(seat);
            note.mSince = PortInterp::DrawTime() - static_cast<f64>(ticks);
            note.mDoor = door;
            note.mWalked = true;
        }
        pOut->mTilt[0] = pSeats->mTilt[0] * pOut->mSit;
        pOut->mTilt[1] = pSeats->mTilt[1] * pOut->mSit;
    }
    if (pNote)
    {
        WantDoor(pNote, door, out ? BoardEase((ticks + 1.0f) / 3.0f) : BoardEase((ticks + 1.0f) / 5.0f));
    }
    NoteOwnBoarding(pPed, pCar, pSeats, !out, pOut->mSit, z);
    return true;
}

void SitDown(Sprite* p, const Ped* pPed, BoardCar* pNote, SeatNote& note, PortModels3DDraw::PedClipPlay* pPlay, BoardPose* pOut, BoardReach* pReach)
{
    const RiderCar& car = pNote->mCar;
    pPlay->mOver = -1;
    pPlay->mMirror = pPlay->mHold = false;
    SeatClip(car, static_cast<size_t>(note.mSeat), pPlay);
    Settle(pNote, note, static_cast<float>(PortInterp::DrawTime() - note.mSince), pPlay, pReach);
    PlaceInCar(car, car.mModel->mSeats[static_cast<size_t>(note.mSeat)].data(), kSeatHeight * kRiderScale, pOut->mSpot.mAt);
    pOut->mSpot.mAngle = car.mAngle;
    pOut->mOn = true;
    pOut->mSit = 1.0f;
    pOut->mTilt[0] = car.mTilt[0];
    pOut->mTilt[1] = car.mTilt[1];
    note.mLastFrame = sFrameCounter;
    NoteOwnBoarding(pPed, note.mCar, &car, true, 1.0f, SpriteZ(p));
}

// The clip, the place in it and the spot for a body that gets in, out, or is thrown out; false for any other.
bool BoardUpdate(Sprite* p, Char* pChar, int lastState, int lastFrame, PortModels3DDraw::PedClipPlay* pPlay, BoardPose* pOut,
                 BoardReach* pReach)
{
    const int state = static_cast<int>(pChar->mAnimationState);
    const bool in = state == Char_Anim_state::Entering_Car_6 || state == Char_Anim_state::Carjacking_9;
    // The game takes the driver off the wheel a tick before he is seen being pulled: he still sits for that one.
    const bool seized = pChar->mPedState2 == ped_state_2::ped2_at_car_door_17 && pChar->mTargetCar && pChar->mpPed && !pChar->mpPed->get_car() &&
                        (state == Char_Anim_state::Walking_0 || state == Char_Anim_state::Standing_2 || state == Char_Anim_state::Initial_18);
    const bool out = state == Char_Anim_state::Exiting_Car_7, pulled = seized || state == Char_Anim_state::Getting_pulled_out_of_car_8;
    Car* pCar = pChar->mTargetCar;
    Ped* pPed = pChar->mpPed;
    if (!in && !out && !pulled && pPed && pPed->get_car())
    {
        // In, and for a few ticks still with the body he had in the street, in the middle of the car: he sits where he sat down.
        for (const SeatNote& note : sSeatNotes)
        {
            BoardCar* pHis = note.mKey == pPed && note.mCar == pPed->get_car() && sFrameCounter - note.mLastFrame <= 2 ? BoardCarNow(pPed->get_car()) : nullptr;
            if (pHis && static_cast<size_t>(note.mSeat) < pHis->mCar.mModel->mSeats.size())
            {
                SitDown(p, pPed, pHis, const_cast<SeatNote&>(note), pPlay, pOut, pReach);
                return true;
            }
        }
        return false;
    }
    if (!(in || out || pulled) || !pCar || !pCar->mCarSprite || !pPed)
    {
        return false;
    }
    PortModels3DDraw::PedClipPlay& play = *pPlay;
    const int door = static_cast<int>(pPed->get_target_car_door());
    const bool right = (door & 1) != 0;
    const int frame = static_cast<int>(pChar->mAnimationFrame);
    const f64 now = PortInterp::DrawTime();
    const float tick = static_cast<float>(static_cast<int>(pChar->mFrameTimer)) + static_cast<float>(now - floor(now));
    const float z = SpriteZ(p), own = ToF(p->mRotation.rValue) * kAng16ToRadians;
    const auto spot = [&](int phase) { return SpotAtDoor(pCar, door, phase, z, own); };
    const auto part = [tick](int limit) { return Clamp01(tick / static_cast<float>(limit + 1)); };

    // The seat he goes to or comes from.
    BoardCar* pNote = BoardCarNow(pCar);
    const RiderCar* pSeats = pNote && !pNote->mCar.mModel->mSeats.empty() ? &pNote->mCar : nullptr;
    size_t seat = 0;
    if (pSeats && in && pPed->get_enter_car_as_passenger())
    {
        seat = FirstPassengerSeat(pCar, *pSeats->mModel);
        for (const PedListNode* pNode = pCar->mPassengersList.mpFirstPed; pNode; pNode = pNode->mpNext)
        {
            seat += pNode->mCharPed && pNode->mCharPed != pPed && !pNode->mCharPed->mGameObject ? 1 : 0;
        }
    }
    else if (out)
    {
        for (const SeatNote& note : sSeatNotes)
        {
            if (note.mKey == pPed && note.mCar == pCar && sFrameCounter - note.mLastFrame < 600)
            {
                seat = static_cast<size_t>(note.mSeat);
            }
        }
    }
    if (pSeats && seat >= pSeats->mModel->mSeats.size())
    {
        pSeats = nullptr; // more people than seats
    }
    BoardSpot onSeat = {};
    if (pSeats)
    {
        PlaceInCar(*pSeats, pSeats->mModel->mSeats[seat].data(), kSeatHeight * kRiderScale, onSeat.mAt);
        onSeat.mAngle = pSeats->mAngle;
    }

    play.mOver = play.mFrom = -1;
    play.mMix = 1.0f;
    play.mMirror = play.mOverMirror = false;
    play.mHold = false;
    pOut->mOn = true;
    pOut->mSit = 0.0f;
    if (pChar->mFlagsBf.bDoorOffsetLarge && !pulled)
    {
        return BoardOnFoot(pChar, pCar, pNote, pSeats, seat, onSeat, tick, z, own, lastState, lastFrame, pPlay, pOut, pReach);
    }
    const bool shut = pNote && !PortModels3DDraw::HasDoor(pNote->mIndex, door & 3); // nothing to open
    // The frames follow one another; a door that stood open already leaves out the first four (Char::UpdateAnimState).
    pOut->mJump = lastState == state && frame != lastFrame && frame != lastFrame + 1 && !(frame == 9 && lastFrame >= 3) &&
                  !(frame == 4 && lastFrame == 12);

    if (in && frame < 9)
    {
        // Somebody sits at the wheel: he is thrown out first. The game shows the first frame of climbing in for a tick before.
        const bool jack = state == Char_Anim_state::Carjacking_9 ||
                          (!pPed->get_enter_car_as_passenger() && pCar->mDriver && !pCar->mDriver->mGameObject);
        if (frame < 3)
        {
            play.mClip = PedClips::kEnterDoor;
            play.mAt = static_cast<float>(frame) + part(frame ? 3 : 5);
            // He steps back as the door comes at him and not before: his hand has it by the fifth tick.
            const float ticks = (frame ? 2.0f + 4.0f * static_cast<float>(frame) : 0.0f) + fminf(tick, frame ? 4.0f : 6.0f);
            const float way = 3.0f * BoardEase((ticks - 5.0f) / 10.0f);
            const int back = way < 1.0f ? 0 : (way < 2.0f ? 1 : 2);
            pOut->mSpot = BetweenSpots(spot(back), spot(back + 1), way - static_cast<float>(back), right ? -1.0f : 1.0f);
        }
        else if (frame == 3 || (jack && frame == 4))
        {
            const float t = frame == 3 ? BoardEase(part(3)) : 1.0f;
            play.mClip = PedClips::kEnterDoor;
            play.mAt = 3.0f;
            play.mOver = jack ? PedClips::kCarjack : PedClips::kEnterSeat;
            play.mOverAt = 0.0f;
            play.mOverMix = t;
            play.mOverMirror = !jack && right;
            pOut->mSpot = BetweenSpots(spot(3), spot(jack ? 9 : 4), t, right ? -1.0f : 1.0f);
        }
        else
        {
            const float ticks = static_cast<float>(frame - 4) * 2.0f + (frame < 8 ? fminf(tick, 2.0f) : tick);
            const int step = frame < 8 ? frame : 8;
            pOut->mSpot = BetweenSpots(spot(step), spot(step < 8 ? step + 1 : 8), frame < 8 ? part(1) : 1.0f, 1.0f);
            play.mClip = PedClips::kEnterSeat;
            play.mAt = fminf(ticks * 0.5f, 3.0f);
            play.mMirror = right;
            if (pSeats)
            {
                pOut->mSit = BoardEase(ticks / kClimbTicks);
                pOut->mSpot = BetweenSpots(pOut->mSpot, onSeat, pOut->mSit, 1.0f);
                play.mOver = PedClips::kEnterSeat;
                play.mOverAt = play.mAt;
                play.mOverMirror = right;
                play.mMirror = false;
                play.mOverMix = 1.0f - SettlePose(ticks);
                SeatClip(*pSeats, seat, &play);
                play.mHoldMix = 0.0f;
                WantDoor(pNote, door, SettleDoor(ticks));
                ReachDoor(*pNote, door, right, SettleArm(ticks), pReach);
                SeatNote& note = KeptState(sSeatNotes, pPed);
                note.mLastFrame = sFrameCounter;
                note.mCar = pCar;
                note.mSeat = static_cast<int>(seat);
                note.mSince = now - static_cast<f64>(ticks);
                note.mDoor = door;
                note.mWalked = false;
            }
        }
    }
    else if (in)
    {
        // The left hand goes in for him and swings him out behind.
        const int step = frame - 9 > 3 ? 3 : frame - 9;
        const float t = step ? part(2) : Clamp01((tick - 1.0f) / 2.0f); // its first tick is spent on the frame before
        play.mClip = PedClips::kCarjack;
        play.mAt = static_cast<float>(step) + t;
        pOut->mSpot = spot(step + 9);
        const bool climbs = state == Char_Anim_state::Entering_Car_6;
        if (pNote)
        {
            WantDoor(pNote, door, 1.0f);
        }
        if (step < 3)
        {
            pOut->mSpot = BetweenSpots(pOut->mSpot, spot(step + 10), t, 1.0f);
        }
        else if (climbs)
        {
            play.mOver = PedClips::kEnterSeat;
            play.mOverAt = 0.0f;
            play.mOverMirror = right;
            play.mOverMix = BoardEase(t);
            pOut->mSpot = BetweenSpots(pOut->mSpot, spot(4), BoardEase(t), right ? -1.0f : 1.0f);
        }
        const float at = static_cast<float>(step) + t;
        if (pNote && sFrameCounter - pNote->mVictimFrame <= 2)
        {
            memcpy(pReach->mAt, pNote->mVictim, sizeof(pReach->mAt));
        }
        else if (pSeats)
        {
            memcpy(pReach->mAt, onSeat.mAt, sizeof(pReach->mAt));
            pReach->mAt[2] += 0.27f;
        }
        pReach->mWeight = pSeats || (pNote && sFrameCounter - pNote->mVictimFrame <= 2)
                              ? BoardEase(at / 0.6f) * (1.0f - BoardEase((at - 2.7f) / 0.8f)) : 0.0f;
    }
    else if (out)
    {
        static const int kPhase[9] = {7, 6, 5, 4, 0, 1, 2, 3, 3};
        const int step = frame < 8 ? frame : 8;
        const float t = step < 8 ? part(step < 4 ? 3 : 1) : 1.0f;
        play.mClip = PedClips::kExit;
        play.mAt = fminf(static_cast<float>(step) + t, 7.0f);
        play.mMirror = right && step < 4;
        pOut->mSpot = BetweenSpots(spot(kPhase[step]), spot(kPhase[step < 8 ? step + 1 : 8]), step == 3 ? BoardEase(t) : t, right ? 1.0f : -1.0f);
        if (step == 3)
        {
            play.mAt = 3.0f;
            play.mOver = PedClips::kExit;
            play.mOverAt = 4.0f;
            play.mOverMix = BoardEase(t);
        }
        else if (step < 3 && pSeats)
        {
            const float ticks = static_cast<float>(step) * 4.0f + fminf(tick, 4.0f);
            pOut->mSit = 1.0f - BoardEase((ticks - 4.0f) / 9.0f);
            pOut->mSpot = BetweenSpots(pOut->mSpot, onSeat, pOut->mSit, 1.0f);
            play.mOver = PedClips::kExit;
            play.mOverAt = play.mAt;
            play.mOverMirror = right;
            // The door first, then the leg on its side: the arm of the frame 36 is out where the door still is.
            play.mOverMix = BoardEase((ticks - 3.0f) / 6.0f);
            WantDoor(pNote, door, BoardEase((ticks - 1.0f) / 7.0f));
            ReachDoor(*pNote, door, right, BoardEase(ticks / 3.0f) * (1.0f - BoardEase((ticks - 8.0f) / 4.0f)), pReach);
            play.mMirror = false;
            SeatClip(*pSeats, seat, &play);
            play.mHoldMix = 1.0f - BoardEase(ticks / 3.0f);
        }
    }
    else
    {
        // Off the seat by one arm, over the sill and onto his back: three frames of three ticks, all of them the picture 36.
        static const int kPhase[4] = {4, 2, 99, 99};
        const int step = seized ? 0 : (frame < 3 ? frame : 3);
        const float t = step < 3 && !seized ? part(2) : 0.0f;
        const float ticks = static_cast<float>(step) * 3.0f + t * 3.0f;
        play.mClip = PedClips::kPulled;
        play.mAt = static_cast<float>(step) + t;
        play.mMirror = right;
        pOut->mSpot = BetweenSpots(spot(kPhase[step]), spot(kPhase[step < 3 ? step + 1 : 3]), t, 1.0f);
        if (pSeats)
        {
            pOut->mSit = 1.0f - BoardEase(ticks / 5.0f);
            pOut->mSpot = BetweenSpots(pOut->mSpot, onSeat, pOut->mSit, 1.0f);
            if (ticks < 3.0f)
            {
                play.mOver = PedClips::kPulled;
                play.mOverAt = play.mAt;
                play.mOverMirror = right;
                play.mOverMix = BoardEase(ticks / 3.0f);
                play.mMirror = false;
                SeatClip(*pSeats, 0, &play);
                play.mHold = false;
            }
        }
        if (pNote)
        {
            // The arm he is pulled by is the one on the door's side.
            const float c = cosf(pOut->mSpot.mAngle), s = sinf(pOut->mSpot.mAngle), side = right ? -0.055f : 0.055f;
            pNote->mVictimFrame = sFrameCounter;
            pNote->mVictim[0] = pOut->mSpot.mAt[0] + side * c;
            pNote->mVictim[1] = pOut->mSpot.mAt[1] - side * s;
            pNote->mVictim[2] = pOut->mSpot.mAt[2] + 0.25f;
        }
    }
    if (pSeats)
    {
        pOut->mTilt[0] = pSeats->mTilt[0] * pOut->mSit;
        pOut->mTilt[1] = pSeats->mTilt[1] * pOut->mSit;
        if (shut)
        {
            // Up beside it first, and only then in over the top.
            const float sit = pOut->mSit;
            pOut->mSpot.mAt[2] += OverTheTop(*pSeats, onSeat.mAt, sit);
            if (in && frame < 4)
            {
                play.mAt = 0.0f; // no handle: he only turns to it
                play.mOver = -1;
            }
            else if ((in && frame < 9) || (out && frame < 4))
            {
                // A leap up and one down, in at the top on straight legs.
                play.mOver = PedClips::kJump;
                play.mOverAt = in ? 1.0f + 2.0f * sit : 3.0f - 2.0f * sit;
                play.mOverMirror = false;
                play.mOverMix = 1.0f - BoardEase((sit - 0.7f) / 0.3f);
                pReach->mWeight = 0.0f;
            }
        }
    }
    // The left hand opens the door, and shuts it.
    if (pNote && in && frame < 5)
    {
        // The door comes with the hand that is on it: the game's own opens on its own clock, after he has stepped away.
        const float ticks = (frame ? 2.0f + 4.0f * static_cast<float>(frame) : 0.0f) + fminf(tick, frame ? 4.0f : 6.0f);
        if (!pOut->mJump)
        {
            WantDoor(pNote, door, BoardEase((ticks - 5.0f) / 9.0f));
        }
        const float way = static_cast<float>(frame) + part(frame ? 3 : 5);
        ReachDoor(*pNote, door, false, frame < 4 ? BoardEase((way - 0.15f) / 0.5f) * (1.0f - BoardEase((way - 2.9f) / 0.9f)) : 0.0f, pReach);
    }
    else if (pNote && out && frame >= 4)
    {
        ReachDoor(*pNote, door, false, BoardEase((static_cast<float>(frame) + part(1) - 5.0f) / 1.5f), pReach);
    }
    NoteOwnBoarding(pPed, pCar, pSeats, in, pOut->mSit, z);
    return true;
}

// What is left of a jump between the game's own spot and the one a body was last drawn at, as he begins and as he is done.
struct BoardGlide
{
    bool mBoarding;
    int mState, mFrame;
    float mWas[4]; // where he was drawn last, and his facing
    float mOff[4];
    float mEase; // 1 at the jump .. 0
    bool mSkipped; // a door that stood open: from the first pose of the door straight to the seat's

    // The body's place this frame (x, y, z, facing), eased in place.
    void Move(float at[4], bool boarding, bool jump, bool fresh, float dt)
    {
        if (!fresh && (boarding != mBoarding || jump))
        {
            mEase = 1.0f;
            for (int i = 0; i < 4; i++)
            {
                mOff[i] = mWas[i] - at[i];
            }
            mOff[3] = WrapAngle(mOff[3]);
            if (mOff[0] * mOff[0] + mOff[1] * mOff[1] > 0.25f || fabsf(mOff[2]) > 0.5f)
            {
                mOff[0] = mOff[1] = mOff[2] = 0.0f; // put down somewhere else
            }
        }
        mBoarding = boarding;
        mEase = fresh ? 0.0f : mEase * expf(-dt / 0.07f);
        mEase = mEase < 0.004f ? 0.0f : mEase;
        for (int i = 0; i < 4; i++)
        {
            at[i] += mOff[i] * mEase;
            mWas[i] = at[i];
        }
    }
};
