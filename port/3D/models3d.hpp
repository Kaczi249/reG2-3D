// 3D models for the vehicles, loaded from <game folder>/{addons,assets}/models/**/*.glb, outside the game's own data.
// Everything here is new: Source/ is untouched, and the game keeps drawing its sprites until a model is
// found for a sprite, so a missing addons folder is not an error.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace PortModels3D
{
// One draw range: a glTF primitive, already unpacked to floats and to a 32 bit index buffer.
struct Mesh
{
    std::vector<float> mPos;    // xyz
    std::vector<float> mNrm;    // xyz, empty when the file has none
    std::vector<float> mUv;     // uv, empty when the file has none
    std::vector<uint32_t> mIdx;
    // The same vertices with fewer triangles, for a body seen from afar (the primitive's `extras.far`, written by
    // tools/models/pedslim.py); empty when the file has none.
    std::vector<uint32_t> mFarIdx;
    int mMaterial;              // index into Model::mMaterials, -1 for none
    // Skinning: four joints and four weights per vertex, empty on a rigid mesh (a car).
    std::vector<int> mJoints;
    std::vector<float> mWeights;
    // The bounds the culling uses: computed from mPos, never from the winding order.
    float mMin[3];
    float mMax[3];
};

// A glTF material, reduced to what the renderer needs: a name, a base colour, and the atlas cell its
// base colour texture is in (-1 when it has no texture or the atlas is not loaded).
struct Material
{
    char mName[48];
    float mBaseColor[4];
    int mAtlasCell;
    // A door panel's hinge end, from the material's glTF `extras.hinge`: 0 (or absent) is the front edge of the
    // panel, 1 the rear edge. A bus's front door and a van's back doors hang on the rear one.
    int mHinge;
    // A door that lifts instead of swinging out on a vertical hinge (material extras `swing = "up"`): the renderer
    // turns the panel about the roof line, so its underside comes up towards the sky (the Schmidt).
    int mLift;
    // reG2-3D: where a lifting door hangs when that is not its outer top edge (extras `hinge_x`, cells from the centre
    // line): the Schmidt's leaves take their half of the glass roof along and turn at the bar down its middle.
    float mHingeX;
    // A sliding door (extras `motion = "slide"`): the panel and its glass travel along the body by `mSlideCells`
    // cells (+ towards the rear, from the sprite's own opening frames) instead of swinging — the bus, the trains,
    // the vans' side door, the APC's side doors.
    int mSlide;
    float mSlideCells;
    // A ramp (extras `motion = "ramp"`): one leaf folding down about its bottom edge (the APC's back).
    int mRamp;
    // A folding door (extras `motion = "fold"`, the Karma Bus): half the leaf's length in cells, the distance from the
    // hinge to the fold; 0 = a stiff leaf.
    float mFold;
    // A burnt-out wreck's panels (extras `burnt`): no clear coat, rust in patches.
    int mBurnt;
    // A cabin behind dark glass (extras `enclosed`): only drawn while a door is open.
    int mEnclosed;
    // The final swing angle in radians (extras `angle`, the degrees the sprite's last frame draws the leaf at);
    // 0 = the 1.30 rad default.
    float mSwing;
};

// What a joint is, one bit for each word of its name (JointParts), so that a pose asks for a bit where it compared the
// name of every joint of every body in every frame. The words overlap as the names do: "Spine2" is a Spine too.
namespace JointPart
{
enum : unsigned int
{
    kJointLeft = 1u << 0,           // ".L"
    kJointFirst = 1u << 1,          // "1.", a finger's first
    kJointSecond = 1u << 2,         // "2."
    kJointHip = 1u << 3,
    kJointThigh = 1u << 4,
    kJointCalf = 1u << 5,
    kJointFoot = 1u << 6,
    kJointToe = 1u << 7,
    kJointUpperArm = 1u << 8,
    kJointShoulder = 1u << 9,
    kJointForeArm = 1u << 10,
    kJointIndex = 1u << 11,
    kJointMiddle = 1u << 12,
    kJointRing = 1u << 13,
    kJointLittle = 1u << 14,
    kJointThumb = 1u << 15,
    kJointHand = 1u << 16,
    kJointPelvis = 1u << 17,
    kJointSpine3 = 1u << 18,
    kJointSpine2 = 1u << 19,
    kJointSpine = 1u << 20,
    kJointChest = 1u << 21,
    kJointNeck2 = 1u << 22,
    kJointNeck = 1u << 23,
    kJointHead = 1u << 24,
    // the whole name
    kJointLeftUpperArm = 1u << 25,  // "UpperArm.L"
    kJointRightUpperArm = 1u << 26, // "UpperArm.R"
    kJointLeftForeArm = 1u << 27,   // "ForeArm.L"
    kJointRightForeArm = 1u << 28,  // "ForeArm.R"
    kJointLeftHand = 1u << 29,      // "Hand.L"
    kJointRightHand = 1u << 30,     // "Hand.R"
    kJointFinger = kJointIndex | kJointMiddle | kJointRing | kJointLittle | kJointThumb,
};
} // namespace JointPart
unsigned int JointParts(const char* pName);

// One bone of a skinned model: its name, its parent in the hierarchy, the matrix that takes a vertex from the
// model's rest pose into the bone's space, and its own rest transform.
struct Joint
{
    char mName[32];
    unsigned int mPart; // JointParts(mName)
    int mParent;
    float mInverseBind[16];
    float mRest[16];
};

// reG2-3D (carsmith lacquer): one flat colour of a car's paint job. Either sampled from the sprite the car stands in
// for - the mean of the pixels at mPoints (u, v pairs inside the sprite's opaque rectangle, v = 0 at the tail) in the
// colour variant the car wears - or a fixed colour (mPoints empty) for a marking that is the same on every car.
struct LacquerColour
{
    std::vector<float> mPoints;
    float mFixed[3];
};

// A whole model file: the meshes and the materials they name.
struct Model
{
    std::vector<Mesh> mMeshes;
    std::vector<Material> mMaterials;
    std::vector<Joint> mJoints;   // empty: not skinned
    // The car's paint job (extras `lacquer` on the car_paint material). Paint face uvs then address colour i of N at
    // ((i + 0.5) / N, 0.5) and no part of the sprite's picture is laid on the body. Empty: the old car sheet.
    std::vector<LacquerColour> mLacquer;
    std::string mError;
    // What the file name says: a car model id or a pedestrian graphic type, and which of the two it is.
    int mKind;    // 0 car, 1 ped
    int mNumber;  // the number in the file name
    // reG2-3D: a car's plan as its sprite draws it, in cells: width and length (node extras `plan`, written by
    // tools/models/carsmith/drawn.py). The car table's w/h is the collision box, which 20 sprites overhang; the
    // model is built to the picture. 0 = the file says none: the table's box.
    float mPlan[2] = {0.0f, 0.0f};
    // False when every UV in the file is the same point: the model was authored with flat material colours and a
    // sheet would paint it a single texel's worth of colour (or discard it entirely when that texel is transparent).
    bool mHasUv;
    // Turn 864: the lamp lenses (the "lamp" material for the headlamps, "lamp_rear" for the tail lamps): the
    // centroid of each set's vertices in the model's own space (x lateral, y up, z along the body, forward = -z).
    // A car's light and its light shaft are placed at the lamp the model wears instead of the ground plane the
    // game's light is submitted at. False when the model carries no such faces (a train carriage, a prop, a
    // pedestrian). Turn 869: the lens is the band of vertices within kLampBand of the front-most / rear-most one —
    // the same material also carries the roof light bar (a police car's 0.7-high bar) and the rear marker lamps,
    // and averaging those in put the anchor inside the bodywork (a long car's front lamp was 0.44 cells behind the
    // bumper, so the light source sat inside the model and the car shadowed its own headlights).
    bool mHasLampFront;
    float mLampFront[3];
    bool mHasLampRear;
    float mLampRear[3];
    // How far either lamp of the pair stands from the car's centre line: mLampFront is the middle between the two.
    float mLampFrontSide;
    float mLampRearSide;
    // Turn 869: how far the body reaches past the lens — mFrontZ is the front-most vertex of the whole model
    // (model space, negative z forward), mBackZ the rear-most. `PortModels3DDraw::HeadlampNear` pushes a car's beam
    // light out to beyond this point so the nose/bumper never shades the light's own pool.
    float mFrontZ;
    float mBackZ;
    // Where people sit in a car (extras `cockpit`, tools/models/carsmith/interior.py): the middle of every cushion's upper
    // side, the driver's first, and the steering wheel's centre; the axes of mLampFront. Empty: no cabin to sit in.
    std::vector<std::array<float, 3>> mSeats;
    float mSteeringWheel[3];
    float mSteeringAxis[3]; // of its column, towards the driver
    float mSteeringRadius;
    // Turn 1223: a room that turns with the turret and a gun worked by hand in it (carsmith/turret.py, extras `cockpit`), the
    // same axes. The turret's axis (x, z); the middle of the breech's mouth; the lever that fires, its pin and the middle of its
    // grip, and its way in radians about the cross axis; the two ends of the rack of shells, at their middle height.
    bool mGunRoom = false;
    float mRoomPivot[2];
    float mBreech[3];
    float mFirePin[3];
    float mFireGrip[3];
    float mFireTurn = 0.0f;
    float mShells[2][3];
    // The handbrake's lever (extras `cockpit.brake`), the same axes: its pin, the middle of its grip as it lies let go, and
    // how far it is pulled, in radians about the car's cross axis; mBrakeTurn 0 without one.
    float mBrakePin[3];
    float mBrakeGrip[3];
    float mBrakeTurn = 0.0f;
    // Turn 1166: the two live needles on the board (interior.py `dial(live=)`): the middle of the speedometer and of the dial
    // beside it, the axis they turn about (towards the driver) and their whole travel in radians, 0 without them.
    float mDials[2][3];
    float mDialAxis[3];
    float mDialTurn = 0.0f;
    // PLAN-VR stage 1: the driver's eyes (extras `cockpit.eye`), the same axes; mHasEye false without one.
    float mEye[3];
    bool mHasEye = false;
};

// Loads one .glb. False leaves *pModel empty and its mError set.
bool Load(const char* path, Model* pModel);

// Loads every .glb in a folder. Returns how many were loaded; a file that fails is skipped and counted
// in *pFailed when that is not null.
int LoadAll(const char* addonsModelsDir, std::vector<Model>* pModels, int* pFailed);

// The one entry point the game calls once, at start: finds <game folder>/{addons,assets}/models next to the given
// data folder, loads it, and logs a one line summary per model. Safe to call when the folder is absent.
void LoadAtStartup(const char* dataFolder);

// Walks `root` (up to `maxDepth` folders deep) looking for an "addons" or runtime "assets" folder that holds "models", and loads it.
// Returns how many models were loaded, so the caller can stop at the first hit. A launch from a shortcut, a data
// folder one level up and the per-user folder all end up working without the player setting a variable.
int SearchAndLoad(const char* root, int maxDepth);
// The models of the asset pack beside the binary (asset_pack.hpp); 0 without a pack. AddonsDirectory() is "pak:" then.
int LoadFromPack();

// Looks a model up by what it is: a car model id, or a pedestrian graphic type. -1 when this district's
// addons do not carry it.
int FindCar(int carModel);
int FindPed(int graphicType);

// The n-th pedestrian model the addons carry. The game's ped_graphic_type is a per-kind index (0 civilian,
// 1 character, 2 cop), while the files are named with the sprite-run offset RNC2 uses (0, 158, 316), so the
// two are matched by order rather than by number.
int FindPedByOrdinal(int ordinal);

// An object model, authored in Blender and named after the map-object sprite it stands in for.
int FindObject(int spriteIndex);
int FindWeapon(int variant);
// Vegetation: tree_0..2 (broadleaf, conifer, palm) and bush_0..1. -1 when the addons of this district lack them.
int FindTree(int variant);
int FindBush(int variant);

// The addons folder the models were loaded from ("<game>/addons"), or null when there are none.
const char* AddonsDirectory();

// The model at an index, or null: indices are the order LoadAll produced, which is the file name order.
const Model* Get(int index);

// How many models are loaded, and the total triangle count, for the log and the debug overlay.
int Count();
long long Triangles();

// What the frame spent on handing meshes to the graphics card, either renderer (REG2_3D_FRAMELOG prints and clears it).
struct UploadMeter
{
    int mMeshes = 0;
    long long mBytes = 0;
    double mMs = 0.0;
};
UploadMeter& Uploads();
} // namespace PortModels3D
