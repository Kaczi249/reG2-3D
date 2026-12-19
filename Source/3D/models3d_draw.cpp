#include "models3d_draw.hpp"
#include "scene_shader.hpp"

#include "models3d.hpp"
#include "pass3d.hpp"
#include "tex_rgba.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <string>
#include <vector>

namespace PortModels3DDraw
{
namespace
{
using PortModels3DDraw::Instance;

struct GpuMesh
{
    GLuint mVbo;
    GLuint mIbo;
    int mIndexCount;
    int mMaterial;
    // A door panel of a car: which of the car's doors it is (-1 for every other mesh), the hinge the panel swings
    // on (model space, x/z of the hinge and the side it opens to) — read from the mesh's own bounds, so the model
    // file carries no hinge numbers and a door added to a model just works.
    int mDoor;
    float mDoorHinge[2];
    float mDoorSide;
    // 1 for a door that lifts about the roof line (the model's `swing = "up"`): mDoorHinge is then (x, y) — the outer
    // face and the top of the door — instead of (x, z).
    int mLift;
    // A turret mesh (its material names a turret): turned about mTurretPivot (model-space x/z) by the instance's
    // turret angle. The pivot is the turret base's own centre (the car_paint_turret mesh), shared by the whole
    // assembly so the barrel swings about the dome instead of its own middle.
    int mTurret;
    float mTurretPivot[2];
};

struct GpuModel
{
    std::vector<GpuMesh> mMeshes;
    bool mBuilt;
    bool mFailed;
    // Bounding sphere of the whole model, in the level's local axes (y up, matching the vertex shader's base):
    // the color pass culls instances behind or outside the view with it instead of drawing every mesh of every
    // body the game hands over.
    float mCenter[3];
    float mRadius;
};

struct Vertex
{
    float mPos[3];
    float mNrm[3];
    float mUv[2];
    float mJoints[4];   // bone indices, -1 for a rigid vertex
    float mWeights[4];
};

std::vector<Instance> sInstances;
// 3D particle effects: soft tinted billboards with procedural textures, drawn after the bodies and flames.
struct EffectQuad
{
    int mSlot;
    float mX, mY, mZ;
    float mW, mH;
    float mAngle;
    float mColour[4];
    bool mAdditive;
    bool mFlat;
    bool mNoDepth; // drawn over the bodies: a flash at the shooter's own gun would otherwise hide behind him
};
std::vector<EffectQuad> sEffects;
const int kEffectSlots = 6;
GLuint sEffectTex[kEffectSlots];
// The top-down view's car casters (see CarShadow in the header). They live apart from sInstances: the top-down view
// clears sInstances every frame, while these must survive from the sprite layer to the next frame's sun pass.
std::vector<CarShadow> sCarShadowCaptured;
std::vector<CarShadow> sCarShadowCommitted;
std::vector<PedShadow> sPedShadowCaptured;
std::vector<PedShadow> sPedShadowCommitted;
// True while the top-down view's shadow pass draws the captured car models: those are at the top-down camera's
// distance and must not take the 3D view's body fade (it would drop every car from that map).
bool sCarShadowDraw;
// Measured for the per-frame profile (REG2_3D_FRAMELOG): how many times a frame resampled and uploaded a sprite
// texture and how long that took. The resample is a CPU Lanczos over a sprite a few hundred texels wide, so a
// frame that does it a dozen times is a frame the player sees.
int sDbgUploads;
double sDbgPlanMs;
double NowMs()
{
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<double>(ts.tv_sec) * 1e3 + static_cast<double>(ts.tv_nsec) * 1e-6;
}
SpriteLoader sSpriteLoader;
bool sSpritesInstead;
GLuint sSpriteProgram;
GLint sSpriteCentre, sSpriteSize, sSpriteAngle, sSpriteSheet, sSpriteShadowPass, sSpriteFlat, sSpriteEmissive;
GLint sSpriteTint, sSpriteSoft;
PortPass3D::LightUniforms sSpriteLight;
GLuint sSpriteVao, sSpriteVbo;
struct SpriteTex
{
    const void* mKey;
    GLuint mId;
    // The opaque rectangle of the sprite inside its own canvas, in (u0, v0, du, dv) with v measured from the top
    // row, inset a little (the outer ring of a car sprite is its dark outline). Computed once from the pixels the
    // game handed over, so the sprite mapping needs nothing from the model file.
    float mRect[4];
    // One texel of the sprite texture, in uv: the sprite is uploaded at the game's own resolution, so this is the
    // size of one of the art's pixels.
    float mTexel[2];
    // The rim of the sprite (the band of pixels just inside the silhouette, see BuildRimStrip): a strip of
    // mRimColumns per side, canvas-high, sampled by the flanks of the model instead of the plan. The width is the
    // band the sprite was measured to have, not a constant.
    GLuint mRimId;
    int mRimColumns;
    // The rim along the length: the bands just inside the rear and front silhouette (the bumpers), mEndRear rows
    // first and mEndFront rows after them.
    GLuint mEndId;
    int mEndRear;
    int mEndFront;
    // Per-pixel class map of the same canvas: R = glass, G = paint, A = opaque. Built by AnalyzeCarSpritePaint
    // and sampled by PlanUv on the top faces so the screens follow the sprite's own pixels.
    GLuint mClassId;
    std::vector<unsigned int> mClassSource;
    // The sprite's original pixels and the strips cut from them, kept so the textures can be resampled out of the
    // art itself when the car's size on screen changes (CarTextureScale): nothing is upscaled twice.
    int mScale;
    int mSourceW, mSourceH;
    std::vector<unsigned int> mSource;
    std::vector<unsigned int> mRimSource;
    int mRimW;
    std::vector<unsigned int> mEndSource;
    int mEndH;
    // The paint layer recovered by the pixel analyzer: the paint base sampled from the sprite itself, and whether
    // the source pixels were already normalised (flat paint + high-pass detail) for this car.
    bool mPaintDone;
    bool mNeedsUpload;
    float mPaintColour[3];
};
std::vector<SpriteTex> sSpriteTextures;
std::vector<std::pair<const void*, const void*>> sSpriteUploaded;
std::vector<GpuModel> sModels;
PortMipTexture::Texture sSheets[3];
// The models' own detail textures (tools/detail_textures.py): the glyph art of a car's bumper bar, which no sprite
// ever drew. Kept apart from the sprite sheets: they are ours, not the game's, and the uv comes from the model file.
PortMipTexture::Texture sDetailTex;
bool sReady;
bool sFailed;

PortShader::Program sProgram;
PortPass3D::LightUniforms sLight;
GLint uOffset, uScale, uAngle, uColour, uHasTexture, uSpecStrength, uShininess, uSheet, uEye, uShadowPass, uProne;
// The car's lean on a slope (pitch, roll in radians): set by AddCarTilt, zero for everything else.
GLint uTilt;
GLint uDamage, uLampBroken, uGlass, uDent, uSelfLit, uFade, uMetal, uGlow, uGlowColour, uDoorAngle, uDoorHinge, uDoorLift;
// uWreck: a burnt-out wreck sagging on its springs. uCrack: the windscreen the game's own damage bit has smashed.
GLint uWreck, uCrack;
GLint uShadowPush;
GLint uTurretAngle, uTurretPivot;
float sClock;
GLint uPlanTex;
GLint uPlanRect, uPlanSize, uPlanPaint, uPlanTexel, uPaint, uGrime, uCloth;
GLint uRimTex, uEndTex, uRimOn, uRimBand;
GLint uClassTex;
GLint uBumper, uDetail;
GLint uBones, uSkinned;
// A weapon in a body's hand: the weapon model's own vertices are laid onto the hand's joint matrix instead of
// being skinned (the weapon has no rig of its own) — `uAttachMatrix` is the hand's skinning matrix.
GLint uAttach, uAttachMatrix;
GLint uReflectionClipOn, uReflectionClipZ;
GLint sSpriteReflectionClipOn, sSpriteReflectionClipZ;
GLuint sVao;

// How far a glass pane is pushed into the body in the depth passes (cells): well over the 2 mm a pane is laid
// off the surface, small against a cabin.
const float glassPush = -0.020f;
const char* const kAttributes[5] = {"aPos", "aNrm", "aUv", "aJoints", "aWeights"};

const char* kVS =
    "in vec3 aPos;\n"
    "in vec3 aNrm;\n"
    "in vec2 aUv;\n"
    "in vec4 aJoints;\n"
    "in vec4 aWeights;\n"
    "uniform mat4 uBones[32];\n"
    "uniform float uSkinned;\n"
    "uniform float uAttach;\n"
    "uniform mat4 uAttachMatrix;\n"
    "uniform vec3 uOffset;\n"
    "uniform float uScale;\n"
    "uniform float uAngle;\n"
    "uniform float uProne;\n"
    "// A car on a ramp leans with it: x is the pitch about the car's own lateral axis (nose up), y the roll about\n"
    "// its length (right flank up). Applied in the car's own frame, before the facing turn, so the body follows\n"
    "// the road whichever way it is pointed.\n"
    "uniform vec2 uTilt;\n"
    "uniform float uShadowPass;\n"
    // Depth passes only: a glass pane is pushed in towards the body it sits on, so the pane's own depth never
    // reaches the sun/lamp map above the paint under it (the pale bars along the roof rails and the bonnet), while
    // a canopy that IS the body's own surface still casts its silhouette.
    "uniform float uShadowPush;\n"
    "uniform float uDamage;\n"
    "uniform float uLampBroken;\n"
    "uniform float uWreck;\n"
    "// Damage on the body: the four corners the game's own damage flags mark, pushed in (front-right, front-left,\n"
    "// rear-right, rear-left), and the plan size of the model they are measured against.\n"
    "uniform vec4 uDent;\n"
    "uniform vec3 uPlanSize;\n"
    // A door panel swinging open about its hinge (model space); zero on every mesh that is not a door.
    "uniform float uDoorAngle;\n"
    "uniform vec2 uDoorHinge;\n"
    "uniform float uDoorLift;\n"
    // A turret (tank cannon, water cannon, machine gun): turned about its own pivot in model space by the game's
    // attached-sprite angle; zero on every mesh that is not part of a turret.
    "uniform float uTurretAngle;\n"
    "uniform vec2 uTurretPivot;\n"
    "out vec3 vNrm;\n"
    "out vec3 vWorld;\n"
    "out vec2 vUv;\n"
    "out vec3 vLocal;\n"
    "out vec3 vLocalNrm;\n"
    // The vertex in the model's space *before* the door rotation: the sprite projection reads this, so a door panel
    // carries the same pixels it hides when it is shut while it swings open.
    "out vec3 vPaintLocal;\n"
    "CAMERA_GLSL"
    "LIGHT_GLSL"
    "void main()\n"
    "{\n"
    "  float c = cos(uAngle), s = sin(uAngle);\n"
    "  // Skinned: the joints move the vertex in the model's own space before the instance transform.\n"
    "  vec3 local = aPos;\n"
    "  vec3 localNrm = aNrm;\n"
    "  if (uAttach > 0.5)\n"
    "  {\n"
    "    // A weapon held in a hand: the whole model rides the hand joint's own matrix (nothing of it is skinned).\n"
    "    local = (uAttachMatrix * vec4(aPos, 1.0)).xyz;\n"
    "    localNrm = mat3(uAttachMatrix) * aNrm;\n"
    "  }\n"
    "  else if (uSkinned > 0.5)\n"
    "  {\n"
    "    vec4 p = vec4(0.0);\n"
    "    vec3 np = vec3(0.0);\n"
    "    for (int i = 0; i < 4; i++)\n"
    "    {\n"
    "      int joint = int(aJoints[i] + 0.5);\n"
    "      float w = aWeights[i];\n"
    "      if (joint >= 0 && w > 0.0)\n"
    "      {\n"
    "        p += (uBones[joint] * vec4(aPos, 1.0)) * w;\n"
    "        np += (mat3(uBones[joint]) * aNrm) * w;\n"
    "      }\n"
    "    }\n"
    "    local = p.xyz;\n"
    "    localNrm = np;\n"
    "  }\n"
    "  // A crushed corner: the block the game flagged is pushed in along the car's own axes, and the displacement\n"
    "  // depends only on where the vertex stands — the body, the doors, the bumper and the lamps are separate meshes,\n"
    "  // and pushing along the surface normal moved two surfaces that share a seam in different directions, which\n"
    "  // tore the corner open and left pieces of bumper hanging in the air (turn 253). A model with no damage gets\n"
    "  // none of this.\n"
    "  if (uDent.x + uDent.y + uDent.z + uDent.w > 0.01 && dot(uPlanSize, uPlanSize) > 0.0)\n"
    "  {\n"
    "    float hw = uPlanSize.x * 0.5;\n"
    "    float hl = uPlanSize.y * 0.5;\n"
    "    float top = uPlanSize.z;\n"
    // Above the sill only: the tyres and the arches keep their shape while the wing above them folds in.
    "    float up = clamp((local.y - top * 0.16) / max(top * 0.55, 1e-4), 0.0, 1.0);\n"
    "    up = up * up * (3.0 - 2.0 * up);\n"
    "    vec2 push = vec2(0.0);\n"
    "    float dent = 0.0;\n"
    "    for (int c = 0; c < 4; c++)\n"
    "    {\n"
    "      float d = c == 0 ? uDent.x : (c == 1 ? uDent.y : (c == 2 ? uDent.z : uDent.w));\n"
    "      if (d <= 0.001) { continue; }\n"
    "      // uDent is front-right, front-left, rear-right, rear-left: the sides alternate in x, the ends in z.\n"
    "      float sx = (c == 0 || c == 2) ? 1.0 : -1.0;\n"
    "      float sz = c < 2 ? -1.0 : 1.0;\n"
    "      float fx = clamp(local.x * sx / max(hw, 1e-4), -1.0, 1.0);\n"
    "      float fz = clamp(local.z * sz / max(hl, 1e-4), -1.0, 1.0);\n"
    "      float wx = smoothstep(0.30, 1.0, fx);\n"
    "      float wz = smoothstep(0.25, 1.0, fz);\n"
    "      float w = wx * wz * up * d;\n"
    "      dent += w;\n"
    "      push += vec2(sx * wx, sz * wz) * w;\n"
    "    }\n"
    "    dent = min(dent, 1.35);\n"
    "    local.x -= push.x * hw * 0.62;\n"
    "    local.z -= push.y * hl * 0.34;\n"
    "    local.y -= dent * top * 0.14;\n"
    // The folded metal buckles: a wave across the crush that follows the body's own axes, so two surfaces at the
    // same place still move together.
    "    local.y += sin(local.z * 52.0 + local.x * 31.0) * dent * top * 0.055;\n"
    "    local.x += sin(local.z * 44.0) * dent * hw * 0.040;\n"
    "  }\n"
    // A door panel swings about its hinge: the game keeps each car door's own state (Car_Door::mState and its
    // animation frame), the instance carries the open fraction and this turns the panel in the model's own space.
    "  vPaintLocal = local;\n"
    "  if (uDoorAngle != 0.0 && (uDoorAngle > 0.0005 || uDoorAngle < -0.0005))\n"
    "  {\n"
    "    float dc = cos(uDoorAngle), ds = sin(uDoorAngle);\n"
    "    if (uDoorLift > 0.5)\n"
    "    {\n"
    "      // A door that lifts: it turns about the roof line, along the car (the z axis), so its underside comes up\n"
    "      // towards the sky and the panel stands out of the flank the way the sprite's own opening frames draw it.\n"
    "      // The hinge is (x, y) here: the outer face of the panel and the top of the door (its glass's own top).\n"
    "      float side = uDoorHinge.x < 0.0 ? -1.0 : 1.0;\n"
    "      vec2 rel = vec2(local.x - uDoorHinge.x, local.y - uDoorHinge.y);\n"
    "      local.x = uDoorHinge.x + rel.x * dc - side * rel.y * ds;\n"
    "      local.y = uDoorHinge.y + rel.y * dc + side * rel.x * ds;\n"
    "      localNrm = vec3(localNrm.x * dc - side * localNrm.y * ds, localNrm.y * dc + side * localNrm.x * ds,\n"
    "                      localNrm.z);\n"
    "    }\n"
    "    else\n"
    "    {\n"
    "      vec2 rel = vec2(local.x, local.z) - uDoorHinge;\n"
    "      local.x = uDoorHinge.x + rel.x * dc + rel.y * ds;\n"
    "      local.z = uDoorHinge.y - rel.x * ds + rel.y * dc;\n"
    "      localNrm = vec3(localNrm.x * dc + localNrm.z * ds, localNrm.y, -localNrm.x * ds + localNrm.z * dc);\n"
    "    }\n"
    "  }\n"
    // A turret turns about its pivot: the game's attached-sprite angle is the turret's yaw relative to the hull in
    // the sprite's own sense. The model's local z runs the other way through the glTF-to-level turn below, so the
    // rotation is by the negative angle — with the positive one the mesh and the gun's shots (which use the game's
    // angle) turned in opposite directions: the turret swung left while the shells flew at the crosshair to the right.
    "  if (uTurretAngle > 0.0005 || uTurretAngle < -0.0005)\n"
    "  {\n"
    "    float tc = cos(uTurretAngle), ts = sin(uTurretAngle);\n"
    "    vec2 rel = vec2(local.x, local.z) - uTurretPivot;\n"
    "    local.x = uTurretPivot.x + rel.x * tc - rel.y * ts;\n"
    "    local.z = uTurretPivot.y + rel.x * ts + rel.y * tc;\n"
    "    localNrm = vec3(localNrm.x * tc - localNrm.z * ts, localNrm.y, localNrm.x * ts + localNrm.z * tc);\n"
    "  }\n"
    "  // glTF is Y up and the level is Z up, so the file turns a quarter turn about X on the way in.\n"
    "  // A body that has gone down tips over about its feet: uProne is the angle (0 standing, a quarter turn lying),\n"
    "  // so the collapse is an animation instead of a cut from one pose to the other. The lift is the model's own\n"
    "  // thickness — the deepest of the three rigs reaches z -0.0535 in the rest pose, so 0.052 puts the back on the\n"
    "  // pavement; the old constant 0.13 (the torso's width, not its thickness) left every body lying in the air.\n"
    "  vec3 base = vec3(local.x, -local.z, local.y);\n"
    "  vec3 baseNrm = vec3(localNrm.x, -localNrm.z, localNrm.y);\n"
    "  if (uTilt.x != 0.0 || uTilt.y != 0.0)\n"
    "  {\n"
    "    float ct = cos(uTilt.x), st = sin(uTilt.x);\n"
    "    float cr = cos(uTilt.y), sr = sin(uTilt.y);\n"
    "    base.yz = vec2(base.y * ct - base.z * st, base.y * st + base.z * ct);\n"
    "    baseNrm.yz = vec2(baseNrm.y * ct - baseNrm.z * st, baseNrm.y * st + baseNrm.z * ct);\n"
    "    base.xz = vec2(base.x * cr + base.z * sr, -base.x * sr + base.z * cr);\n"
    "    baseNrm.xz = vec2(baseNrm.x * cr + baseNrm.z * sr, -baseNrm.x * sr + baseNrm.z * cr);\n"
    "  }\n"
    // A wreck has burnt out and dropped on its suspension: the body is flattened towards the road instead of
    // standing on its wheels as tall as a running car.
    "  base.z *= 1.0 - 0.17 * uWreck;\n"
    "  if (uProne > 0.001)\n"
    "  {\n"
    "    float cs = cos(uProne), sn = sin(uProne);\n"
    "    float lift = 0.052 * abs(sn);\n"
    "    base = vec3(base.x, base.y * cs + base.z * sn, -base.y * sn + base.z * cs + lift);\n"
    "    baseNrm = vec3(baseNrm.x, baseNrm.y * cs + baseNrm.z * sn, -baseNrm.y * sn + baseNrm.z * cs);\n"
    "  }\n"
    "  vec3 src = base * uScale;\n"
    "  vec3 w = vec3(src.x * c + src.y * s, -src.x * s + src.y * c, src.z) + uOffset;\n"
    "  vec3 srcNrm = baseNrm;\n"
    "  vec3 nrm = normalize(vec3(srcNrm.x * c + srcNrm.y * s, -srcNrm.x * s + srcNrm.y * c, srcNrm.z));\n"
    "  vNrm = nrm;\n"
    "  vWorld = w;\n"
    "  vUv = aUv;\n"
    "  vLocal = local;\n"
    "  vLocalNrm = localNrm;\n"
    "  vec3 dir;\n"
    "  if (uShadowPush != 0.0)\n"
    "  {\n"
    "    w += nrm * uShadowPush;\n"
    "  }\n"
    // 2 is the lamp's perspective pass, 1 the sun's orthographic one, 0 the view itself.
    "  gl_Position = uShadowPass > 1.5 ? ProjectLamp(w) :\n"
    "                (uShadowPass > 0.5 ? ProjectLight(w) : ProjectWorld(w, dir));\n"
    "}\n";

const char* kFS =
    "in vec3 vNrm;\n"
    "in vec3 vWorld;\n"
    "in vec2 vUv;\n"
    "in vec3 vLocal;\n"
    "in vec3 vLocalNrm;\n"
    "in vec3 vPaintLocal;\n"
    "uniform float uReflectionClipOn;\n"
    "uniform float uReflectionClipZ;\n"
    "uniform vec3 uColour;\n"
    "uniform float uCrack;\n"
    "uniform float uHasTexture;\n"
    "uniform float uPlanTex;\n"
    "uniform vec4 uPlanRect;\n"
    "uniform vec3 uPlanSize;\n"
    // The paint cluster of the car sprite (AnalyzeCarSpritePaint): a clean, averaged lacquer for the body panels, so a
    // flat panel is one colour the light can shade instead of a magnified photograph of the artist's pixels.
    "uniform vec3 uPaint;\n"
    "uniform float uGrime;\n"
    "uniform float uCloth;\n"
    "uniform float uPlanPaint;\n"
    // One texel of the sprite texture in uv. With the sprite's own texels being the map's texel density, this is
    // what tells the shader how tall a rim band really is in the world (see PlanRimUv).
    "uniform vec2 uPlanTexel;\n"
    // The rim textures (built at sprite load): 32-column strips of the band just inside the silhouette — the left
    // and right flank rims (uRimTex) and the front and rear rims over the width (uEndTex). When a sprite has them,
    // the flanks and the ends read those bands; the fallback below still stretches the plan the old way.
    "uniform sampler2D uRimTex;\n"
    "uniform sampler2D uEndTex;\n"
    // Per-pixel class map of the sprite (R glass, G paint): the top faces read it so a screen is glass only where
    // the art drew glass, not across the whole rectangular band the mesh was built from.
    "uniform sampler2D uClassTex;\n"
    // A bumper bar: 1 on the car_bumper material, 0 everywhere else. Its face has no sprite art (a top-down sprite
    // never drew the bar's front), so it reads our own generated texture through the model's own uv instead.
    "uniform float uBumper;\n"
    "uniform sampler2D uDetail;\n"
    "uniform float uRimOn;\n"
    // How many texels the bands were measured to be: x = the rim columns per side, y = the rear band's rows, z = the
    // front band's. Every sprite has its own band size, so the uv cannot assume a constant.
    "uniform vec3 uRimBand;\n"
    // The sprite's art projected onto the model at draw time: the top faces read the sprite as a plan, the flanks
    // read half of its width from the sill up to the roof line, and the two ends read the sprite's front/rear band.
    // The model carries no sprite uv, so none of the game's own art layout is copied into a model file.
    // The game's sprite art has the car's *rear* on its first row and its front on the last one (Draw::DrawFigure
    // puts uv (0, 0) at the car's left-rear corner), while the model's front is -z: the art's v runs backwards
    // along the body, hence (0.5 - p.z / uPlanSize.y) everywhere below.
    "vec2 PlanUv(vec3 p, vec3 n)\n"
    "{\n"
    "  float u0 = uPlanRect.x, v0 = uPlanRect.y, su = uPlanRect.z, sv = uPlanRect.w;\n"
    "  vec3 q = normalize(n);\n"
    "  float t = clamp(p.y / max(uPlanSize.z, 1e-4), 0.0, 1.0);\n"
    "  float along = 0.5 - p.z / uPlanSize.y;\n"
    "  if (q.y > 0.7)\n"
    "  {\n"
    "    return vec2(u0 + (p.x / uPlanSize.x + 0.5) * su, v0 + along * sv);\n"
    "  }\n"
    "  if (abs(q.x) >= abs(q.z) && abs(q.x) > 0.15)\n"
    "  {\n"
    "    float side = q.x > 0.0 ? 1.0 : -1.0;\n"
    "    return vec2(u0 + su * 0.5 + side * (1.0 - t) * su * 0.5, v0 + along * sv);\n"
    "  }\n"
    // A face looking at the front or the back: only the very end of the body reads the sprite's end band. A
    // raked windscreen is such a face too (its normal leans forward hard once the screens follow the sprite's own
    // window rows), and it sits well inside the silhouette — reading the end band there painted the windscreen with
    // the bumper's pixels. Depth inside the silhouette decides, the same test PlanRimUv makes.
    "  float texelZ = uPlanSize.y * uPlanTexel.y / max(uPlanRect.w, 1e-4);\n"
    "  float insideZ = (0.5 * uPlanSize.y - abs(p.z)) / max(texelZ, 1e-5);\n"
    "  float endBand = max(1.0, q.z <= 0.0 ? uRimBand.z : uRimBand.y);\n"
    "  if (insideZ > endBand + 0.5)\n"
    "  {\n"
    "    return vec2(u0 + (p.x / uPlanSize.x + 0.5) * su, v0 + along * sv);\n"
    "  }\n"
    "  float v = q.z <= 0.0 ? (v0 + sv - t * sv * 0.26) : (v0 + t * sv * 0.26);\n"
    "  return vec2(u0 + (p.x / uPlanSize.x + 0.5) * su, v);\n"
    "}\n"
    // Where a flank or an end falls in the rim textures. Returns xy = uv, z = 0 for a top face (no rim), 1 for a
    // flank (uRimTex), 2 for an end (uEndTex). Column 0 of a band is the outermost pixel of the silhouette and the
    // last column is where the top surface begins; the band is uRimBand texels wide, whose size the sprite's own
    // pixels were measured for (see BandSize in models3d_draw.cpp).
    "vec4 PlanRimUv(vec3 p, vec3 n)\n"
    "{\n"
    "  vec3 q = normalize(n);\n"
    "  if (q.y > 0.55) { return vec4(0.0); }\n"
    "  float height = max(uPlanSize.z, 1e-4);\n"
    "  float t = clamp(p.y / height, 0.0, 1.0);\n"
    // How far inside the sprite's opaque rectangle this point is, in the art's own texels. A face well inside the
    // silhouette is the top of the car — the bonnet, the roof, and a raked windscreen, which the sprite draws as
    // rows of its plan — and reads the plan. Only the last band of texels along the outline is the body's side,
    // and only that reads the strips. (Deciding by the normal alone sent a windscreen — a face tilted 50 degrees,
    // not a wall — into the front strip, so a window wore the pixels of the bumper.)
    "  float texelX = uPlanSize.x * uPlanTexel.x / max(uPlanRect.z, 1e-4);\n"
    "  float texelZ = uPlanSize.y * uPlanTexel.y / max(uPlanRect.w, 1e-4);\n"
    "  float insideX = (0.5 * uPlanSize.x - abs(p.x)) / max(texelX, 1e-5);\n"
    "  float insideZ = (0.5 * uPlanSize.y - abs(p.z)) / max(texelZ, 1e-5);\n"
    // A band is a handful of the art's own texels — the pixels of the car's side in the top-down picture — and the
    // art is drawn at the map's texel density, so a band of four texels is four texels of the car's height, not the
    // whole flank. Stretching it over a flank twenty texels tall is what turned a car's side (and its nose) into
    // vertical streaks. So the band is placed at the true scale from the sill up, and the face above it keeps the
    // band's innermost pixel — where the top surface begins, that is the body's own colour.
    "  if (abs(q.x) >= abs(q.z) && abs(q.x) > 0.15)\n"
    "  {\n"
    "    float side = q.x > 0.0 ? 1.0 : 0.0;\n"
    "    float band = max(1.0, uRimBand.x);\n"
    "    if (insideX > band + 0.5) { return vec4(0.0); }\n"
    "    float span = clamp(band * texelX / height * 3.0, 0.20, 1.0);\n"
    "    float tb = clamp(t / span, 0.0, 1.0);\n"
    "    float v = uPlanRect.y + (0.5 - p.z / uPlanSize.y) * uPlanRect.w;\n"
    // w: how far up the flank above the band's own texels this point is (0 in the band, 1 at the roof line). The
    // flank above the band has no art of its own — the top-down picture only drew the band — so the shader smooths
    // it into a panel colour instead of stretching the band's last column up the whole side (read as vertical
    // stripes along the body).
    "    float above = clamp((t - span) / max(1e-4, 1.0 - span), 0.0, 1.0);\n"
    "    return vec4((side * band + tb * (band - 1.0) + 0.5) / (2.0 * band), v, 1.0, above);\n"
    "  }\n"
    // The end strip's first rows are the band under the sprite's first row — the car's rear; then come the rows of
    // the band under its last row — the front. So a face whose normal points at -z (the model's front) reads the
    // front part.
    "  float front = q.z <= 0.0 ? 1.0 : 0.0;\n"
    "  float frontBand = max(1.0, uRimBand.z);\n"
    "  float rearBand = max(1.0, uRimBand.y);\n"
    "  float band = mix(rearBand, frontBand, front);\n"
    "  float base = mix(0.0, rearBand, front);\n"
    "  if (insideZ > band + 0.5) { return vec4(0.0); }\n"
    "  float span = clamp(band * texelZ / height * 3.0, 0.20, 1.0);\n"
    "  float tb = clamp(t / span, 0.0, 1.0);\n"
    "  float u = uPlanRect.x + (p.x / uPlanSize.x + 0.5) * uPlanRect.z;\n"
    "  float above = clamp((t - span) / max(1e-4, 1.0 - span), 0.0, 1.0);\n"
    "  return vec4(u, (base + tb * (band - 1.0) + 0.5) / (rearBand + frontBand), 2.0, above);\n"
    "}\n"
    "uniform float uSpecStrength;\n"
    "uniform float uShininess;\n"
    "uniform sampler2D uSheet;\n"
    "uniform float uShadowPass;\n"
    "uniform float uDamage;\n"
    "uniform float uGlass;\n"
    "uniform float uLampBroken;\n"
    // How much of the material's own colour is kept under the level's light: a pedestrian's body is painted with
    // the sprite's own (already lit) colours and has to keep them, a car is lit entirely by the street.
    "uniform float uSelfLit;\n"
    // How opaque the body is drawn this frame: 1 well inside the game's own view, towards 0 at the edge of it, so a
    // pedestrian or a car comes and goes as the game's sprite of it comes into and leaves its drawing range instead
    // of popping. The pass blends, so this goes into the alpha of the pixel.
    "uniform float uFade;\n"
    // Metallic paint: 1 on a car's painted panels, 0 elsewhere. The lacquer's own sheen comes on top of Shade: a
    // metal reflects its surroundings (the sky above, the road below, the sun itself) tinted by its own colour, and
    // it does so mostly at the grazing angles - which is what makes paint read as metal instead of as flat enamel.
    "uniform float uMetal;\n"
    // A ringing phone's handset glows (the object hook sets mGlow on the handset slot only); every other mesh is 0.
    "uniform float uGlow;\n"
    "uniform vec3 uGlowColour;\n"
    // A door panel that is swinging open: the angle about the car's up axis and the hinge it turns on (model
    // space). Zero for every mesh that is not a door.
    "uniform float uDoorAngle;\n"
    "uniform vec2 uDoorHinge;\n"
    "out vec4 oColour;\n"
    "LIGHTING_GLSL"
    "void main()\n"
    "{\n"
    // One derivative pair per fragment before any branch/discard: lamp shadows read this facet normal.
    "  {\n"
    "    vec3 gn = cross(dFdx(vWorld), dFdy(vWorld));\n"
    "    gFacetNormal = dot(gn, gn) > 1e-24 ? normalize(gn) : normalize(vNrm);\n"
    "  }\n"
    "  if (uShadowPass > 0.5)\n"
    "  {\n"
    // A body fades in at the edge of the game's drawing range (uFade); its shadow has to fade over the same band. A
    // full-strength depth write from a still-transparent body put a shadow on the street before the body existed. A
    // world-space hash gives the depth pass a stable stipple; the shadow kernels' PCF softens the holes.
    "    if (uFade < 0.999)\n"
    "    {\n"
    "      float d = fract(sin(dot(vWorld.xy, vec2(12.9898, 78.233))) * 43758.5453);\n"
    "      if (d >= uFade) { discard; }\n"
    "    }\n"
    // A foliage card is cut out in the depth pass too (uHasTexture 2 = the leaf atlas), so a tree throws the shadow
    // of its leaves instead of the shadow of a rectangle. Cars and peds keep their sheet at 1: their sheets are
    // sprite pages and a transparent texel there is not a hole in the body.
    "    if (uHasTexture > 1.5 && vUv.x >= 0.0 && texture(uSheet, vUv).a < 0.4) { discard; }\n"
    "    oColour = vec4(1.0); return;\n"
    "  }\n"
    "  if (uReflectionClipOn > 0.5 && vWorld.z < uReflectionClipZ) { discard; }\n"
    "  vec4 texel = vec4(0.0);\n"
    // A negative u says this face is not part of a sprite: a car's glass, tyres and lamps keep their material colour.
    // A painted panel of a car samples the game's own sprite, its uv projected from the model-space vertex.
    "  bool planPaint = uPlanTex > 0.5 && uPlanPaint > 0.5;\n"
    "  vec2 spriteUv = planPaint ? PlanUv(vPaintLocal, vLocalNrm) : vUv;\n"
    "  vec4 rimUv = (planPaint && uRimOn > 0.5) ? PlanRimUv(vPaintLocal, vLocalNrm) : vec4(0.0);\n"
    "  bool bumperFace = uBumper > 0.5;\n"
    "  if (bumperFace)\n"
    "  {\n"
    "    texel = texture(uDetail, vUv);\n"
    "  }\n"
    "  else if (uHasTexture > 0.5 && (planPaint || vUv.x >= 0.0))\n"
    "  {\n"
    "    // The flanks and the ends read the rim bands (the side of the body the sprite draws just inside its\n"
    "    // silhouette) instead of the plan; only the top faces sample the sprite itself.\n"
    // A car whose sprite gave no rim bands still has flanks to paint, and the plan stretched over a side is the
    // smear of the roof's art: without a band, a side or an end wears the lacquer colour the sprite's paint cluster
    // measured, which the level's light then shades like any other panel.
    "    bool noBand = rimUv.z < 0.5 && abs(normalize(vLocalNrm).y) < 0.55 && dot(uPaint, uPaint) > 1e-4;\n"
    "    if (noBand) { texel = vec4(mix(uPaint, texture(uSheet, spriteUv).rgb, 0.18), 1.0); }\n"
    "    else if (rimUv.z > 1.5) { texel = texture(uEndTex, rimUv.xy); }\n"
    "    else if (rimUv.z > 0.5) { texel = texture(uRimTex, rimUv.xy); }\n"
    "    else { texel = texture(uSheet, spriteUv); }\n"
    // Above the band the face has no art of its own: the sprite is a photograph of the roof, and its band is only a
    // few texels tall. Stretched over a whole flank that band drew vertical stripes along the car (one column of the
    // sprite smeared up the side). So above the band the colour is the average of the strip's last row of texels
    // across a few rows of the sprite — a smooth panel the light can shade, with the band's own pixels still at the
    // sill where the sprite really drew them, and the top of the falloff at the roof line.
    "    if (rimUv.w > 0.0)\n"
    "    {\n"
    "      float panel = smoothstep(0.10, 0.78, rimUv.w);\n"
    "      vec3 acc = texel.rgb;\n"
    "      if (rimUv.z > 1.5)\n"
    "      {\n"
    "        float step_u = uPlanTexel.x;\n"
    "        for (int i = 1; i <= 3; i++)\n"
    "        {\n"
    "          acc += texture(uEndTex, rimUv.xy + vec2(float(i) * step_u, 0.0)).rgb;\n"
    "          acc += texture(uEndTex, rimUv.xy - vec2(float(i) * step_u, 0.0)).rgb;\n"
    "        }\n"
    "      }\n"
    "      else\n"
    "      {\n"
    // The band runs along the body, so a narrow average keeps whatever the sprite painted there — a long bus's
    // rows of windows and stripes — smeared up the flank as vertical bars. Average a window in the art's own
    // texels (fine + wide taps), which is the body's colour rather than a column of its picture.
    "        float step_v = uPlanTexel.y;\n"
    "        acc *= 5.0;\n"
    "        for (int i = 1; i <= 3; i++)\n"
    "        {\n"
    "          acc += texture(uRimTex, rimUv.xy + vec2(0.0, float(i) * step_v)).rgb * 2.0;\n"
    "          acc += texture(uRimTex, rimUv.xy - vec2(0.0, float(i) * step_v)).rgb * 2.0;\n"
    "        }\n"
    "        for (int i = 1; i <= 4; i++)\n"
    "        {\n"
    "          acc += texture(uRimTex, rimUv.xy + vec2(0.0, float(i * 5) * step_v)).rgb;\n"
    "          acc += texture(uRimTex, rimUv.xy - vec2(0.0, float(i * 5) * step_v)).rgb;\n"
    "        }\n"
    "        acc /= 25.0;\n"
    "      }\n"
    "      if (rimUv.z > 1.5) { acc /= 7.0; }\n"
    "      texel.rgb = mix(texel.rgb, acc, panel);\n"
    "    }\n"
    "    // A sprite sheet is transparent around the art: cutting it keeps the sprite's own silhouette. A plan face\n"
    "    // lands on such a corner now and then, and there the paint colour is the honest answer, not a hole.\n"
    "    if (texel.a < 0.4 && uPlanTex < 0.5) { discard; }\n"
    // The body paint wears the sprite's averaged paint colour as a lacquer: the class map says which pixels are
    // paint, so the windows, stripes, decals and lamps keep the sprite's own pixels (a car stays recognisable) while
    // the flat panels stop being a magnified picture — one colour, with only the sprite's broad shading kept.
    "    if (planPaint && rimUv.z < 0.5 && abs(normalize(vLocalNrm).y) >= 0.55)\n"
    "    {\n"
    "      vec4 clsLacquer = texture(uClassTex, spriteUv);\n"
    "      float baseLum = max(dot(uPaint, vec3(0.299, 0.587, 0.114)), 0.05);\n"
    "      float texLum = dot(texel.rgb, vec3(0.299, 0.587, 0.114));\n"
    // A sprite the analyser could not split into paint/glass (no class map: alpha 0) still has panels: a pixel near
    // the paint's own brightness is paint and a dark one is a window or a shadow, so the panel gets the same lacquer
    // instead of the sprite's magnified photograph.
    "      float paintMask = clsLacquer.a > 0.5 ? clsLacquer.g\n"
    "          : ((texLum > 0.60 * baseLum && texLum < 1.70 * baseLum) ? 1.0 : 0.0);\n"
    "      if (paintMask > 0.5)\n"
    "      {\n"
    "        float shade = clamp(texLum / baseLum, 0.70, 1.35);\n"
    "        vec3 lacquer = uPaint * mix(0.86, 1.10, clamp((shade - 0.70) / 0.65, 0.0, 1.0));\n"
    "        texel.rgb = mix(texel.rgb, lacquer, 0.90);\n"
    "      }\n"
    "    }\n"
    // No unsharp mask and no saturation boost here: the sprite is upscaled four times with Lanczos-3 at load
    // (see SpriteTexture) and linearly filtered, so its curves arrive sharp and the mask would only add halos.
    "  }\n"
    "  vec3 albedo = texel.a >= 0.4 ? texel.rgb : uColour;\n"
    // Glass: the sprite's own window pixels, pulled a little towards the glass's dark tint, with the sky's colour
    // on top by a Schlick fresnel at a grazing angle. The tint and the reflection are kept small on purpose: a
    // windscreen is one flat face, so it sits inside the fresnel's bright end all at once and the whole window
    // turns into the same pale slab the art never had — the sprite draws its windows dark, and that is what a car
    // in this street is supposed to look like. The level's light still shades it below (Shade), as the body is.
    // Glass per pixel: the faces the model builds as glass are glass, and the class map only turns a paint face into
    // glass where the sprite draws a dark window (a mesh that kept the screens inside its paint range). A bright
    // pixel over a glass face is not allowed to turn it back into paint: on the bodies whose plan rows under the
    // screen hold the radiator grille, that rule painted the grille straight onto the windscreen.
    "  bool glassFace = uGlass > 0.5;\n"
    "  if (planPaint && abs(normalize(vLocalNrm).y) >= 0.55)\n"
    "  {\n"
    "    vec4 cls = texture(uClassTex, spriteUv);\n"
    "    float texLum = dot(texel.rgb, vec3(0.299, 0.587, 0.114));\n"
    "    if (uGlass < 0.5 && cls.r > 0.5 && texLum < 0.32) { glassFace = true; }\n"
    "  }\n"
    "  if (glassFace)\n"
    "  {\n"
    // A screen is the glass material's own smoked tint on every face of it (the sprite's plan never goes on glass):
    // side windows have no art in a top-down sprite at all, and a screen that read the plan showed whatever rows of
    // the picture happened to project under it (a grille, a bumper, a headlight).
    "    albedo = uColour;\n"
    "    vec3 gn = normalize(vNrm);\n"
    "    if (dot(gn, uEye - vWorld) < 0.0) { gn = -gn; }\n" // the eye's side, as Shade does (the view is mirrored)
    "    vec3 viewDir = normalize(uEye - vWorld);\n"
    "    float ndv = max(dot(gn, viewDir), 0.0);\n"
    "    float fres = 0.05 + 0.95 * pow(1.0 - ndv, 4.0);\n"
    "    vec3 sky = mix(uSkyColour, mix(uSkyColour, vec3(1.0), 0.40), clamp(gn.z * 0.5 + 0.5, 0.0, 1.0));\n"
    "    albedo = mix(albedo * 0.90, sky, fres * 0.12);\n"
    "  }\n"
    // Cloth on a pedestrian: the sprite palette gives a body eight flat colours and a 16x18 pixel sprite cannot
    // hold a weave, so the fabric comes from the garment's own model space — a woven grain at two scales, the soft
    // folds of a hem and a sleeve, and the darkening a garment picks up near the ground. Model space, so the
    // pattern stays on the garment while the body walks, and the whole cloth is a touch darker than the poster
    // palette: a white T-shirt at full brightness turned into a lamp in the sun.
    "  if (uCloth > 0.001 && uCloth < 0.30)\n"
    "  {\n"
    // Hair: the palette gives one flat colour for a whole head, so the strands come from the surface — fine streaks
    // running down the head with broader clumps between them, a little lighter on the crown.
    "    vec3 p = vLocal;\n"
    "    float strand = 0.5 + 0.5 * sin(p.x * 1050.0 + sin(p.z * 360.0) * 2.2 + sin(p.y * 130.0));\n"
    "    float clump = 0.5 + 0.5 * sin(p.y * 260.0 + sin(p.x * 520.0) * 1.6);\n"
    "    float sheen = smoothstep(0.30, 0.44, p.y);\n"
    "    albedo *= mix(1.0, (0.80 + 0.36 * strand) * (0.86 + 0.20 * clump) + 0.10 * sheen, uCloth * 4.0);\n"
    "  }\n"
    "  if (uCloth > 0.30 && uCloth < 0.6)\n"
    "  {\n"
    // Skin: a fine grain of pores, the darker creases where flesh folds, and the cool tone a face takes away from the
    // light — the palette gives one flat colour for a whole face and neck, so the detail comes from the surface.
    "    vec3 p = vLocal;\n"
    "    float pore = fract(sin(dot(floor(p * vec3(520.0, 470.0, 520.0)), vec3(12.9898, 78.233, 37.719))) * 43758.5453);\n"
    "    float fold = 0.5 + 0.5 * sin(p.y * 42.0 + sin(p.x * 27.0) * 1.3);\n"
    "    float vein = 0.5 + 0.5 * sin(p.y * 17.0 + sin(p.z * 13.0) * 2.4);\n"
    "    float skin = (0.92 + 0.08 * pore) * mix(0.88, 1.0, fold) * (0.95 + 0.05 * vein);\n"
    "    albedo *= mix(1.0, skin, uCloth * 2.5);\n"
    "    albedo = mix(albedo, albedo * vec3(1.03, 0.99, 0.95), uCloth * 2.0);\n"
    "  }\n"
    "  if (uCloth >= 0.6)\n"
    "  {\n"
    "    vec3 p = vLocal;\n"
    "    float weave = 0.5 + 0.5 * sin(p.x * 430.0) * sin(p.y * 430.0 + sin(p.z * 210.0));\n"
    "    float cell = fract(sin(dot(floor(p * vec3(190.0, 175.0, 190.0)), vec3(12.9898, 78.233, 37.719))) * 43758.5453);\n"
    "    float fold = 0.5 + 0.5 * sin(p.y * 24.0 + sin(p.x * 17.0) * 1.7 + sin(p.z * 21.0) * 1.4);\n"
    // A garment is not one cloth: the panels differ a little (a sleeve darker than the back), the weave is coarse
    // enough to see on a 16 by 18 pixel sprite's model, and the collar and the hem carry a stitched seam.
    "    float panel = 0.5 + 0.5 * sin(p.z * 9.0 + p.x * 14.0);\n"
    "    float tone = mix(0.84, 1.0, fold) * (0.93 + 0.07 * cell) * (0.94 + 0.06 * weave) * (0.96 + 0.08 * panel);\n"
    "    float soil = mix(0.82, 1.0, smoothstep(0.0, 0.20, p.y));\n"
    // The hem and the collar: two thin darker stitching lines, at the bottom of the shirt and where it meets the neck.
    "    float seamLow = exp(-pow((p.y - 0.06) * 60.0, 2.0));\n"
    "    float seamHigh = exp(-pow((p.y - 0.30) * 46.0, 2.0));\n"
    "    float stitch = (seamLow + seamHigh) * (0.55 + 0.45 * step(0.5, fract(p.x * 150.0)));\n"
    "    tone *= 1.0 - 0.28 * stitch;\n"
    "    albedo *= mix(1.0, 0.90 * tone * soil, uCloth);\n"
    "  }\n"
    // An authored street object (the phone booth) has loose texels of its own, so its grime is procedural: a
    // blocky grain of small cells, vertical streaks running down from the hood, and the darkening a wall takes
    // where it meets the pavement and up under the lip. The same colours then read as painted metal, not a slab.
    "  if (uGrime > 0.5)\n"
    "  {\n"
    "    vec3 cell = floor(vLocal * vec3(120.0, 100.0, 120.0));\n"
    "    float grain = fract(sin(dot(cell, vec3(12.9898, 78.233, 37.719))) * 43758.5453);\n"
    "    vec3 col2 = floor(vLocal * vec3(95.0, 5.0, 95.0));\n"
    "    float streak = fract(sin(dot(col2, vec3(93.989, 67.345, 11.111))) * 24634.6345);\n"
    "    float grime = (0.84 + 0.18 * grain) * (1.0 - 0.32 * smoothstep(0.42, 1.0, streak));\n"
    "    float foot = mix(0.55, 1.0, smoothstep(0.0, 0.17, vLocal.y));\n"
    "    float lip = mix(0.80, 1.0, 1.0 - smoothstep(0.33, 0.50, vLocal.y));\n"
    "    albedo *= grime * foot * lip;\n"
    "  }\n"
    // A lens the game's own damage has already smashed: the lamp goes dark and loses its shine, where the car's
    // `mDamagedAreas` says so. Only the glass or lamp materials (the translucent ones) are touched.
    "  if (uLampBroken > 0.5) { albedo *= 0.16; }\n"
    // Damage, from the car's own health: the paint dulls and the bare metal shows through in scratches. World space,
    // so the scratches stay put on the body while the car turns, and the same pattern never repeats down a row of
    // identical cars (they stand at different places).
    "  if (uDamage > 0.01)\n"
    "  {\n"
    "    vec2 q = vec2(vWorld.x + vWorld.y * 0.6, vWorld.z * 2.3 - vWorld.y * 0.4) * 11.0;\n"
    "    float row = floor(q.y);\n"
    "    float seed = fract(sin(row * 12.9898) * 43758.5453);\n"
    "    float dash = step(0.86, fract(q.x * 0.55 + seed));\n"
    "    float lane = step(0.70, fract(row * 0.31 + seed * 3.0));\n"
    // Broken up along the row so a scratch reads as a score in the paint, not as a barcode down the whole body.
    "    float gap = step(0.45, fract(q.x * 0.13 + seed * 7.0));\n"
    "    float scratch = dash * lane * gap;\n"
    "    albedo = mix(albedo, albedo * 0.40 + vec3(0.24, 0.23, 0.21), scratch * uDamage * 0.80);\n"
    "    albedo *= mix(1.0, 0.80, uDamage);\n"
    // A badly damaged car is scorched: soot in big soft patches from the same world-space noise family, so the
    // burn marks stay on the body while it turns and never repeat down a row of parked cars.
    "    float burn = uDamage > 0.55 ? (uDamage - 0.55) / 0.45 : 0.0;\n"
    "    if (burn > 0.0)\n"
    "    {\n"
    "      vec2 b = vec2(vWorld.x * 3.1 + vWorld.z * 1.7, vWorld.y * 3.3 + vWorld.z * 2.9);\n"
    "      float soot = smoothstep(0.35, 0.75, sin(b.x) * 0.5 + 0.5) * (0.6 + 0.4 * sin(b.y * 1.7));\n"
    "      albedo = mix(albedo, vec3(0.075, 0.070, 0.066), clamp(soot * burn * 0.85, 0.0, 0.85));\n"
    "    }\n"
    "    // Cracked glass: the game's own `WindshieldDamage_4` bit (uCrack) smashes the windscreen — the sprite swaps to\n"
    "    // its broken-glass frame on that bit, so the model crazes the glass on the same hit and not on every dent.\n"
    "    if (uGlass > 0.5 && uCrack > 0.5)\n"
    "    {\n"
    // Two crossing families of thin fractures, each broken up so a line reads as a crack across the pane and not
    // as stripes painted over it; the glass underneath goes milky where it has been smashed.
    "      float ca = abs(sin(vLocal.x * 89.0 + sin(vLocal.z * 53.0) * 2.2 + vLocal.z * 23.0));\n"
    "      float cb = abs(sin(vLocal.z * 103.0 + sin(vLocal.x * 61.0) * 1.8 - vLocal.x * 31.0));\n"
    "      float gap = step(0.20, fract(vLocal.x * 9.0 + vLocal.z * 13.0));\n"
    "      float crack = max(smoothstep(0.9982, 0.9998, ca), smoothstep(0.9986, 0.9999, cb)) * gap;\n"
    "      float milk = 0.07 + 0.12 * (sin(vLocal.x * 19.0 + vLocal.z * 23.0) * 0.5 + 0.5);\n"
    "      albedo = mix(albedo, vec3(0.58, 0.61, 0.64), milk);\n"
    "      albedo = mix(albedo, vec3(0.84, 0.87, 0.90), crack * 0.85);\n"
    "    }\n"
    "  }\n"
    // The specular strength comes from the art: the bright pixels of the sprite (chrome, a lamp lens, a highlight the
    // artist painted) throw the sun back, the dark ones (rubber, the shade under the car) do not. A specular map
    // built from the sprite's own luminance — SceneSpecularMap in the shared shader core.
    "  float shine = SceneSpecularMap(texel.rgb, uSpecStrength);\n"
    "  vec3 lit = Shade(albedo, vNrm, vWorld, vec3(shine), uShininess, 1.0);\n"
    // The metallic sheen of a car's lacquer: the paint reflects the street it stands in — the sky above, the road
    // below and the sun as a sharp glint — tinted by the paint's own colour (a metal's reflection carries the
    // colour of the metal) and strongest at a grazing view, which is the Fresnel a metal shows. It is added to the
    // level's own light rather than replacing it, so the car keeps matching the sprite the street is drawn with.
    "  if (uMetal > 0.001 && uMetal < 3.5)\n"
    "  {\n"
    "    vec3 mn = normalize(vNrm);\n"
    "    if (dot(mn, uEye - vWorld) < 0.0) { mn = -mn; }\n"
    "    vec3 mview = normalize(uEye - vWorld);\n"
    "    vec3 mrefl = reflect(-mview, mn);\n"
    "    float mndv = max(dot(mn, mview), 0.0);\n"
    "    float mfres = 0.04 + 0.96 * pow(1.0 - mndv, 5.0);\n"
    // The sky the level is drawn under, fading to the dark of the street below the horizon.
    "    vec3 skyUp = mix(uSkyColour * 0.90, uSkyColour * 1.25 + vec3(0.04, 0.05, 0.07), clamp(mrefl.z, 0.0, 1.0));\n"
    "    vec3 ground = vec3(0.085, 0.082, 0.076);\n"
    "    vec3 env = mix(ground, skyUp, smoothstep(-0.10, 0.16, mrefl.z));\n"
    // The sun's own reflection: a tight lobe on the mirrored direction (the clear coat's gloss), only while the sun
    // is up and the panel faces it, plus a broad sheen over the sky.
    "    float sunLobe = pow(max(dot(mrefl, uSunDir), 0.0), 20.0) * uModern;\n"
    "    env += uSunColour * sunLobe * 1.10;\n"
    "    vec3 tinted = mix(vec3(1.0), albedo * 1.5 + vec3(0.08), 0.62);\n"
    // A metal's mirror term is strong at every angle (its F0 is close to 0.5-0.8, not the 0.04 of a dielectric),
    // and the Fresnel lifts it further at the grazing view: the panel reads as lacquered metal standing in daylight
    // without the paint's own colour being washed out (the sheen is tinted by it).
    "    lit += env * tinted * uMetal * (0.30 + 0.70 * mfres) * (0.55 + 0.45 * mndv);\n"
    "  }\n"
    // The sprite art of a pedestrian is drawn lit from above and its palette is the colour of that light, so the
    // body keeps most of it at any hour: the top of the head and the shoulders (the surfaces the sprite itself
    // shows) read as the art does, while the sides still shade with the level.
    "  if (uSelfLit > 0.001)\n"
    "  {\n"
    "    vec3 n = normalize(vNrm);\n"
    "    float up = clamp(n.z * 0.5 + 0.5, 0.0, 1.0);\n"
    "    lit = mix(lit, albedo * (0.80 + 0.30 * up), uSelfLit);\n"
    "  }\n"
    // A ringing phone's handset: the one surface that lights itself. The draw loop hands uGlow to the material the
    // object's handset slot names and zero to the rest of the booth, so the glow reads as the ringing handset and
    // not as a lit model.
    "  if (uGlow > 0.001)\n"
    "  {\n"
    "    float g = clamp(uGlow, 0.0, 1.0);\n"
    "    lit += uGlowColour * (0.55 + 0.45 * g) * g;\n"
    "  }\n"
    "  oColour = vec4(clamp(FogAndFade(lit, vWorld), 0.0, 1.0), uFade);\n"
    "}\n";

std::string WithIncludes(const char* body)
{
    std::string out(body);
    const size_t camera = out.find("CAMERA_GLSL");
    if (camera != std::string::npos)
    {
        out.replace(camera, strlen("CAMERA_GLSL"), PortPass3D::CameraGlsl());
    }
    const size_t light = out.find("LIGHT_GLSL");
    if (light != std::string::npos)
    {
        out.replace(light, strlen("LIGHT_GLSL"), PortShader::kLightGlsl);
    }
    const size_t lighting = out.find("LIGHTING_GLSL");
    if (lighting != std::string::npos)
    {
        out.replace(lighting, strlen("LIGHTING_GLSL"), PortPass3D::LightingGlsl());
    }
    // The lighting block's SCENE_CORE marker: the shared surface lighting both views run.
    out = PortScene::WithCore(out);
    return out;
}

// The sheet a model samples: cars and peds have one each; anything else is drawn with its material colour.
int SheetOf(int model)
{
    const PortModels3D::Model* pModel = PortModels3D::Get(model);
    if (!pModel)
    {
        return -1;
    }
    if (pModel->mKind == 0)
    {
        return 0;
    }
    if (pModel->mKind == 1)
    {
        return 1;
    }
    // Trees and shrubs: the leaf-cluster atlas the foliage cards cut their leaves out of. Faces with a negative u
    // (the trunk, the crown's inner mass) keep the material colour, as before.
    if (pModel->mKind == 4 || pModel->mKind == 5)
    {
        return 2;
    }
    return -1;
}

void BuildModel(const GLFuncs& gl, int model)
{
    if (model < 0 || static_cast<size_t>(model) >= sModels.size())
    {
        return;
    }
    GpuModel& gpu = sModels[static_cast<size_t>(model)];
    if (gpu.mBuilt || gpu.mFailed)
    {
        return;
    }
    const PortModels3D::Model* pModel = PortModels3D::Get(model);
    if (!pModel)
    {
        gpu.mFailed = true;
        return;
    }
    float boundMin[3] = {1e9f, 1e9f, 1e9f};
    float boundMax[3] = {-1e9f, -1e9f, -1e9f};
    bool haveBounds = false;
    for (size_t m = 0; m < pModel->mMeshes.size(); m++)
    {
        const PortModels3D::Mesh& mesh = pModel->mMeshes[m];
        if (mesh.mPos.empty() || mesh.mIdx.empty())
        {
            continue;
        }
        for (int a = 0; a < 3; a++)
        {
            if (mesh.mMin[a] < boundMin[a])
            {
                boundMin[a] = mesh.mMin[a];
            }
            if (mesh.mMax[a] > boundMax[a])
            {
                boundMax[a] = mesh.mMax[a];
            }
        }
        haveBounds = true;
        std::vector<Vertex> vertices(mesh.mPos.size() / 3);
        for (size_t v = 0; v < vertices.size(); v++)
        {
            Vertex& vertex = vertices[v];
            vertex.mPos[0] = mesh.mPos[v * 3 + 0];
            vertex.mPos[1] = mesh.mPos[v * 3 + 1];
            vertex.mPos[2] = mesh.mPos[v * 3 + 2];
            vertex.mNrm[0] = mesh.mNrm.size() > v * 3 + 2 ? mesh.mNrm[v * 3 + 0] : 0.0f;
            vertex.mNrm[1] = mesh.mNrm.size() > v * 3 + 2 ? mesh.mNrm[v * 3 + 1] : 0.0f;
            vertex.mNrm[2] = mesh.mNrm.size() > v * 3 + 2 ? mesh.mNrm[v * 3 + 2] : 1.0f;
            vertex.mUv[0] = mesh.mUv.size() > v * 2 + 1 ? mesh.mUv[v * 2 + 0] : 0.0f;
            vertex.mUv[1] = mesh.mUv.size() > v * 2 + 1 ? mesh.mUv[v * 2 + 1] : 0.0f;
            for (int k = 0; k < 4; k++)
            {
                const size_t index = v * 4 + k;
                vertex.mJoints[k] = mesh.mJoints.size() > index ? static_cast<float>(mesh.mJoints[index]) : -1.0f;
                vertex.mWeights[k] = mesh.mWeights.size() > index ? mesh.mWeights[index] : 0.0f;
            }
        }
        GpuMesh range;
        range.mMaterial = mesh.mMaterial;
        range.mIndexCount = static_cast<int>(mesh.mIdx.size());
        // A door panel: named car_paint_door_<n> by the builder, hinged at its own front edge on the side of the car
        // it sits on. Its bounds are the panel's, so the hinge is read off the mesh instead of being carried as a
        // number in the file.
        range.mDoor = -1;
        range.mDoorHinge[0] = 0.0f;
        range.mDoorHinge[1] = 0.0f;
        range.mDoorSide = 1.0f;
        range.mLift = 0;
        range.mTurret = 0;
        range.mTurretPivot[0] = 0.0f;
        range.mTurretPivot[1] = 0.0f;
        if (pModel->mKind == 0 && mesh.mMaterial >= 0 &&
            static_cast<size_t>(mesh.mMaterial) < pModel->mMaterials.size())
        {
            const PortModels3D::Material& material = pModel->mMaterials[static_cast<size_t>(mesh.mMaterial)];
            const char* pName = material.mName;
            if (pName && strstr(pName, "turret") != nullptr)
            {
                // A turret mesh: its own bounds centre is the fallback pivot; the base mesh (car_paint_turret) overrides
                // it for the whole assembly below.
                range.mTurret = 1;
                range.mTurretPivot[0] = (mesh.mMin[0] + mesh.mMax[0]) * 0.5f;
                range.mTurretPivot[1] = (mesh.mMin[2] + mesh.mMax[2]) * 0.5f;
            }
            if (pName && strstr(pName, "door_") != nullptr)
            {
                const char* pDigit = strstr(pName, "door_");
                range.mDoor = atoi(pDigit + 5);
                // The hinge is the panel's outer edge: the end farther from the car's centre line, whichever side
                // that is. A rear-facing leaf fills half the rear wall, from the centre line out to the flank, so its
                // bounds touch x = 0 on the inner side — the old test ("all of it left of the centre?") put the hinge
                // of the left leaf at the centre line as well, and the two leaves turned out as one flap about the
                // middle instead of two doors, each on its own outer edge.
                range.mDoorHinge[0] = fabsf(mesh.mMin[0]) > fabsf(mesh.mMax[0]) ? mesh.mMin[0] : mesh.mMax[0];
                // Which end of the panel it hangs on: the builder writes it as the material's `extras.hinge`
                // ("rear" for a bus's front door or a van's back doors, tools/doors.py measured them from the
                // sprite's own opening frames). Without it the front edge, as it always was.
                range.mDoorHinge[1] = material.mHinge == 1 ? mesh.mMax[2] : mesh.mMin[2];
                range.mDoorSide = range.mDoorHinge[0] < 0.0f ? -1.0f : 1.0f;
                // A door that lifts about the roof line (extras `swing = "up"`): its hinge is the top of the door, so
                // the second hinge coordinate is the panel's own top edge (the glass's, on the glass mesh) instead of
                // an end of it along the body.
                if (material.mLift)
                {
                    range.mLift = 1;
                    range.mDoorHinge[1] = mesh.mMax[1];
                    range.mDoorSide = 1.0f;
                }
            }
        }
        gl.glGenBuffers(1, &range.mVbo);
        gl.glBindBuffer(GL_ARRAY_BUFFER, range.mVbo);
        gl.glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(Vertex)), &vertices[0],
                        GL_STATIC_DRAW);
        gl.glGenBuffers(1, &range.mIbo);
        gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, range.mIbo);
        gl.glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(mesh.mIdx.size() * sizeof(uint32_t)),
                        &mesh.mIdx[0], GL_STATIC_DRAW);
        gpu.mMeshes.push_back(range);
    }
    // A door is several meshes (the painted panel and its window): they have to swing about ONE hinge — the outer
    // face of the painted panel — or the glass slides off the panel as the door opens. A van's back door has two
    // leaves, one on each side of the body: the sign of the hinge's x keeps them apart, so each swings about its own
    // outer edge, outwards.
    {
        float hingeX[8] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
        float hingeZ[8] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
        bool used[8] = {false, false, false, false, false, false, false, false};
        bool any = false;
        for (size_t m = 0; m < gpu.mMeshes.size(); m++)
        {
            const GpuMesh& mesh = gpu.mMeshes[m];
            if (mesh.mDoor < 0)
            {
                continue;
            }
            const int slot = (mesh.mDoor & 3) * 2 + (mesh.mDoorHinge[0] < 0.0f ? 0 : 1);
            if (!used[slot] || fabs(mesh.mDoorHinge[0]) > fabs(hingeX[slot]))
            {
                hingeX[slot] = mesh.mDoorHinge[0];
            }
            const PortModels3D::Material& material = pModel->mMaterials[mesh.mMaterial];
            // A lift door's hinge is the roof line: the highest point of the door (its glass top), not an end.
            const bool higher = material.mLift == 1 || material.mHinge == 1;
            if (!used[slot] || (higher ? mesh.mDoorHinge[1] > hingeZ[slot] : mesh.mDoorHinge[1] < hingeZ[slot]))
            {
                hingeZ[slot] = mesh.mDoorHinge[1];
            }
            used[slot] = true;
            any = true;
        }
        if (any)
        {
            for (size_t m = 0; m < gpu.mMeshes.size(); m++)
            {
                GpuMesh& mesh = gpu.mMeshes[m];
                if (mesh.mDoor < 0)
                {
                    continue;
                }
                const int slot = (mesh.mDoor & 3) * 2 + (mesh.mDoorHinge[0] < 0.0f ? 0 : 1);
                mesh.mDoorHinge[0] = hingeX[slot];
                mesh.mDoorHinge[1] = hingeZ[slot];
                mesh.mDoorSide = mesh.mLift ? 1.0f : (hingeX[slot] < 0.0f ? -1.0f : 1.0f);
            }
        }
    }
    // A turret is several meshes (the dome/base, the barrel, a beacon): they all turn about ONE pivot, the base
    // mesh's own centre (car_paint_turret), or the barrel orbits its own middle instead of the dome.
    {
        float pivot[2] = {0.0f, 0.0f};
        bool havePivot = false;
        for (size_t m = 0; m < gpu.mMeshes.size(); m++)
        {
            const GpuMesh& mesh = gpu.mMeshes[m];
            if (!mesh.mTurret || mesh.mMaterial < 0 ||
                static_cast<size_t>(mesh.mMaterial) >= pModel->mMaterials.size())
            {
                continue;
            }
            const char* pName = pModel->mMaterials[static_cast<size_t>(mesh.mMaterial)].mName;
            if (pName && strstr(pName, "paint_turret") != nullptr)
            {
                pivot[0] = mesh.mTurretPivot[0];
                pivot[1] = mesh.mTurretPivot[1];
                havePivot = true;
                break;
            }
        }
        if (havePivot)
        {
            for (size_t m = 0; m < gpu.mMeshes.size(); m++)
            {
                if (gpu.mMeshes[m].mTurret)
                {
                    gpu.mMeshes[m].mTurretPivot[0] = pivot[0];
                    gpu.mMeshes[m].mTurretPivot[1] = pivot[1];
                }
            }
        }
    }
    if (haveBounds)
    {
        // glTF is y-up; the vertex shader turns local (x, y, z) into the level's (x, -z, y) before scaling.
        const float cx = (boundMin[0] + boundMax[0]) * 0.5f;
        const float cy = (boundMin[1] + boundMax[1]) * 0.5f;
        const float cz = (boundMin[2] + boundMax[2]) * 0.5f;
        gpu.mCenter[0] = cx;
        gpu.mCenter[1] = -cz;
        gpu.mCenter[2] = cy;
        const float dx = boundMax[0] - boundMin[0];
        const float dy = boundMax[1] - boundMin[1];
        const float dz = boundMax[2] - boundMin[2];
        gpu.mRadius = 0.5f * sqrtf(dx * dx + dy * dy + dz * dz);
    }
    else
    {
        gpu.mCenter[0] = gpu.mCenter[1] = gpu.mCenter[2] = 0.0f;
        gpu.mRadius = 0.0f;
    }
    gpu.mBuilt = true;
}

const char* kSheetNames[3] = {"car.rgba", "ped.rgba", "veg.rgba"};

// The sheets live beside the models that were actually found, not at a fixed relative path: the addons folder can be
// the executable's, the game folder's or somewhere the player pointed REG2_3D_ADDONS at.
void SheetPaths(char paths[3][1024])
{
    const char* pAddons = PortModels3D::AddonsDirectory();
    for (int i = 0; i < 3; i++)
    {
        if (pAddons && pAddons[0])
        {
            snprintf(paths[i], 1024, "%s/atlases/%s", pAddons, kSheetNames[i]);
        }
        else
        {
            snprintf(paths[i], 1024, "./addons/atlases/%s", kSheetNames[i]);
        }
    }
}

// The models' own generated detail textures (tools/detail_textures.py -> assets/atlases/details.rgba).
void DetailPath(char path[1024])
{
    const char* pAddons = PortModels3D::AddonsDirectory();
    if (pAddons && pAddons[0])
    {
        snprintf(path, 1024, "%s/atlases/details.rgba", pAddons);
    }
    else
    {
        snprintf(path, 1024, "./addons/atlases/details.rgba");
    }
}

const char* const kSpriteAttributes[2] = {"aCorner", "aUv"};

const char* kSpriteVS =
    "in vec2 aCorner;\n"
    "in vec2 aUv;\n"
    "uniform vec3 uCentre;\n"
    "uniform vec2 uSize;\n"
    "uniform float uAngle;\n"
    "uniform float uShadowPass;\n"
    "uniform float uDamage;\n"
    "uniform float uLampBroken;\n"
    "uniform float uFlat;\n"
    "out vec2 vUv;\n"
    "out vec3 vWorld;\n"
    "CAMERA_GLSL"
    "LIGHT_GLSL"
    "void main()\n"
    "{\n"
    "  float c = cos(uAngle), s = sin(uAngle);\n"
    "  // The quad's +x is the art's right and +y its top (the UVs carry v=0 at the top row).\n"
    "  vec2 corner = vec2(aCorner.x * uSize.x, aCorner.y * uSize.y);\n"
    "  vec3 w;\n"
    // A card laid flat lies in the map plane in the depth passes too: a flat picture lifted off the floor (the crane's
    // art) has to throw the shadow of its own silhouette onto the ground, not the shadow of an upright card.
    "  vec2 onGround = vec2(corner.x * c - corner.y * s, -corner.x * s - corner.y * c);\n"
    "  if (uShadowPass > 0.5)\n"
    "  {\n"
    "    // A depth pass draws the card the colour pass shows: the camera-facing billboard, stood up in the camera's\n"
    "    // own right/up axes. It used to be an upright card at the sprite's own rotation (the card the top-down view\n"
    "    // casts), and the shadow then belonged to a picture standing at another angle than the one on screen: turned\n"
    "    // a quarter of a turn the shadow slid away from the object it was meant to be under (turn 265). A flat card\n"
    "    // (the crane's art, a decal) still lies on the ground and throws its silhouette straight down.\n"
    "    w = uFlat > 0.5 ? uCentre + vec3(onGround.x, onGround.y, 0.0)\n"
    "                    : uCentre + uRight * corner.x + uUp * corner.y;\n"
    "  }\n"
    "  else\n"
    "  {\n"
    "    // A decal on the ground: the game's own Sprite::Draw quad, turned in the map plane by the sprite's angle\n"
    "    // (x' = x cos + y sin, y' = -x sin - y cos in world xy — the map's y grows south, the art's top is -y).\n"
    "    // A billboard: the quad faces the camera, so the sprite is readable from wherever the view is. Straight\n"
    "    // above, the billboard plane IS the ground plane and the art turns in it exactly as the game's own sprite\n"
    "    // turns (Sprite::Draw / UpdateRotatedBoundingBox, world y down, so the screen-space angle is opposite).\n"
    "    // From the side the art stays upright: rolling it by the object's ground angle turned a phone booth\n"
    "    // standing 90 degrees in the map onto its side and its 180 into an upside-down card.\n"
    "    vec2 spun = vec2(corner.x * c - corner.y * s, corner.x * s + corner.y * c);\n"
    "    float down = clamp(-uFwd.z, 0.0, 1.0);\n"
    "    vec2 turn = mix(corner, spun, smoothstep(0.80, 0.95, down));\n"
    "    w = uFlat > 0.5 ? uCentre + vec3(onGround.x, onGround.y, 0.0)\n"
    "                    : uCentre + uRight * turn.x + uUp * turn.y;\n"
    "  }\n"
    "  vUv = aUv;\n"
    "  vWorld = w;\n"
    "  vec3 dir;\n"
    "  // The stand-in is a flat cut-out: it only has to be in the depth map, not to shade itself.\n"
    "  gl_Position = uShadowPass > 1.5 ? ProjectLamp(w) :\n"
    "                (uShadowPass > 0.5 ? ProjectLight(w) : ProjectWorld(w, dir));\n"
    "}\n";

const char* kSpriteFS =
    "in vec2 vUv;\n"
    "in vec3 vWorld;\n"
    "uniform float uReflectionClipOn;\n"
    "uniform float uReflectionClipZ;\n"
    "uniform sampler2D uSheet;\n"
    "uniform float uShadowPass;\n"
    "uniform float uEmissive;\n"
    "uniform float uDamage;\n"
    "uniform float uLampBroken;\n"
    "uniform vec4 uSpriteTint;\n"
    "uniform float uSpriteSoft;\n"
    "out vec4 oColour;\n"
    "LIGHTING_GLSL"
    "void main()\n"
    "{\n"
    "  {\n"
    "    vec3 gn = cross(dFdx(vWorld), dFdy(vWorld));\n"
    "    gFacetNormal = dot(gn, gn) > 1e-24 ? normalize(gn) : vec3(0.0, 0.0, 1.0);\n"
    "  }\n"
    "  if (uShadowPass > 0.5)\n"
    "  {\n"
    "    // The same cut-out the visible pass uses: a sprite shadow is the sprite's own silhouette, not the rectangle\n"
    "    // of its quad — a lamp post, a bin or a pick-up otherwise threw a solid box across the pavement.\n"
    "    if (texture(uSheet, vUv).a < 0.4) { discard; }\n"
    "    oColour = vec4(1.0);\n"
    "    return;\n"
    "  }\n"
    "  if (uReflectionClipOn > 0.5 && vWorld.z < uReflectionClipZ) { discard; }\n"
    "  vec4 texel = texture(uSheet, vUv);\n"
    "  // The port's own soft effect quads: a smooth alpha ramp tinted by the quad's colour (additive and unlit for\n"
    "  // fire/sparks/water, lit like the world for smoke) instead of the game sprite's hard cut-out.\n"
    "  if (uSpriteSoft > 0.5)\n"
    "  {\n"
    "    float a = texel.a * uSpriteTint.a;\n"
    "    if (a < 0.004) { discard; }\n"
    "    vec3 rgb = texel.rgb * uSpriteTint.rgb;\n"
    "    if (uEmissive > 0.5) { oColour = vec4(rgb, a); return; }\n"
    "    vec3 lit = Shade(rgb, vec3(0.0, 0.0, 1.0), vWorld, vec3(0.02), 24.0, 1.0);\n"
    "    oColour = vec4(clamp(FogAndFade(lit, vWorld), 0.0, 1.0), a);\n"
    "    return;\n"
    "  }\n"
    "  if (texel.a < 0.4) { discard; }\n"
    "  // A flame additive, unlit and un-fogged: its own art is already the fire's colour, and adding it over the\n"
    "  // frames behind it is what joins the particles into one stream instead of dark cut-out cards.\n"
    "  if (uEmissive > 0.5)\n"
    "  {\n"
    "    oColour = vec4(clamp(texel.rgb * 0.55, 0.0, 1.0), 1.0);\n"
    "    return;\n"
    "  }\n"
    "  // The art as it is, lit the way the tile underneath it is (Shade): a sprite stand-in belongs to the same\n"
    "  // picture as the ground it stands on, without any grade of its own.\n"
    "  vec3 lit = Shade(texel.rgb, vec3(0.0, 0.0, 1.0), vWorld, vec3(0.02), 24.0, 1.0);\n"
    "  oColour = vec4(clamp(FogAndFade(lit, vWorld), 0.0, 1.0), 1.0);\n"
    "}\n";

// A car's materials are painted from three colours read off the car sprite: the paint, the dark parts (tyres, glass,
// trim, the underbody) and the bright ones (chrome, the lamps, the rims).
int CarSlot(const char* pName)
{
    if (!pName)
    {
        return 0;
    }
    if (strstr(pName, "lamp_rear"))
    {
        return 3;
    }
    if (strstr(pName, "tyre") || strstr(pName, "underbody") || strstr(pName, "glass") || strstr(pName, "trim") ||
        strstr(pName, "bumper"))
    {
        return 1;
    }
    if (strstr(pName, "chrome") || strstr(pName, "lamp") || strstr(pName, "rim"))
    {
        return 2;
    }
    return 0;
}
} // namespace

// Which of the ped's colour slots a material name is: ped_shirt, ped_pants, ped_skin, ped_hair, ped_shoes,
// ped_sleeve, ped_vest, gear (belt, pouches, holster, gloves — one dark leather). -1 for anything else (a car's
// materials, a name the exporter invented). The sleeve variants, the skin arm, the boots, the cargo pockets and
// the vest's pouches all sit inside an earlier name: `ped_sleeve_short` is the sleeve's colour, `ped_skin_arm` the
// skin's, `ped_shoes_boot` the shoes'.
int PedSlot(const char* pName)
{
    if (!pName)
    {
        return -1;
    }
    static const char* kNames[8] = {"ped_shirt", "ped_pants", "ped_skin", "ped_hair",
                                    "ped_shoes", "ped_sleeve", "ped_vest", nullptr};
    for (int i = 0; i < 7; i++)
    {
        if (strstr(pName, kNames[i]) != nullptr)
        {
            return i;
        }
    }
    static const char* kGear[4] = {"ped_belt", "ped_pouch", "ped_holster", "ped_gloves"};
    for (int i = 0; i < 4; i++)
    {
        if (strstr(pName, kGear[i]) != nullptr)
        {
            return 7;
        }
    }
    return -1;
}

// Whether the pedestrian's body wears the garment layer a material names: the model carries every layer
// (tools/blender/build_ped.py) and the outfit of the look (Instance::mOutfit, port/src/ped_looks.hpp) picks the ones
// this body wears. Without the outfit (a naked test body) the plain long-sleeved one is drawn, as before the layers.
bool PedWears(const Instance& instance, const char* pName)
{
    if (!pName)
    {
        return true;
    }
    const unsigned int outfit = instance.mOutfit;
    if (strstr(pName, "ped_sleeve_long") != nullptr)
    {
        return (outfit & (kPedShortSleeves | kPedBareArms)) == 0u;
    }
    if (strstr(pName, "ped_sleeve_short") != nullptr)
    {
        return (outfit & kPedShortSleeves) != 0u;
    }
    if (strstr(pName, "ped_vest") != nullptr)
    {
        return (outfit & kPedVest) != 0u;
    }
    if (strstr(pName, "ped_gloves") != nullptr)
    {
        return (outfit & kPedGloves) != 0u;
    }
    if (strstr(pName, "ped_pouch") != nullptr || strstr(pName, "ped_holster") != nullptr)
    {
        return (outfit & kPedDutyBelt) != 0u;
    }
    if (strstr(pName, "ped_pants_pocket") != nullptr)
    {
        return (outfit & kPedCargoPants) != 0u;
    }
    if (strstr(pName, "ped_shoes_boot") != nullptr)
    {
        return (outfit & kPedBoots) != 0u;
    }
    if (strstr(pName, "ped_shoes_low") != nullptr)
    {
        return (outfit & kPedBoots) == 0u;
    }
    return true;
}

// Which of an authored object's sampled colours a material takes: the phone booth's frame is the phone's gang colour
// (0), its handset the ringing colour (3); a traffic light's lit lens is the lamp colour (2). -1 for the fixed
// materials (glass, phone body, keypad, sign, the traffic housing and its three unlit lenses).
int ObjSlot(const char* pName)
{
    if (!pName)
    {
        return -1;
    }
    if (strstr(pName, "traffic_lamp"))
    {
        return 2;
    }
    if (strstr(pName, "frame"))
    {
        return 0;
    }
    if (strstr(pName, "handset"))
    {
        return 3;
    }
    return -1;
}

// Which of the ped model's three face shapes a material belongs to: the skull and the lips of each shape are
// ped_skin_f0..2 / ped_lip_f0..2, and everything else on the head (the eyes, the brows, the ears) and the body is
// shared. -1 for a material that is not part of a shape.
int FaceShape(const char* pName)
{
    if (!pName)
    {
        return -1;
    }
    const size_t n = strlen(pName);
    if (n >= 3 && pName[n - 3] == '_' && pName[n - 2] == 'f' && pName[n - 1] >= '0' && pName[n - 1] <= '2')
    {
        return pName[n - 1] - '0';
    }
    return -1;
}

void SetClock(float seconds)
{
    sClock = seconds;
}

void Clear()
{
    sDbgUploads = 0;
    sDbgPlanMs = 0.0;
    sInstances.clear();
    sEffects.clear();
}

void AddEffect(int slot, float x, float y, float z, float width, float height, float angle, const float colour[4],
               bool additive, bool flat, bool noDepth)
{
    if (slot < 0 || slot >= kEffectSlots || sEffects.size() >= 4096u)
    {
        return;
    }
    EffectQuad e;
    e.mSlot = slot;
    e.mX = x;
    e.mY = y;
    e.mZ = z;
    e.mW = width;
    e.mH = height;
    e.mAngle = angle;
    for (int i = 0; i < 4; i++)
    {
        e.mColour[i] = colour[i];
    }
    e.mAdditive = additive;
    e.mFlat = flat;
    e.mNoDepth = noDepth;
    sEffects.push_back(e);
}

namespace
{
// Procedural soft particle textures (RGBA, top row first), one per effect slot: 0 smoke puff, 1 fire blob,
// 2 spark, 3 water spray, 4 explosion flash, 5 spent casing. The art is the shape and the alpha ramp; the colour
// comes from the quad's own tint.
unsigned int EffectHash(unsigned int x, unsigned int y)
{
    unsigned int h = x * 374761393u + y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

float EffectNoise(float x, float y)
{
    const int ix = static_cast<int>(floorf(x));
    const int iy = static_cast<int>(floorf(y));
    const float fx = x - static_cast<float>(ix);
    const float fy = y - static_cast<float>(iy);
    const float sx = fx * fx * (3.0f - 2.0f * fx);
    const float sy = fy * fy * (3.0f - 2.0f * fy);
    const auto h = [](int a, int b) {
        return static_cast<float>(EffectHash(static_cast<unsigned int>(a + 64), static_cast<unsigned int>(b + 64)) &
                                  0xFFFFu) / 65535.0f;
    };
    const float v0 = h(ix, iy) + (h(ix + 1, iy) - h(ix, iy)) * sx;
    const float v1 = h(ix, iy + 1) + (h(ix + 1, iy + 1) - h(ix, iy + 1)) * sx;
    return v0 + (v1 - v0) * sy;
}

void MakeEffectPixels(int slot, unsigned int* pOut, int w, int h)
{
    const auto c01 = [](float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); };
    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            const float nx = (static_cast<float>(x) + 0.5f) / static_cast<float>(w) * 2.0f - 1.0f;
            const float ny = (static_cast<float>(y) + 0.5f) / static_cast<float>(h) * 2.0f - 1.0f;
            const float r = sqrtf(nx * nx + ny * ny);
            float a = 0.0f;
            float rgb[3] = {1.0f, 1.0f, 1.0f};
            if (slot == 0)
            {
                // Smoke: a lumpy puff — the radial falloff broken up by slow noise, so it is not a perfect disc.
                const float n = 0.55f * EffectNoise(nx * 2.2f + 3.0f, ny * 2.2f + 7.0f) +
                                0.45f * EffectNoise(nx * 4.1f + 11.0f, ny * 4.1f + 2.0f);
                a = c01(1.0f - r * 0.95f);
                a = powf(a, 1.35f) * (0.45f + 0.75f * n);
            }
            else if (slot == 1)
            {
                // Fire: a hot core shading orange and red to the edge.
                const float t = c01(1.0f - r * 1.08f);
                const float n = EffectNoise(nx * 3.0f + 1.0f, ny * 3.0f + 5.0f);
                a = powf(t, 1.15f) * (0.72f + 0.4f * n);
                const float core = powf(t, 2.4f);
                rgb[0] = 1.0f;
                rgb[1] = 0.22f + 0.72f * core;
                rgb[2] = 0.04f + 0.80f * core * core;
            }
            else if (slot == 2)
            {
                a = powf(c01(1.0f - r * 1.45f), 2.4f);
            }
            else if (slot == 3)
            {
                // Water: a bright soft droplet cluster with a little internal noise.
                const float n = EffectNoise(nx * 5.0f + 9.0f, ny * 5.0f + 4.0f);
                a = powf(c01(1.0f - r * 1.02f), 1.25f) * (0.62f + 0.42f * n);
                rgb[2] = 1.0f;
            }
            else if (slot == 4)
            {
                // Flash: a bright core with six soft rays.
                const float ang = atan2f(ny, nx);
                const float rays = 0.78f + 0.22f * cosf(ang * 6.0f);
                const float t = c01(1.0f - r * 1.12f);
                a = powf(t, 1.4f) * rays;
                rgb[1] = 0.72f + 0.28f * t;
                rgb[2] = 0.35f + 0.55f * t * t;
            }
            else
            {
                // A spent casing: a capsule along x, shaded top to bottom, its mouth open and dark at the +x end.
                const float ax = fabsf(nx);
                float radius = 0.52f;
                if (ax > 0.46f)
                {
                    const float d = (ax - 0.46f) / 0.54f;
                    radius = 0.52f * sqrtf(c01(1.0f - d * d));
                }
                const float lit = 0.26f + 0.80f * sqrtf(c01(1.0f - (ny / 0.52f) * (ny / 0.52f))) - 0.38f * ny;
                float shade = c01(lit);
                if (nx > 0.70f && fabsf(ny) < 0.26f)
                {
                    shade *= 0.35f; // the open end
                }
                else if (ax > 0.86f)
                {
                    shade *= 0.80f; // the rim
                }
                rgb[0] = rgb[1] = rgb[2] = shade;
                a = c01((radius - fabsf(ny)) * 10.0f) * c01((1.0f - ax) * 24.0f);
            }
            a = c01(a);
            const unsigned int alpha = static_cast<unsigned int>(a * 255.0f + 0.5f);
            pOut[y * w + x] = (alpha << 24) | (static_cast<unsigned int>(c01(rgb[2]) * 255.0f + 0.5f) << 16) |
                              (static_cast<unsigned int>(c01(rgb[1]) * 255.0f + 0.5f) << 8) |
                              static_cast<unsigned int>(c01(rgb[0]) * 255.0f + 0.5f);
        }
    }
}

void EnsureEffectTextures(const GLFuncs& gl)
{
    // A fresh function table means a new GPU context (a level change): the old names are gone with it.
    static const GLFuncs* sOwner;
    if (sOwner != &gl)
    {
        sOwner = &gl;
        for (int i = 0; i < kEffectSlots; i++)
        {
            sEffectTex[i] = 0;
        }
    }
    const int kSize = 64;
    static unsigned int sPixels[kSize * kSize];
    for (int slot = 0; slot < kEffectSlots; slot++)
    {
        if (sEffectTex[slot])
        {
            continue;
        }
        MakeEffectPixels(slot, sPixels, kSize, kSize);
        gl.glGenTextures(1, &sEffectTex[slot]);
        gl.glBindTexture(GL_TEXTURE_2D, sEffectTex[slot]);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kSize, kSize, 0, GL_RGBA, GL_UNSIGNED_BYTE, sPixels);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
}
} // namespace

void Add(int model, float x, float y, float z, float scale, float angle, bool alwaysDrawn)
{
    Instance instance;
    instance.mModel = model;
    instance.mX = x;
    instance.mY = y;
    instance.mZ = z;
    instance.mScale = scale;
    instance.mAngle = angle;
    instance.mAlwaysDrawn = alwaysDrawn;
    instance.mHasColours = false;
    instance.mOutfit = 0u;
    instance.mHasCarColours = false;
    instance.mSpriteKey = nullptr;
    instance.mSpriteShadow = true;
    instance.mHair = 0;
    instance.mBeard = 0;
    instance.mFace = 0;
    instance.mWeaponModel = -1;
    instance.mSpriteWidth = 0.0f;
    instance.mSpriteHeight = 0.0f;
    instance.mFlat = false;
    instance.mFlame = false;
    instance.mProne = false;
    instance.mFall = 1.0f;
    instance.mProneDir = 0;
    instance.mPronePose = 0;
    instance.mPlanKey = nullptr;
    instance.mPlanWidth = 0.0f;
    instance.mPlanHeight = 0.0f;
    instance.mDamage = 0.0f;
    instance.mWreck = 0.0f;
    instance.mDamageBits = 0u;
    for (int d = 0; d < 4; d++)
    {
        instance.mDoors[d] = 0.0f;
    }
    instance.mHair = 0;
    instance.mWalkPhase = 0.0f;
    instance.mWalkSwing = 0.0f;
    instance.mWalkRun = 0.0f;
    instance.mJump = 0.0f;
    instance.mVault = false;
    instance.mWeapon = 0.0f;
    instance.mAttack = 0.0f;
    instance.mPunch = -1.0f;
    instance.mRecoil = 0.0f;
    instance.mSmoke = 0.0f;
    instance.mGlow = 0.0f;
    instance.mClimb = 0;
    instance.mClimbT = 0.0f;
    instance.mShock = 0.0f;
    instance.mSiren = false;
    instance.mLampFront = 0.0f;
    instance.mLampRear = 0.0f;
    instance.mTurretAngle = 0.0f;
    instance.mTilt[0] = 0.0f;
    instance.mTilt[1] = 0.0f;
    sInstances.push_back(instance);
}

void AddPed(int model, float x, float y, float z, float scale, float angle, const float colours[8][3])
{
    Add(model, x, y, z, scale, angle);
    sInstances.back().mHasColours = true;
    memcpy(sInstances.back().mColours, colours, sizeof(sInstances.back().mColours));
}

void AddPed(int model, float x, float y, float z, float scale, float angle, const float colours[8][3],
            float walkPhase, float walkSwing)
{
    AddPed(model, x, y, z, scale, angle, colours);
    sInstances.back().mWalkPhase = walkPhase;
    sInstances.back().mWalkSwing = walkSwing;
}

void AddPed(int model, float x, float y, float z, float scale, float angle, const float colours[8][3],
            float walkPhase, float walkSwing, float jump, bool vault, float weapon, float attack, int hair,
            int beard, int face, float punch, float recoil, unsigned int outfit, float smoke, float walkRun,
            int weaponModel, int climb, float climbT, float shock)
{
    AddPed(model, x, y, z, scale, angle, colours, walkPhase, walkSwing);
    sInstances.back().mWalkRun = walkRun;
    sInstances.back().mClimb = climb;
    sInstances.back().mClimbT = climbT < 0.0f ? 0.0f : (climbT > 1.0f ? 1.0f : climbT);
    sInstances.back().mShock = shock < 0.0f ? 0.0f : (shock > 1.0f ? 1.0f : shock);
    sInstances.back().mOutfit = outfit;
    sInstances.back().mSmoke = smoke < 0.0f ? 0.0f : (smoke > 1.0f ? 1.0f : smoke);
    sInstances.back().mJump = jump > 0.0f ? jump : 0.0f;
    sInstances.back().mVault = vault;
    sInstances.back().mWeapon = weapon;
    sInstances.back().mAttack = attack;
    sInstances.back().mPunch = punch;
    sInstances.back().mRecoil = recoil;
    // Nine cuts in the ped model (ped_hair_0..8, tools/blender/build_ped.py): short crop, long, cap, buzz, afro,
    // tail, mohawk, watch cap, mop. An instance wears exactly one of them.
    sInstances.back().mHair = ((hair % 9) + 9) % 9;
    sInstances.back().mBeard = ((beard % 4) + 4) % 4;
    // Three face shapes (tools/blender/build_ped.py): jaw, chin, nose and mouth differ, the eyes and the hair do not.
    sInstances.back().mFace = ((face % 3) + 3) % 3;
    sInstances.back().mWeaponModel = weaponModel;
}

void AddPedLying(int model, float x, float y, float z, float scale, float angle, const float colours[8][3],
                 float fall, unsigned int outfit, int dir, int pose)
{
    AddPed(model, x, y, z, scale, angle, colours);
    sInstances.back().mOutfit = outfit;
    sInstances.back().mProne = true;
    sInstances.back().mFall = fall < 0.0f ? 0.0f : (fall > 1.0f ? 1.0f : fall);
    sInstances.back().mProneDir = dir ? 1 : 0;
    sInstances.back().mPronePose = pose ? 1 : 0;
}

void AddObject(int model, float x, float y, float z, float scale, float angle, const float colours[4][3],
               float glow)
{
    Add(model, x, y, z, scale, angle);
    sInstances.back().mGlow = glow < 0.0f ? 0.0f : (glow > 1.0f ? 1.0f : glow);
    sInstances.back().mHasColours = true;
    for (int i = 0; i < 8; i++)
    {
        for (int c = 0; c < 3; c++)
        {
            sInstances.back().mColours[i][c] = i < 4 ? colours[i][c] : 0.7f;
        }
    }
}

void AddCar(int model, float x, float y, float z, float scale, float angle, const float colours[4][3])
{
    Add(model, x, y, z, scale, angle);
    sInstances.back().mHasCarColours = true;
    memcpy(sInstances.back().mCarColours, colours, sizeof(sInstances.back().mCarColours));
}

void AddCar(int model, float x, float y, float z, float scale, float angle, const float colours[4][3],
            const void* pTexture)
{
    AddCar(model, x, y, z, scale, angle, colours);
    sInstances.back().mPlanKey = pTexture;
}

void AddCar(int model, float x, float y, float z, float scale, float angle, const float colours[4][3],
            const void* pTexture, float damage)
{
    AddCar(model, x, y, z, scale, angle, colours, pTexture);
    sInstances.back().mDamage = damage < 0.0f ? 0.0f : (damage > 1.0f ? 1.0f : damage);
}

void AddCar(int model, float x, float y, float z, float scale, float angle, const float colours[4][3],
            const void* pTexture, float damage, unsigned int damageBits)
{
    AddCar(model, x, y, z, scale, angle, colours, pTexture, damage);
    sInstances.back().mDamageBits = damageBits;
}

void AddCar(int model, float x, float y, float z, float scale, float angle, const float colours[4][3],
            const void* pTexture, float damage, unsigned int damageBits, float planWidth, float planHeight,
            const float* pDoors, bool siren, float turret, float lampFront, float lampRear, float wreck)
{
    AddCar(model, x, y, z, scale, angle, colours, pTexture, damage, damageBits);
    sInstances.back().mPlanWidth = planWidth;
    sInstances.back().mWreck = wreck < 0.0f ? 0.0f : (wreck > 1.0f ? 1.0f : wreck);
    sInstances.back().mPlanHeight = planHeight;
    sInstances.back().mSiren = siren;
    sInstances.back().mTurretAngle = turret;
    sInstances.back().mLampFront = lampFront;
    sInstances.back().mLampRear = lampRear;
    if (pDoors)
    {
        for (int d = 0; d < 4; d++)
        {
            const float open = pDoors[d];
            sInstances.back().mDoors[d] = open < 0.0f ? 0.0f : (open > 1.0f ? 1.0f : open);
        }
    }
}

void AddCarTilt(float pitch, float roll)
{
    if (sInstances.empty())
    {
        return;
    }
    sInstances.back().mTilt[0] = pitch;
    sInstances.back().mTilt[1] = roll;
}

void SetSpriteLoader(SpriteLoader pLoader)
{
    sSpriteLoader = pLoader;
}

void SetSpritesInsteadOfModels(bool on)
{
    sSpritesInstead = on;
}

bool SpritesInsteadOfModels()
{
    return sSpritesInstead;
}

void AddSprite(const void* pTexture, float x, float y, float z, float width, float height, float angle,
               bool castsShadow)
{
    Instance instance;
    instance.mModel = -1;
    instance.mX = x;
    instance.mY = y;
    instance.mZ = z + height * 0.5f;
    instance.mScale = 1.0f;
    instance.mAngle = angle;
    instance.mHasColours = false;
    instance.mHasCarColours = false;
    instance.mSpriteKey = pTexture;
    instance.mSpriteWidth = width;
    instance.mSpriteHeight = height;
    instance.mSpriteShadow = castsShadow;
    instance.mFlat = false;
    instance.mFlame = false;
    instance.mProne = false;
    instance.mFall = 1.0f;
    instance.mProneDir = 0;
    instance.mPronePose = 0;
    instance.mPlanKey = nullptr;
    instance.mDamage = 0.0f;
    instance.mWreck = 0.0f;
    instance.mDamageBits = 0u;
    for (int d = 0; d < 4; d++)
    {
        instance.mDoors[d] = 0.0f;
    }
    instance.mHair = 0;
    instance.mWalkPhase = 0.0f;
    instance.mWalkSwing = 0.0f;
    instance.mWalkRun = 0.0f;
    instance.mJump = 0.0f;
    instance.mVault = false;
    instance.mWeapon = 0.0f;
    instance.mAttack = 0.0f;
    instance.mPunch = -1.0f;
    instance.mRecoil = 0.0f;
    instance.mSmoke = 0.0f;
    sInstances.push_back(instance);
}

void AddFlatSprite(const void* pTexture, float x, float y, float z, float width, float height, float angle,
                   bool castsShadow)
{
    Instance instance;
    instance.mModel = -1;
    instance.mX = x;
    instance.mY = y;
    // A hair above the floor: flat on it, the decal would fight the ground for the same pixels.
    instance.mZ = z + 0.02f;
    instance.mScale = 1.0f;
    instance.mAngle = angle;
    instance.mHasColours = false;
    instance.mHasCarColours = false;
    instance.mSpriteKey = pTexture;
    instance.mSpriteWidth = width;
    instance.mSpriteHeight = height;
    instance.mSpriteShadow = castsShadow;
    instance.mFlat = true;
    instance.mFlame = false;
    instance.mProne = false;
    instance.mFall = 1.0f;
    instance.mProneDir = 0;
    instance.mPronePose = 0;
    instance.mPlanKey = nullptr;
    instance.mDamage = 0.0f;
    instance.mWreck = 0.0f;
    instance.mDamageBits = 0u;
    for (int d = 0; d < 4; d++)
    {
        instance.mDoors[d] = 0.0f;
    }
    instance.mHair = 0;
    instance.mWalkPhase = 0.0f;
    instance.mWalkSwing = 0.0f;
    instance.mWalkRun = 0.0f;
    instance.mJump = 0.0f;
    instance.mVault = false;
    instance.mWeapon = 0.0f;
    instance.mAttack = 0.0f;
    instance.mPunch = -1.0f;
    instance.mRecoil = 0.0f;
    instance.mSmoke = 0.0f;
    sInstances.push_back(instance);
}

void AddRoofSprite(const void* pTexture, float x, float y, float z, float width, float height, float angle)
{
    Instance instance;
    instance.mModel = -1;
    instance.mX = x;
    instance.mY = y;
    // The caller has already lifted the roof surface by a few millimetres.
    instance.mZ = z;
    instance.mScale = 1.0f;
    instance.mAngle = angle;
    instance.mHasColours = false;
    instance.mHasCarColours = false;
    instance.mSpriteKey = pTexture;
    instance.mSpriteWidth = width;
    instance.mSpriteHeight = height;
    instance.mSpriteShadow = false;
    instance.mFlat = true;
    instance.mFlame = false;
    instance.mProne = false;
    instance.mFall = 1.0f;
    instance.mProneDir = 0;
    instance.mPronePose = 0;
    instance.mPlanKey = nullptr;
    instance.mPlanWidth = 0.0f;
    instance.mPlanHeight = 0.0f;
    instance.mDamage = 0.0f;
    instance.mWreck = 0.0f;
    instance.mDamageBits = 0u;
    for (int d = 0; d < 4; d++)
    {
        instance.mDoors[d] = 0.0f;
    }
    instance.mHair = 0;
    instance.mWalkPhase = 0.0f;
    instance.mWalkSwing = 0.0f;
    instance.mWalkRun = 0.0f;
    instance.mJump = 0.0f;
    instance.mVault = false;
    instance.mWeapon = 0.0f;
    instance.mAttack = 0.0f;
    instance.mPunch = -1.0f;
    instance.mRecoil = 0.0f;
    instance.mSmoke = 0.0f;
    instance.mGlow = 0.0f;
    instance.mBeard = 0;
    instance.mFace = 0;
    sInstances.push_back(instance);
}

void AddFlame(const void* pTexture, float x, float y, float z, float width, float height, float angle)
{
    Instance instance;
    instance.mModel = -1;
    instance.mX = x;
    instance.mY = y;
    instance.mZ = z + height * 0.5f;
    instance.mScale = 1.0f;
    instance.mAngle = angle;
    instance.mHasColours = false;
    instance.mHasCarColours = false;
    instance.mSpriteKey = pTexture;
    instance.mSpriteWidth = width;
    instance.mSpriteHeight = height;
    instance.mSpriteShadow = false;
    instance.mFlat = false;
    instance.mFlame = true;
    instance.mProne = false;
    instance.mFall = 1.0f;
    instance.mProneDir = 0;
    instance.mPronePose = 0;
    instance.mPlanKey = nullptr;
    instance.mPlanWidth = 0.0f;
    instance.mPlanHeight = 0.0f;
    instance.mDamage = 0.0f;
    instance.mWreck = 0.0f;
    instance.mDamageBits = 0u;
    for (int d = 0; d < 4; d++)
    {
        instance.mDoors[d] = 0.0f;
    }
    instance.mHair = 0;
    instance.mWalkPhase = 0.0f;
    instance.mWalkSwing = 0.0f;
    instance.mWalkRun = 0.0f;
    instance.mJump = 0.0f;
    instance.mVault = false;
    instance.mWeapon = 0.0f;
    instance.mAttack = 0.0f;
    instance.mPunch = -1.0f;
    instance.mRecoil = 0.0f;
    instance.mSmoke = 0.0f;
    instance.mGlow = 0.0f;
    instance.mBeard = 0;
    instance.mFace = 0;
    sInstances.push_back(instance);
}

int DbgUploads()
{
    return sDbgUploads;
}

double DbgPlanMs()
{
    return sDbgPlanMs;
}

int Count()
{
    return static_cast<int>(sInstances.size());
}

int CarCount()
{
    int count = 0;
    for (size_t i = 0; i < sInstances.size(); i++)
    {
        if (sInstances[i].mHasCarColours && !sInstances[i].mSpriteKey)
        {
            count++;
        }
    }
    return count;
}

unsigned int ShadowCasterHash(float x, float y, float z, float reach)
{
    unsigned int h = 2166136261u;
    const auto mix = [&h](unsigned int v) {
        h ^= v;
        h *= 16777619u;
    };
    const auto mixf = [&mix](float v) {
        mix(static_cast<unsigned int>(static_cast<int>(lroundf(v * 64.0f))));
    };
    // Three cells of slack around the lamp's reach: a car is several cells long and its centre can sit outside the
    // reach while its nose is inside the pool.
    const float pad = reach + 3.0f;
    const float pad2 = pad * pad;
    for (size_t i = 0; i < sInstances.size(); i++)
    {
        const Instance& instance = sInstances[i];
        const float dx = instance.mX - x;
        const float dy = instance.mY - y;
        const float dz = instance.mZ - z;
        if (dx * dx + dy * dy + dz * dz > pad2)
        {
            continue;
        }
        mix(static_cast<unsigned int>(instance.mModel));
        mixf(instance.mX);
        mixf(instance.mY);
        mixf(instance.mZ);
        mixf(instance.mScale);
        mixf(instance.mAngle);
        mix(instance.mOutfit);
        mix(instance.mProne ? 1u : 0u);
        mixf(instance.mFall);
        mix(static_cast<unsigned int>(instance.mProneDir));
        mix(static_cast<unsigned int>(instance.mPronePose));
        mixf(instance.mWalkPhase);
        mixf(instance.mWalkSwing);
        mixf(instance.mWalkRun);
        mixf(instance.mJump);
        mix(instance.mVault ? 1u : 0u);
        mixf(instance.mWeapon);
        mixf(instance.mAttack);
        mixf(instance.mPunch);
        mixf(instance.mRecoil);
        mixf(instance.mSmoke);
        mixf(instance.mDamage);
        mixf(instance.mTurretAngle);
        for (int d = 0; d < 4; d++)
        {
            mixf(instance.mDoors[d]);
        }
        mix(static_cast<unsigned int>(instance.mHair));
        mix(static_cast<unsigned int>(instance.mBeard));
        mix(static_cast<unsigned int>(instance.mFace));
        mix(instance.mSpriteShadow ? 1u : 0u);
        mix(instance.mFlat ? 1u : 0u);
        if (instance.mSpriteKey)
        {
            mixf(instance.mSpriteWidth);
            mixf(instance.mSpriteHeight);
            mix(static_cast<unsigned int>(reinterpret_cast<uintptr_t>(instance.mSpriteKey) & 0xffffffffu));
        }
        mix(0x9e3779b9u);
    }
    return h;
}

bool CarAt(int index, float* pX, float* pY, float* pZ, float* pAngle)
{
    for (size_t i = 0; i < sInstances.size(); i++)
    {
        const Instance& instance = sInstances[i];
        if (!instance.mHasCarColours || instance.mSpriteKey)
        {
            continue;
        }
        if (index-- == 0)
        {
            *pX = instance.mX;
            *pY = instance.mY;
            *pZ = instance.mZ;
            *pAngle = instance.mAngle;
            return true;
        }
    }
    return false;
}

bool Ready()
{
    return sReady;
}

bool SpritesReady()
{
    return sSpriteProgram != 0;
}

bool Ensure(const GLFuncs& gl)
{
    if (sReady)
    {
        return true;
    }
    if (sFailed)
    {
        return false;
    }
    const char* pVersion = reinterpret_cast<const char*>(gl.glGetString(GL_VERSION));
    const bool es = pVersion && strncmp(pVersion, "OpenGL ES", 9) == 0;

    // The sprites are built first and on their own: without a model in the addons they are what stands in for the
    // game's sprite layer, so a missing model must not take the stand-ins down with it. Built once: Ensure may be
    // called again when the addons arrive later (the top-down sun pass asks for the draw before the first PresentTpp
    // has read the model folder, and that call must not mark the whole draw ready without a model program).
    if (sSpriteProgram == 0)
    {
        const std::string spriteVs = WithIncludes(kSpriteVS);
        const std::string spriteFs = WithIncludes(kSpriteFS);
        const PortShader::Program sprites = PortShader::BuildWithAttributes(
            gl, es, spriteVs.c_str(), spriteFs.c_str(), "render3d/sprites", kSpriteAttributes, 2);
        if (!sprites.mOk)
        {
            sFailed = true;
            return false;
        }
        sSpriteProgram = sprites.mId;
        sSpriteCentre = PortShader::Uniform(gl, sprites, "uCentre");
        sSpriteSize = PortShader::Uniform(gl, sprites, "uSize");
        sSpriteAngle = PortShader::Uniform(gl, sprites, "uAngle");
        sSpriteFlat = PortShader::Uniform(gl, sprites, "uFlat");
        sSpriteSheet = PortShader::Uniform(gl, sprites, "uSheet");
        sSpriteShadowPass = PortShader::Uniform(gl, sprites, "uShadowPass");
        sSpriteEmissive = PortShader::Uniform(gl, sprites, "uEmissive");
        sSpriteTint = PortShader::Uniform(gl, sprites, "uSpriteTint");
        sSpriteSoft = PortShader::Uniform(gl, sprites, "uSpriteSoft");
        sSpriteReflectionClipOn = PortShader::Uniform(gl, sprites, "uReflectionClipOn");
        sSpriteReflectionClipZ = PortShader::Uniform(gl, sprites, "uReflectionClipZ");
        PortPass3D::LookUpLight(gl, sprites, &sSpriteLight);
        // The sprite pages are stored top row first and uploaded as they are, so row 0 is v=0: the top of the quad
        // (aCorner.y=+0.5) has to carry v=0 or the art is drawn upside down (the old v=0 at the bottom row turned a
        // top-down sprite into a vertically mirrored billboard).
        const float quad[24] = {-0.5f, -0.5f, 0.0f, 1.0f, 0.5f, -0.5f, 1.0f, 1.0f, 0.5f, 0.5f, 1.0f, 0.0f,
                                -0.5f, -0.5f, 0.0f, 1.0f, 0.5f, 0.5f, 1.0f, 0.0f, -0.5f, 0.5f, 0.0f, 0.0f};
        gl.glGenBuffers(1, &sSpriteVbo);
        gl.glBindBuffer(GL_ARRAY_BUFFER, sSpriteVbo);
        gl.glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
        gl.glGenVertexArrays(1, &sSpriteVao);
    }

    if (PortModels3D::Count() > 0)
    {
        const std::string vs = WithIncludes(kVS);
        const std::string fs = WithIncludes(kFS);
        sProgram = PortShader::BuildWithAttributes(gl, es, vs.c_str(), fs.c_str(), "render3d/models", kAttributes, 5);
        if (!sProgram.mOk)
        {
            sFailed = true;
            return false;
        }
    }
    if (PortModels3D::Count() <= 0)
    {
        // No addons yet (or at all): the sprite program is ready, and Ensure is called again once the models are
        // loaded. Marking sReady here would leave sProgram empty and silently drop every model for the whole run.
        return true;
    }
    uOffset = PortShader::Uniform(gl, sProgram, "uOffset");
    uScale = PortShader::Uniform(gl, sProgram, "uScale");
    uAngle = PortShader::Uniform(gl, sProgram, "uAngle");
    uProne = PortShader::Uniform(gl, sProgram, "uProne");
    uTilt = PortShader::Uniform(gl, sProgram, "uTilt");
    uSelfLit = PortShader::Uniform(gl, sProgram, "uSelfLit");
    uFade = PortShader::Uniform(gl, sProgram, "uFade");
    uMetal = PortShader::Uniform(gl, sProgram, "uMetal");
    uGlow = PortShader::Uniform(gl, sProgram, "uGlow");
    uGlowColour = PortShader::Uniform(gl, sProgram, "uGlowColour");
    uDoorAngle = PortShader::Uniform(gl, sProgram, "uDoorAngle");
    uDoorHinge = PortShader::Uniform(gl, sProgram, "uDoorHinge");
    uDoorLift = PortShader::Uniform(gl, sProgram, "uDoorLift");
    uTurretAngle = PortShader::Uniform(gl, sProgram, "uTurretAngle");
    uTurretPivot = PortShader::Uniform(gl, sProgram, "uTurretPivot");
    uPlanTex = PortShader::Uniform(gl, sProgram, "uPlanTex");
    uPlanRect = PortShader::Uniform(gl, sProgram, "uPlanRect");
    uPlanSize = PortShader::Uniform(gl, sProgram, "uPlanSize");
    uPlanPaint = PortShader::Uniform(gl, sProgram, "uPlanPaint");
    uPaint = PortShader::Uniform(gl, sProgram, "uPaint");
    uGrime = PortShader::Uniform(gl, sProgram, "uGrime");
    uCloth = PortShader::Uniform(gl, sProgram, "uCloth");
    uPlanTexel = PortShader::Uniform(gl, sProgram, "uPlanTexel");
    uRimTex = PortShader::Uniform(gl, sProgram, "uRimTex");
    uEndTex = PortShader::Uniform(gl, sProgram, "uEndTex");
    uRimOn = PortShader::Uniform(gl, sProgram, "uRimOn");
    uRimBand = PortShader::Uniform(gl, sProgram, "uRimBand");
    uClassTex = PortShader::Uniform(gl, sProgram, "uClassTex");
    uBumper = PortShader::Uniform(gl, sProgram, "uBumper");
    uDetail = PortShader::Uniform(gl, sProgram, "uDetail");
    uColour = PortShader::Uniform(gl, sProgram, "uColour");
    uHasTexture = PortShader::Uniform(gl, sProgram, "uHasTexture");
    uSpecStrength = PortShader::Uniform(gl, sProgram, "uSpecStrength");
    uShininess = PortShader::Uniform(gl, sProgram, "uShininess");
    uDamage = PortShader::Uniform(gl, sProgram, "uDamage");
    uWreck = PortShader::Uniform(gl, sProgram, "uWreck");
    uCrack = PortShader::Uniform(gl, sProgram, "uCrack");
    uGlass = PortShader::Uniform(gl, sProgram, "uGlass");
    uDent = PortShader::Uniform(gl, sProgram, "uDent");
    uLampBroken = PortShader::Uniform(gl, sProgram, "uLampBroken");
    uSheet = PortShader::Uniform(gl, sProgram, "uSheet");
    uEye = PortShader::Uniform(gl, sProgram, "uEye");
    uShadowPass = PortShader::Uniform(gl, sProgram, "uShadowPass");
    uShadowPush = PortShader::Uniform(gl, sProgram, "uShadowPush");
    uBones = PortShader::Uniform(gl, sProgram, "uBones");
    uSkinned = PortShader::Uniform(gl, sProgram, "uSkinned");
    uAttach = PortShader::Uniform(gl, sProgram, "uAttach");
    uAttachMatrix = PortShader::Uniform(gl, sProgram, "uAttachMatrix");
    uReflectionClipOn = PortShader::Uniform(gl, sProgram, "uReflectionClipOn");
    uReflectionClipZ = PortShader::Uniform(gl, sProgram, "uReflectionClipZ");
    PortPass3D::LookUpLight(gl, sProgram, &sLight);
    char sheetPaths[3][1024];
    SheetPaths(sheetPaths);
    for (int i = 0; i < 3; i++)
    {
        sSheets[i] = PortMipTexture::Load(gl, sheetPaths[i]);
        if (sSheets[i].mLoaded)
        {
            fprintf(stderr, "[render3d] sheet %s: %dx%d\n", sheetPaths[i], sSheets[i].mWidth, sSheets[i].mHeight);
        }
    }
    {
        char detailPath[1024];
        DetailPath(detailPath);
        sDetailTex = PortMipTexture::Load(gl, detailPath);
        if (sDetailTex.mLoaded)
        {
            fprintf(stderr, "[render3d] detail %s: %dx%d\n", detailPath, sDetailTex.mWidth, sDetailTex.mHeight);
        }
    }
    gl.glGenVertexArrays(1, &sVao);
    sModels.resize(static_cast<size_t>(PortModels3D::Count()));

    sReady = true;
    return true;
}

// One sprite's texture, uploaded on first use and keyed by the game's own texture object.
// Finds an uploaded sprite texture and its opaque rectangle; false when the key is not one.
bool FindSpriteTexture(const void* pKey, GLuint* pId, float rect[4], float texel[2] = nullptr)
{
    for (size_t i = 0; i < sSpriteTextures.size(); i++)
    {
        if (sSpriteTextures[i].mKey == pKey)
        {
            if (pId)
            {
                *pId = sSpriteTextures[i].mId;
            }
            if (rect)
            {
                memcpy(rect, sSpriteTextures[i].mRect, sizeof(sSpriteTextures[i].mRect));
            }
            if (texel)
            {
                memcpy(texel, sSpriteTextures[i].mTexel, sizeof(sSpriteTextures[i].mTexel));
            }
            return true;
        }
    }
    return false;
}

// The per-pixel class map of an uploaded sprite (0 when the key is not one or has no map yet).
static GLuint FindSpriteClass(const void* pKey)
{
    for (size_t i = 0; i < sSpriteTextures.size(); i++)
    {
        if (sSpriteTextures[i].mKey == pKey)
        {
            return sSpriteTextures[i].mClassId;
        }
    }
    return 0;
}

// The rim textures of an uploaded sprite (0 when the key is not one or its sprite is too small to have a rim), with
// the band sizes they were built at so the shader can address them without assuming a width.
struct SpriteBands
{
    GLuint mRim;
    GLuint mEnd;
    float mRimColumns;
    float mEndRear;
    float mEndFront;
};

bool FindSpriteRim(const void* pKey, SpriteBands* pBands)
{
    for (size_t i = 0; i < sSpriteTextures.size(); i++)
    {
        if (sSpriteTextures[i].mKey == pKey)
        {
            pBands->mRim = sSpriteTextures[i].mRimId;
            pBands->mEnd = sSpriteTextures[i].mEndId;
            pBands->mRimColumns = static_cast<float>(sSpriteTextures[i].mRimColumns);
            pBands->mEndRear = static_cast<float>(sSpriteTextures[i].mEndRear);
            pBands->mEndFront = static_cast<float>(sSpriteTextures[i].mEndFront);
            return true;
        }
    }
    return false;
}

static int ClampInt(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

// The rim of a car sprite: the band of pixels just inside the silhouette. A top-down sprite is not a flat plan —
// the last few pixels along the outline are the shoulder/side of the body (the doors, the bumpers at the ends), and
// the renderer puts that band on the flanks of the model instead of smearing the roof down the side. The band is
// measured per sprite row (its depth is where the row becomes as bright as the top surface) and resampled to
// kRimColumns columns, the same measurement tools/spriterim.py does offline for the study.
//
// Built from the game's own pixels at load, like the sprite texture itself: nothing on disk. Layout: one strip of
// kRimColumns per side (left rim in the first half, right rim in the second), one row per sprite row. Column 0 is
// the outermost pixel of the silhouette; the last column is where the top begins.
// The band's width in texels is measured per sprite, not fixed: sprites differ in size and shape, so a car with a
// deep shoulder gets a wide strip and one whose band is three pixels gets three. Only pixels the measure is sure
// about are stretched over the flank — a depth that jumps away from its neighbours is the measure slipping (a seam, a
// highlight, a corner where the row is short) and is clamped to twice the local median.
static const int kBandMin = 2;
static const int kBandMax = 24;

static void RimRow(const unsigned int* pRow, int w, int* pX0, int* pX1, int* pDepthLeft, int* pDepthRight)
{
    int x0 = w;
    int x1 = -1;
    for (int x = 0; x < w; x++)
    {
        if (((pRow[x] >> 24) & 0xFFu) != 0u)
        {
            if (x < x0) x0 = x;
            if (x > x1) x1 = x;
        }
    }
    *pX0 = x0;
    *pX1 = x1;
    *pDepthLeft = 0;
    *pDepthRight = 0;
    if (x1 - x0 + 1 < 6)
    {
        return;
    }
    const int span = x1 - x0 + 1;
    float lum[256];
    const int n = span < 256 ? span : 256;
    for (int i = 0; i < n; i++)
    {
        const unsigned int p = pRow[x0 + i];
        const float r = static_cast<float>(p & 0xFFu);
        const float g = static_cast<float>((p >> 8) & 0xFFu);
        const float b = static_cast<float>((p >> 16) & 0xFFu);
        lum[i] = (0.299f * r + 0.587f * g + 0.114f * b) / 255.0f;
    }
    // The row's bright level (the top surface) as an 85th percentile: a rough selection is enough, the threshold
    // below only separates the shaded band from the top.
    float scratch[256];
    memcpy(scratch, lum, sizeof(float) * static_cast<size_t>(n));
    const int rank = (n * 85) / 100;
    for (int i = 0; i <= rank && i < n; i++)
    {
        int m = i;
        for (int j = i + 1; j < n; j++)
        {
            if (scratch[j] < scratch[m]) m = j;
        }
        const float t = scratch[i];
        scratch[i] = scratch[m];
        scratch[m] = t;
    }
    const float top = scratch[rank < n ? rank : n - 1];
    if (top < 0.16f)
    {
        // A row with no contrast (a dark sprite, a black car): a fixed share of the span.
        *pDepthLeft = *pDepthRight = (span * 15) / 100;
        return;
    }
    const int limit = (span * 45) / 100 > 2 ? (span * 45) / 100 : 2;
    int dl = 0;
    while (dl < limit && lum[dl] < 0.8f * top) dl++;
    int dr = 0;
    while (dr < limit && lum[n - 1 - dr] < 0.8f * top) dr++;
    *pDepthLeft = dl < 1 ? 1 : dl;
    *pDepthRight = dr < 1 ? 1 : dr;
}

static int BandSize(const std::vector<int>& depths)
{
    std::vector<int> values;
    values.reserve(depths.size());
    for (size_t i = 0; i < depths.size(); i++)
    {
        if (depths[i] > 0)
        {
            values.push_back(depths[i]);
        }
    }
    if (values.empty())
    {
        return 0;
    }
    std::sort(values.begin(), values.end());
    const int median = values[values.size() / 2];
    return median < kBandMin ? kBandMin : (median > kBandMax ? kBandMax : median);
}

static void ClampDepth(std::vector<int>* pDepths)
{
    const int n = static_cast<int>(pDepths->size());
    std::vector<int> out = *pDepths;
    std::vector<int> near;
    for (int i = 0; i < n; i++)
    {
        if ((*pDepths)[static_cast<size_t>(i)] <= 0)
        {
            continue;
        }
        near.clear();
        for (int j = i - 5; j <= i + 5; j++)
        {
            if (j < 0 || j >= n)
            {
                continue;
            }
            const int value = (*pDepths)[static_cast<size_t>(j)];
            if (value > 0)
            {
                near.push_back(value);
            }
        }
        if (near.empty())
        {
            continue;
        }
        std::sort(near.begin(), near.end());
        const int median = near[near.size() / 2];
        const int limit = median * 2 > kBandMin ? median * 2 : kBandMin;
        int value = out[static_cast<size_t>(i)];
        if (value > limit)
        {
            value = limit;
        }
        out[static_cast<size_t>(i)] = value < 1 ? 1 : value;
    }
    pDepths->swap(out);
}

// The depth of the band, averaged along the edge: the per-row threshold is noisy (a seam, a highlight, the dither of
// the art move it by a pixel or two), and every jump in it is a visible step in the texture. Rows with no body are
// skipped rather than averaged in. tools/spriterim.py smooths the same way, so the study and the game agree.
static void SmoothDepth(const std::vector<int>& in, int window, std::vector<int>* pOut)
{
    const int n = static_cast<int>(in.size());
    const int half = window / 2;
    pOut->assign(in.begin(), in.end());
    for (int i = 0; i < n; i++)
    {
        if (in[static_cast<size_t>(i)] <= 0)
        {
            continue;
        }
        int sum = 0, count = 0;
        for (int j = i - half; j <= i + half; j++)
        {
            if (j < 0 || j >= n)
            {
                continue;
            }
            const int value = in[static_cast<size_t>(j)];
            if (value <= 0)
            {
                continue;
            }
            sum += value;
            count++;
        }
        if (count > 0)
        {
            (*pOut)[static_cast<size_t>(i)] = (sum + count / 2) / count;
        }
    }
}

static std::vector<unsigned int> BuildRimStrip(const unsigned int* pSrc, int w, int h, int* pWidth, int* pColumns)
{
    *pColumns = 0;
    *pWidth = 0;
    std::vector<int> x0s(static_cast<size_t>(h)), x1s(static_cast<size_t>(h)), dl(static_cast<size_t>(h)),
        dr(static_cast<size_t>(h));
    for (int y = 0; y < h; y++)
    {
        int l = 0, r = 0;
        RimRow(pSrc + static_cast<size_t>(y) * static_cast<size_t>(w), w, &x0s[static_cast<size_t>(y)],
               &x1s[static_cast<size_t>(y)], &l, &r);
        dl[static_cast<size_t>(y)] = l;
        dr[static_cast<size_t>(y)] = r;
    }
    // The two sides are measured apart: a sprite lit from one side has a deeper band there, and the strip has to be
    // wide enough for the deeper one.
    ClampDepth(&dl);
    ClampDepth(&dr);
    std::vector<int> dlSmooth, drSmooth;
    SmoothDepth(dl, 5, &dlSmooth);
    SmoothDepth(dr, 5, &drSmooth);
    const int leftColumns = BandSize(dlSmooth);
    const int rightColumns = BandSize(drSmooth);
    const int columns = leftColumns > rightColumns ? leftColumns : rightColumns;
    if (columns <= 0 || leftColumns <= 0)
    {
        return std::vector<unsigned int>();
    }
    *pColumns = columns;
    *pWidth = columns * 2;
    std::vector<unsigned int> out(static_cast<size_t>(columns * 2) * static_cast<size_t>(h), 0);
    for (int y = 0; y < h; y++)
    {
        const unsigned int* pRow = pSrc + static_cast<size_t>(y) * static_cast<size_t>(w);
        const int x0 = x0s[static_cast<size_t>(y)];
        const int x1 = x1s[static_cast<size_t>(y)];
        const int dlv = dlSmooth[static_cast<size_t>(y)];
        const int drv = drSmooth[static_cast<size_t>(y)];
        if (dlv <= 0 || drv <= 0 || x1 < x0)
        {
            continue;
        }
        unsigned int* pOut = &out[static_cast<size_t>(y) * static_cast<size_t>(columns * 2)];
        for (int k = 0; k < columns; k++)
        {
            const float t = static_cast<float>(k) / static_cast<float>(columns - 1);
            int xl = x0 + static_cast<int>(t * static_cast<float>(dlv > 1 ? dlv - 1 : 0) + 0.5f);
            int xr = x1 - static_cast<int>(t * static_cast<float>(drv > 1 ? drv - 1 : 0) + 0.5f);
            if (xl < x0) xl = x0;
            if (xl > x1) xl = x1;
            if (xr < x0) xr = x0;
            if (xr > x1) xr = x1;
            pOut[k] = (pRow[xl] & 0x00FFFFFFu) | 0xFF000000u;
            pOut[columns + k] = (pRow[xr] & 0x00FFFFFFu) | 0xFF000000u;
        }
    }
    return out;
}

// The rim along the length: the band just inside the front silhouette and the band just inside the rear one, the
// bands that carry the bumpers and the grille/lights (the same idea as the side rim, measured down the columns).
// One texture: the measured number of rows per end (the rear band first, the front band after it), one column per
// sprite column.
static void EndRow(const unsigned int* pSrc, int w, int h, int x, int* pY0, int* pY1, int* pDepthTop, int* pDepthBottom)
{
    int y0 = h;
    int y1 = -1;
    for (int y = 0; y < h; y++)
    {
        if (((pSrc[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] >> 24) & 0xFFu) != 0u)
        {
            if (y < y0) y0 = y;
            if (y > y1) y1 = y;
        }
    }
    *pY0 = y0;
    *pY1 = y1;
    *pDepthTop = 0;
    *pDepthBottom = 0;
    if (y1 - y0 + 1 < 6)
    {
        return;
    }
    const int span = y1 - y0 + 1;
    float lum[512];
    const int n = span < 512 ? span : 512;
    for (int i = 0; i < n; i++)
    {
        const unsigned int p = pSrc[static_cast<size_t>(y0 + i) * static_cast<size_t>(w) + static_cast<size_t>(x)];
        const float r = static_cast<float>(p & 0xFFu);
        const float g = static_cast<float>((p >> 8) & 0xFFu);
        const float b = static_cast<float>((p >> 16) & 0xFFu);
        lum[i] = (0.299f * r + 0.587f * g + 0.114f * b) / 255.0f;
    }
    float scratch[512];
    memcpy(scratch, lum, sizeof(float) * static_cast<size_t>(n));
    const int rank = (n * 85) / 100;
    for (int i = 0; i <= rank && i < n; i++)
    {
        int m = i;
        for (int j = i + 1; j < n; j++)
        {
            if (scratch[j] < scratch[m]) m = j;
        }
        const float t = scratch[i];
        scratch[i] = scratch[m];
        scratch[m] = t;
    }
    const float top = scratch[rank < n ? rank : n - 1];
    if (top < 0.16f)
    {
        *pDepthTop = *pDepthBottom = (span * 15) / 100;
        return;
    }
    const int limit = (span * 45) / 100 > 2 ? (span * 45) / 100 : 2;
    int dt = 0;
    while (dt < limit && lum[dt] < 0.8f * top) dt++;
    int db = 0;
    while (db < limit && lum[n - 1 - db] < 0.8f * top) db++;
    *pDepthTop = dt < 1 ? 1 : dt;
    *pDepthBottom = db < 1 ? 1 : db;
}

static std::vector<unsigned int> BuildEndStrip(const unsigned int* pSrc, int w, int h, int* pHeight, int* pRear,
                                               int* pFront)
{
    *pRear = 0;
    *pFront = 0;
    *pHeight = 0;
    std::vector<int> y0s(static_cast<size_t>(w)), y1s(static_cast<size_t>(w)), dt(static_cast<size_t>(w)),
        db(static_cast<size_t>(w));
    for (int x = 0; x < w; x++)
    {
        int t = 0, b = 0;
        EndRow(pSrc, w, h, x, &y0s[static_cast<size_t>(x)], &y1s[static_cast<size_t>(x)], &t, &b);
        dt[static_cast<size_t>(x)] = t;
        db[static_cast<size_t>(x)] = b;
    }
    ClampDepth(&dt);
    ClampDepth(&db);
    std::vector<int> dtSmooth, dbSmooth;
    SmoothDepth(dt, 5, &dtSmooth);
    SmoothDepth(db, 5, &dbSmooth);
    const int rear = BandSize(dtSmooth);
    const int front = BandSize(dbSmooth);
    if (rear <= 0 || front <= 0)
    {
        return std::vector<unsigned int>();
    }
    *pRear = rear;
    *pFront = front;
    *pHeight = rear + front;
    std::vector<unsigned int> out(static_cast<size_t>(w) * static_cast<size_t>(rear + front), 0);
    for (int x = 0; x < w; x++)
    {
        const int y0 = y0s[static_cast<size_t>(x)];
        const int y1 = y1s[static_cast<size_t>(x)];
        const int dtv = dtSmooth[static_cast<size_t>(x)];
        const int dbv = dbSmooth[static_cast<size_t>(x)];
        if (dtv <= 0 || dbv <= 0 || y1 < y0)
        {
            continue;
        }
        for (int k = 0; k < rear; k++)
        {
            const float t = static_cast<float>(k) / static_cast<float>(rear - 1);
            const int yt = ClampInt(y0 + static_cast<int>(t * static_cast<float>(dtv > 1 ? dtv - 1 : 0) + 0.5f), y0, y1);
            out[static_cast<size_t>(k) * static_cast<size_t>(w) + static_cast<size_t>(x)] =
                (pSrc[static_cast<size_t>(yt) * static_cast<size_t>(w) + static_cast<size_t>(x)] & 0x00FFFFFFu) | 0xFF000000u;
        }
        for (int k = 0; k < front; k++)
        {
            const float t = static_cast<float>(k) / static_cast<float>(front - 1);
            const int yb = ClampInt(y1 - static_cast<int>(t * static_cast<float>(dbv > 1 ? dbv - 1 : 0) + 0.5f), y0, y1);
            out[static_cast<size_t>(rear + k) * static_cast<size_t>(w) + static_cast<size_t>(x)] =
                (pSrc[static_cast<size_t>(yb) * static_cast<size_t>(w) + static_cast<size_t>(x)] & 0x00FFFFFFu) | 0xFF000000u;
        }
    }
    return out;
}

// The game hands over the sprite at the map's texel density (a car is 56x64 pixels). Magnified with GL_NEAREST that
// one texel is a screen block five pixels wide; the old four times Catmull-Rom upscale followed by linear filtering
// baked the blur in. Lanczos-3 at four times, done on premultiplied colour so the silhouette keeps its edge, is the
// sharp middle ground: the original sprite's curves survive to sub-texel precision, no colour that was not in the
// sprite is invented, and the model file still carries no art. Mipmaps plus anisotropy keep the surface crisp at a
// distance and on the grazing angles a car's flank and bonnet are seen at. REG2_3D_SPRITEUPSCALE=1 selects the
// native upload with GL_NEAREST again, for an A/B look.
static int SpriteUpscale()
{
    static const int sScale = [] {
        const char* pText = getenv("REG2_3D_SPRITEUPSCALE");
        int scale = pText ? atoi(pText) : 4;
        if (scale < 1)
        {
            scale = 1;
        }
        if (scale > 4)
        {
            scale = 4;
        }
        return scale;
    }();
    return sScale;
}

static double Lanczos3(double x)
{
    const double pi = 3.14159265358979323846;
    if (x > -1e-9 && x < 1e-9)
    {
        return 1.0;
    }
    if (x <= -3.0 || x >= 3.0)
    {
        return 0.0;
    }
    const double px = pi * x;
    const double qx = px / 3.0;
    return (sin(px) / px) * (sin(qx) / qx);
}

// The Lanczos-3 weights depend only on where an output texel falls inside its source texel, so an integer upscale
// by `scale` has just `scale` weight patterns (one per phase) and they never change. The old loop evaluated the
// kernel with sin() for every tap of every texel — tens of millions of trig calls for one car sprite, which made a
// 4x upload cost ~27 ms and an 8x upload ~100 ms on the main thread (a visible hitch every time a car crossed a
// tier). Build the tables once; the filtering is then plain multiply-adds with the same weights and the same look.
struct LanczosWeights
{
    float mW[8][6];   // normalised weights for taps centre-2 .. centre+3, one row per output phase
    int mShift[8];    // floor of the sub-texel offset: -1 or 0 added to the integer source texel
};

static const LanczosWeights& LanczosTable(int scale)
{
    static LanczosWeights sTables[9];
    static bool sBuilt[9];
    if (scale < 1)
    {
        scale = 1;
    }
    if (scale > 8)
    {
        scale = 8;
    }
    if (!sBuilt[scale])
    {
        sBuilt[scale] = true;
        for (int phase = 0; phase < scale; phase++)
        {
            const double f = (static_cast<double>(phase) + 0.5) / scale - 0.5;
            const int shift = static_cast<int>(floor(f));
            const double frac = f - shift;
            double weights[6];
            double sum = 0.0;
            for (int j = 0; j < 6; j++)
            {
                const double d = static_cast<double>(j - 2);
                weights[j] = Lanczos3(frac - d);
                sum += weights[j];
            }
            const double inv = sum != 0.0 ? 1.0 / sum : 1.0;
            sTables[scale].mShift[phase] = shift;
            for (int j = 0; j < 6; j++)
            {
                sTables[scale].mW[phase][j] = static_cast<float>(weights[j] * inv);
            }
        }
    }
    return sTables[scale];
}

static void UpscaleLanczos(const unsigned int* pSrc, int w, int h, int scale, std::vector<unsigned int>* pOut)
{
    const int outW = w * scale;
    const int outH = h * scale;
    const LanczosWeights& lw = LanczosTable(scale);
    std::vector<float> rows(static_cast<size_t>(outW) * static_cast<size_t>(h) * 4u, 0.0f);
    std::vector<float> srcRow(static_cast<size_t>(w) * 4u);
    for (int y = 0; y < h; y++)
    {
        // Unpack the row once, premultiplied, in floats: every output texel reads it six times, so the shifts and
        // the alpha multiply are done per INPUT texel instead of once per tap.
        const unsigned int* pRow = pSrc + static_cast<size_t>(y) * static_cast<size_t>(w);
        for (int x = 0; x < w; x++)
        {
            const unsigned int p = pRow[x];
            const float a = static_cast<float>((p >> 24) & 255u) * (1.0f / 255.0f);
            float* pDst = &srcRow[static_cast<size_t>(x) * 4u];
            pDst[0] = static_cast<float>(p & 255u) * a;
            pDst[1] = static_cast<float>((p >> 8) & 255u) * a;
            pDst[2] = static_cast<float>((p >> 16) & 255u) * a;
            pDst[3] = static_cast<float>((p >> 24) & 255u);
        }
        float* pOutRow = &rows[static_cast<size_t>(y) * static_cast<size_t>(outW) * 4u];
        for (int ox = 0; ox < outW; ox++)
        {
            const int phase = ox % scale;
            const int base = ox / scale + lw.mShift[phase];
            const float* pw = lw.mW[phase];
            float acc[4] = {0.0f, 0.0f, 0.0f, 0.0f};
            for (int j = 0; j < 6; j++)
            {
                const float weight = pw[j];
                int x = base + j - 2;
                x = x < 0 ? 0 : (x >= w ? w - 1 : x);
                const float* sp = &srcRow[static_cast<size_t>(x) * 4u];
                acc[0] += weight * sp[0];
                acc[1] += weight * sp[1];
                acc[2] += weight * sp[2];
                acc[3] += weight * sp[3];
            }
            float* pDst = pOutRow + static_cast<size_t>(ox) * 4u;
            pDst[0] = acc[0];
            pDst[1] = acc[1];
            pDst[2] = acc[2];
            pDst[3] = acc[3];
        }
    }
    pOut->assign(static_cast<size_t>(outW) * static_cast<size_t>(outH), 0u);
    for (int oy = 0; oy < outH; oy++)
    {
        const int phase = oy % scale;
        const int base = oy / scale + lw.mShift[phase];
        const float* pw = lw.mW[phase];
        const float* rowPtr[6];
        for (int j = 0; j < 6; j++)
        {
            int y = base + j - 2;
            y = y < 0 ? 0 : (y >= h ? h - 1 : y);
            rowPtr[j] = &rows[static_cast<size_t>(y) * static_cast<size_t>(outW) * 4u];
        }
        unsigned int* pDstRow = &(*pOut)[static_cast<size_t>(oy) * static_cast<size_t>(outW)];
        for (int ox = 0; ox < outW; ox++)
        {
            float acc[4] = {0.0f, 0.0f, 0.0f, 0.0f};
            for (int j = 0; j < 6; j++)
            {
                const float weight = pw[j];
                const float* pRow = rowPtr[j] + static_cast<size_t>(ox) * 4u;
                acc[0] += weight * pRow[0];
                acc[1] += weight * pRow[1];
                acc[2] += weight * pRow[2];
                acc[3] += weight * pRow[3];
            }
            float a = acc[3] * (1.0f / 255.0f);
            a = a < 0.0f ? 0.0f : (a > 1.0f ? 1.0f : a);
            float rgb[3];
            for (int c = 0; c < 3; c++)
            {
                const float v = a > 0.0f ? acc[c] / a : 0.0f;
                rgb[c] = v < 0.0f ? 0.0f : (v > 255.0f ? 255.0f : v);
            }
            pDstRow[ox] = (static_cast<unsigned int>(a * 255.0f + 0.5f) << 24) |
                          (static_cast<unsigned int>(rgb[2] + 0.5f) << 16) |
                          (static_cast<unsigned int>(rgb[1] + 0.5f) << 8) |
                          static_cast<unsigned int>(rgb[0] + 0.5f);
        }
    }
    // Lanczos keeps the sprite's edges clean but softens the dither and shading inside them a little. A small
    // unsharp on the upscaled texels brings that contrast back without the halos the old mask added.
    std::vector<unsigned int> sharp(static_cast<size_t>(outW) * static_cast<size_t>(outH));
    const std::vector<unsigned int>& basePixels = *pOut;
    for (int oy = 0; oy < outH; oy++)
    {
        for (int ox = 0; ox < outW; ox++)
        {
            const size_t at = static_cast<size_t>(oy) * static_cast<size_t>(outW) + static_cast<size_t>(ox);
            const unsigned int centre = basePixels[at];
            sharp[at] = centre;
            const float ca = static_cast<float>((centre >> 24) & 255u) * (1.0f / 255.0f);
            if (ca <= 0.0f)
            {
                continue;
            }
            float sum[3] = {0.0f, 0.0f, 0.0f};
            float weight = 0.0f;
            for (int dy = -1; dy <= 1; dy++)
            {
                const int y = oy + dy;
                if (y < 0 || y >= outH)
                {
                    continue;
                }
                const unsigned int* pRow = &basePixels[static_cast<size_t>(y) * static_cast<size_t>(outW)];
                for (int dx = -1; dx <= 1; dx++)
                {
                    const int x = ox + dx;
                    if (x < 0 || x >= outW)
                    {
                        continue;
                    }
                    const float w = (dx == 0 ? 2.0f : 1.0f) * (dy == 0 ? 2.0f : 1.0f);
                    const unsigned int p = pRow[x];
                    const float a = static_cast<float>((p >> 24) & 255u) * (1.0f / 255.0f);
                    sum[0] += w * a * static_cast<float>(p & 255u);
                    sum[1] += w * a * static_cast<float>((p >> 8) & 255u);
                    sum[2] += w * a * static_cast<float>((p >> 16) & 255u);
                    weight += w * a;
                }
            }
            if (weight <= 0.0f)
            {
                continue;
            }
            const float here[3] = {static_cast<float>(centre & 255u), static_cast<float>((centre >> 8) & 255u),
                                   static_cast<float>((centre >> 16) & 255u)};
            float sharpened[3];
            for (int c = 0; c < 3; c++)
            {
                const float blur = sum[c] / weight;
                const float v = here[c] + 0.60f * (here[c] - blur);
                sharpened[c] = v < 0.0f ? 0.0f : (v > 255.0f ? 255.0f : v);
            }
            sharp[at] = (centre & 0xFF000000u) | (static_cast<unsigned int>(sharpened[2] + 0.5f) << 16) |
                        (static_cast<unsigned int>(sharpened[1] + 0.5f) << 8) |
                        static_cast<unsigned int>(sharpened[0] + 0.5f);
        }
    }
    pOut->swap(sharp);
}

// The lacquer: after the art has been upscaled as far as its tier allows, a Gaussian blur in source-texel units
// blends the magnified single texels into one smooth shade gradient — the paint is a lacquer, not the pixel grid of
// a top-down sprite. The radius follows the upload scale, so the strength is the same at every tier.
// REG2_3D_CARBLUR overrides the sigma (in source texels; 0 turns the blur off).
static float PaintBlurSigma()
{
    static const float sSigma = [] {
        const char* pText = getenv("REG2_3D_CARBLUR");
        if (pText && pText[0])
        {
            const float v = static_cast<float>(atof(pText));
            return v < 0.0f ? 0.0f : v;
        }
        return 0.55f;
    }();
    return sSigma;
}

static void BlurPaintTexture(std::vector<unsigned int>& px, int w, int h, float sigma)
{
    if (sigma < 0.25f || w < 3 || h < 3 || px.empty())
    {
        return;
    }
    const int radius = static_cast<int>(ceilf(sigma * 2.2f));
    if (radius < 1)
    {
        return;
    }
    std::vector<float> kernel(static_cast<size_t>(radius * 2 + 1));
    float total = 0.0f;
    for (int i = -radius; i <= radius; i++)
    {
        const float v = expf(-static_cast<float>(i * i) / (2.0f * sigma * sigma));
        kernel[static_cast<size_t>(i + radius)] = v;
        total += v;
    }
    for (float& v : kernel)
    {
        v /= total;
    }
    const size_t count = static_cast<size_t>(w) * static_cast<size_t>(h);
    std::vector<float> a(count * 4u, 0.0f);
    std::vector<float> b(count * 4u, 0.0f);
    for (size_t i = 0; i < count; i++)
    {
        const unsigned int p = px[i];
        const float alpha = static_cast<float>((p >> 24) & 255u) * (1.0f / 255.0f);
        a[i * 4 + 0] = static_cast<float>(p & 255u) * alpha;
        a[i * 4 + 1] = static_cast<float>((p >> 8) & 255u) * alpha;
        a[i * 4 + 2] = static_cast<float>((p >> 16) & 255u) * alpha;
        a[i * 4 + 3] = static_cast<float>(p >> 24);
    }
    const auto clampIndex = [](int v, int hi) { return v < 0 ? 0 : (v >= hi ? hi - 1 : v); };
    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            float acc[4] = {0.0f, 0.0f, 0.0f, 0.0f};
            for (int k = -radius; k <= radius; k++)
            {
                const int sx = clampIndex(x + k, w);
                const float* sp = &a[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(sx)) * 4u];
                const float wt = kernel[static_cast<size_t>(k + radius)];
                for (int c = 0; c < 4; c++)
                {
                    acc[c] += wt * sp[c];
                }
            }
            float* dp = &b[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4u];
            for (int c = 0; c < 4; c++)
            {
                dp[c] = acc[c];
            }
        }
    }
    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            float acc[4] = {0.0f, 0.0f, 0.0f, 0.0f};
            for (int k = -radius; k <= radius; k++)
            {
                const int sy = clampIndex(y + k, h);
                const float* sp = &b[(static_cast<size_t>(sy) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4u];
                const float wt = kernel[static_cast<size_t>(k + radius)];
                for (int c = 0; c < 4; c++)
                {
                    acc[c] += wt * sp[c];
                }
            }
            const float alpha = acc[3] * (1.0f / 255.0f);
            float rgb[3];
            for (int c = 0; c < 3; c++)
            {
                const float v = alpha > 0.001f ? (acc[c] / alpha) / 255.0f : 0.0f;
                rgb[c] = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
            }
            const float alphaClamped = acc[3] < 0.0f ? 0.0f : (acc[3] > 255.0f ? 255.0f : acc[3]);
            px[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] =
                (static_cast<unsigned int>(alphaClamped + 0.5f) << 24) |
                (static_cast<unsigned int>(rgb[2] * 255.0f + 0.5f) << 16) |
                (static_cast<unsigned int>(rgb[1] * 255.0f + 0.5f) << 8) |
                static_cast<unsigned int>(rgb[0] * 255.0f + 0.5f);
        }
    }
}

// How many times the art's own pixels a car texture wants right now, from how big the car is on screen: the
// sprite is 64 texels to the cell and a car seen from a cell and a half fills several hundred screen pixels, so
// a fixed 4x either stretches the bonnet or wastes memory on a bus across the street. Tiers of 2, 4 and 8, with
// hysteresis at the boundaries so a car driving past does not rebuild its texture every frame. 0 means "leave the
// sprite at the fixed scale" (REG2_3D_SPRITEUPSCALE=1 A/B, or no source dimensions yet).
// Filtering of an uploaded sprite texture: the upscaled one is magnified linearly and mipmapped (the 4x/8x texel is
// already smaller than a screen pixel), with anisotropy where the context has it so the flank and the roof stay
// sharp at grazing angles; the native upload is the A/B path and stays pixel-exact.
static void SetSpriteTexParams(const GLFuncs& gl, bool upscaled)
{
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, upscaled ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    if (upscaled)
    {
        // The upscaled texture is sampled at nearly 1:1 on a close car (its tier is chosen for that). The
        // trilinear mip blend pulled in the next level as soon as the car was a few percent smaller than the
        // upload, which is what softened the art; a half-level bias keeps the top level in use a little longer
        // without aliasing, while distant cars still filter down the mip chain.
        gl.glTexParameterf(GL_TEXTURE_2D, 0x8501, -0.5f); // GL_TEXTURE_LOD_BIAS
    }
    static bool sProbed;
    static bool sAniso;
    static float sMax = 1.0f;
    if (!sProbed)
    {
        sProbed = true;
        GLint numExtensions = 0;
        gl.glGetIntegerv(GL_NUM_EXTENSIONS, &numExtensions);
        for (GLint i = 0; i < numExtensions; i++)
        {
            const char* pName = reinterpret_cast<const char*>(gl.glGetStringi(GL_EXTENSIONS, i));
            if (pName && (!strcmp(pName, "GL_EXT_texture_filter_anisotropic") ||
                          !strcmp(pName, "GL_ARB_texture_filter_anisotropic")))
            {
                sAniso = true;
                GLint maxAniso = 1;
                gl.glGetIntegerv(0x84FF, &maxAniso); // GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT
                sMax = static_cast<float>(maxAniso < 16 ? maxAniso : 16);
                break;
            }
        }
    }
    if (sAniso && sMax > 1.0f && upscaled)
    {
        gl.glTexParameterf(GL_TEXTURE_2D, 0x84FE, sMax < 8.0f ? sMax : 8.0f); // GL_TEXTURE_MAX_ANISOTROPY_EXT
    }
}

static SpriteTex* FindSpriteEntry(const void* pKey)
{
    for (size_t i = 0; i < sSpriteTextures.size(); i++)
    {
        if (sSpriteTextures[i].mKey == pKey)
        {
            return &sSpriteTextures[i];
        }
    }
    return nullptr;
}

// The car sprite pixel analyzer. The sprite is already lit: the body paint is brighter on the roof and darker in
// the shade, and chrome, glass and lamps are painted into the same pixels. This pass separates those layers: the
// paint's baked gradient is flattened to one sampled base colour while the local high-pass detail (panel lines,
// vents, dither) survives, and everything that is not paint (stripes, glass, lamps, tyres, trim) is left alone. The
// model renderer then lights the flat paint with the level's lamps/sun and adds the dynamic reflections in Shade.
struct CarSample
{
    float mR, mG, mB, mLum;
};

static float PixelR(unsigned int c)
{
    return static_cast<float>(c & 0xFFu) / 255.0f;
}
static float PixelG(unsigned int c)
{
    return static_cast<float>((c >> 8) & 0xFFu) / 255.0f;
}
static float PixelB(unsigned int c)
{
    return static_cast<float>((c >> 16) & 0xFFu) / 255.0f;
}
static float PixelLum(unsigned int c)
{
    return 0.299f * PixelR(c) + 0.587f * PixelG(c) + 0.114f * PixelB(c);
}
static unsigned int PackRGB(float r, float g, float b, unsigned int alpha)
{
    const auto channel = [](float v) -> unsigned int
    {
        const int i = static_cast<int>(v * 255.0f + (v >= 0.0f ? 0.5f : -0.5f));
        return static_cast<unsigned int>(i < 0 ? 0 : (i > 255 ? 255 : i));
    };
    return alpha | (channel(b) << 16) | (channel(g) << 8) | channel(r);
}
static float MedianOf(std::vector<float>& values)
{
    if (values.empty())
    {
        return 0.0f;
    }
    const size_t middle = values.size() / 2;
    std::nth_element(values.begin(), values.begin() + middle, values.end());
    return values[middle];
}
static int NearestCentre(const CarSample centres[5], const CarSample& sample)
{
    int best = 0;
    float bestDistance = -1.0f;
    for (int i = 0; i < 5; i++)
    {
        const float dr = sample.mR - centres[i].mR;
        const float dg = sample.mG - centres[i].mG;
        const float db = sample.mB - centres[i].mB;
        const float d = dr * dr + dg * dg + db * db;
        if (bestDistance < 0.0f || d < bestDistance)
        {
            bestDistance = d;
            best = i;
        }
    }
    return best;
}

// Processes the sprite's pixels in place and returns the sampled paint base. `REG2_3D_CARPAINT=0` leaves the pixels
// as the game drew them (A/B switch) but still returns the sampled paint colour.
static bool AnalyzeCarSpritePaint(std::vector<unsigned int>& pixels, int w, int h, float paintOut[3],
                                  std::vector<unsigned int>* pClass = nullptr)
{
    static const bool sPaintOff = [] {
        const char* pText = getenv("REG2_3D_CARPAINT");
        return pText && pText[0] == '0';
    }();
    const size_t count = static_cast<size_t>(w) * static_cast<size_t>(h);
    std::vector<CarSample> all;
    all.reserve(count);
    std::vector<size_t> positions;
    positions.reserve(count);
    for (size_t i = 0; i < count; i++)
    {
        const unsigned int colour = pixels[i];
        if ((colour >> 24) == 0u)
        {
            continue;
        }
        CarSample sample;
        sample.mR = PixelR(colour);
        sample.mG = PixelG(colour);
        sample.mB = PixelB(colour);
        sample.mLum = PixelLum(colour);
        all.push_back(sample);
        positions.push_back(i);
    }
    if (all.size() < 16)
    {
        return false;
    }
    // k-means (k=5) on a bounded sample, deterministic quantile-luma seeding: the same split into paint, bright and
    // dark clusters the Python scanner uses, without a per-pixel random.
    const int k = 5;
    std::vector<size_t> order(all.size());
    for (size_t i = 0; i < order.size(); i++)
    {
        order[i] = i;
    }
    std::sort(order.begin(), order.end(), [&all](size_t a, size_t b) { return all[a].mLum < all[b].mLum; });
    CarSample centres[5];
    for (int i = 0; i < k; i++)
    {
        const size_t at = (order.size() * static_cast<size_t>(2 * i + 1)) / static_cast<size_t>(2 * k);
        centres[i] = all[order[at < order.size() ? at : order.size() - 1]];
    }
    std::vector<size_t> sample;
    const size_t step = all.size() > 4096 ? all.size() / 4096 : 1;
    for (size_t i = 0; i < all.size(); i += step)
    {
        sample.push_back(i);
    }
    for (int iteration = 0; iteration < 12; iteration++)
    {
        double sum[5][3] = {};
        int used[5] = {};
        for (size_t s = 0; s < sample.size(); s++)
        {
            const CarSample& point = all[sample[s]];
            const int c = NearestCentre(centres, point);
            sum[c][0] += point.mR;
            sum[c][1] += point.mG;
            sum[c][2] += point.mB;
            used[c]++;
        }
        for (int c = 0; c < k; c++)
        {
            if (used[c] > 0)
            {
                centres[c].mR = static_cast<float>(sum[c][0] / used[c]);
                centres[c].mG = static_cast<float>(sum[c][1] / used[c]);
                centres[c].mB = static_cast<float>(sum[c][2] / used[c]);
                centres[c].mLum = 0.299f * centres[c].mR + 0.587f * centres[c].mG + 0.114f * centres[c].mB;
            }
        }
    }
    int counts[5] = {};
    std::vector<unsigned char> labels(all.size());
    for (size_t i = 0; i < all.size(); i++)
    {
        labels[i] = static_cast<unsigned char>(NearestCentre(centres, all[i]));
        counts[labels[i]]++;
    }
    std::vector<float> allLum;
    allLum.reserve(all.size());
    for (size_t i = 0; i < all.size(); i++)
    {
        allLum.push_back(all[i].mLum);
    }
    const float medianLum = MedianOf(allLum);
    bool paintCluster[5] = {};
    bool anyPaint = false;
    for (int c = 0; c < k; c++)
    {
        const float share = static_cast<float>(counts[c]) / static_cast<float>(all.size());
        if (share < 0.02f)
        {
            continue;
        }
        if (!(centres[c].mLum < medianLum * 0.62f || centres[c].mLum > medianLum * 1.45f))
        {
            paintCluster[c] = true;
            anyPaint = true;
        }
    }
    if (!anyPaint)
    {
        int largest = 0;
        for (int c = 1; c < k; c++)
        {
            if (counts[c] > counts[largest])
            {
                largest = c;
            }
        }
        paintCluster[largest] = true;
    }
    std::vector<float> rr, gg, bb;
    for (size_t i = 0; i < all.size(); i++)
    {
        if (paintCluster[labels[i]])
        {
            rr.push_back(all[i].mR);
            gg.push_back(all[i].mG);
            bb.push_back(all[i].mB);
        }
    }
    float base[3] = {MedianOf(rr), MedianOf(gg), MedianOf(bb)};
    // Refine against the paint's chromaticity: shaded and lit paint joins the median, tyres and glass do not.
    const auto refinePaint = [&all](float baseColour[3])
    {
        const float baseSum = std::max(1e-4f, baseColour[0] + baseColour[1] + baseColour[2]);
        const float br = baseColour[0] / baseSum, bg = baseColour[1] / baseSum, bb2 = baseColour[2] / baseSum;
        std::vector<float> r2, g2, b2;
        r2.reserve(all.size() / 2);
        g2.reserve(all.size() / 2);
        b2.reserve(all.size() / 2);
        for (size_t i = 0; i < all.size(); i++)
        {
            const CarSample& s = all[i];
            const float sum = std::max(1e-4f, s.mR + s.mG + s.mB);
            const float dr = s.mR / sum - br, dg = s.mG / sum - bg, db = s.mB / sum - bb2;
            if (dr * dr + dg * dg + db * db < 0.10f * 0.10f)
            {
                r2.push_back(s.mR);
                g2.push_back(s.mG);
                b2.push_back(s.mB);
            }
        }
        if (r2.size() >= 8)
        {
            baseColour[0] = MedianOf(r2);
            baseColour[1] = MedianOf(g2);
            baseColour[2] = MedianOf(b2);
        }
    };
    refinePaint(base);
    paintOut[0] = base[0];
    paintOut[1] = base[1];
    paintOut[2] = base[2];
    if (getenv("REG2_3D_CARPAINTDBG"))
    {
        fprintf(stderr, "[carpaint] %dx%d paint %.3f %.3f %.3f (lum %.3f) opaque %zu, %s\n", w, h, base[0], base[1],
                base[2], 0.299f * base[0] + 0.587f * base[1] + 0.114f * base[2], all.size(),
                sPaintOff ? "raw (switch)" : "normalized");
    }
    const float baseLum = std::max(0.08f, 0.299f * base[0] + 0.587f * base[1] + 0.114f * base[2]);
    const float baseSum = std::max(1e-4f, base[0] + base[1] + base[2]);
    const float br = base[0] / baseSum, bg = base[1] / baseSum, bb2 = base[2] / baseSum;
    const float baseMax = std::max(base[0], std::max(base[1], base[2]));
    const float baseMin = std::min(base[0], std::min(base[1], base[2]));
    const float baseSat = baseMax > 1e-4f ? (baseMax - baseMin) / baseMax : 0.0f;
    // The per-pixel class map the shader reads: R = glass, G = paint, A = opaque. It is what makes the model's
    // screens follow the sprite's own pixels instead of the rectangular bands the mesh was built from.
    if (pClass)
    {
        pClass->assign(count, 0u);
        for (int y = 0; y < h; y++)
        {
            for (int x = 0; x < w; x++)
            {
                const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
                const unsigned int colour = pixels[at];
                if ((colour >> 24) == 0u)
                {
                    continue;
                }
                bool nearEdge = false;
                for (int dy = -1; dy <= 1 && !nearEdge; dy++)
                {
                    const int ny = y + dy;
                    for (int dx = -1; dx <= 1; dx++)
                    {
                        const int nx = x + dx;
                        if (nx < 0 || nx >= w || ny < 0 || ny >= h)
                        {
                            nearEdge = true;
                            break;
                        }
                        const size_t n = static_cast<size_t>(ny) * static_cast<size_t>(w) +
                                         static_cast<size_t>(nx);
                        if ((pixels[n] >> 24) == 0u)
                        {
                            nearEdge = true;
                            break;
                        }
                    }
                }
                const float r = PixelR(colour), g = PixelG(colour), b = PixelB(colour);
                const float lum = PixelLum(colour);
                const float sum = std::max(1e-4f, r + g + b);
                const float dr = r / sum - br, dg = g / sum - bg, db = b / sum - bb2;
                const float chromaDistance = std::sqrt(dr * dr + dg * dg + db * db);
                const float ratio = lum / baseLum;
                const float maxC = std::max(r, std::max(g, b));
                const float minC = std::min(r, std::min(g, b));
                const float sat = maxC > 1e-4f ? (maxC - minC) / maxC : 0.0f;
                const bool paintLike = !nearEdge && chromaDistance < 0.13f && ratio > 0.42f && ratio < 2.05f &&
                                       lum > 0.06f && sat >= baseSat * 0.60f;
                const bool glassLike = !nearEdge && !paintLike && lum < baseLum * 1.60f && sat < baseSat * 0.65f;
                (*pClass)[at] = PackRGB(glassLike ? 1.0f : 0.0f, paintLike ? 1.0f : 0.0f, 0.0f,
                                        colour & 0xFF000000u);
            }
        }
    }
    if (sPaintOff)
    {
        return true;
    }
    std::vector<float> lum(count, 0.0f);
    for (size_t i = 0; i < count; i++)
    {
        if ((pixels[i] >> 24) != 0u)
        {
            lum[i] = PixelLum(pixels[i]);
        }
    }
    // Which pixels are paint at all: the interior of the silhouette, in the paint's own hue family — the shaded
    // and the lit panels as well as the base colour, since the artist's highlights are the same paint a few
    // palette steps brighter (they used to fail the bright/dark test and stay as raw pixel blobs on a magnified
    // bonnet). The mask only decides what the shade below is averaged over and written back to.
    std::vector<unsigned char> paintish(count, 0);
    for (int y = 1; y < h - 1; y++)
    {
        for (int x = 1; x < w - 1; x++)
        {
            const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            const unsigned int colour = pixels[at];
            if ((colour >> 24) == 0u)
            {
                continue;
            }
            bool nearEdge = false;
            for (int dy = -1; dy <= 1 && !nearEdge; dy++)
            {
                for (int dx = -1; dx <= 1; dx++)
                {
                    const size_t n = static_cast<size_t>(y + dy) * static_cast<size_t>(w) +
                                     static_cast<size_t>(x + dx);
                    if ((pixels[n] >> 24) == 0u)
                    {
                        nearEdge = true;
                        break;
                    }
                }
            }
            if (nearEdge)
            {
                continue;
            }
            const float r = PixelR(colour), g = PixelG(colour), b = PixelB(colour);
            const float sum = std::max(1e-4f, r + g + b);
            const float dr = r / sum - br, dg = g / sum - bg, db = b / sum - bb2;
            const float chromaDistance = std::sqrt(dr * dr + dg * dg + db * db);
            const float ratio = lum[at] / baseLum;
            const float maxC = std::max(r, std::max(g, b));
            const float minC = std::min(r, std::min(g, b));
            const float sat = maxC > 1e-4f ? (maxC - minC) / maxC : 0.0f;
            if (chromaDistance >= 0.22f || ratio <= 0.30f || ratio >= 2.60f || lum[at] <= 0.05f ||
                sat < baseSat * 0.25f)
            {
                continue;
            }
            paintish[at] = 1;
        }
    }
    // The artist's highlights are the same paint a few palette steps brighter, and usually too desaturated to pass
    // the hue test above — left raw they stayed hard white pixel blobs on a magnified bonnet. Grow the mask into
    // bright interior pixels that touch it, so a highlight joins the paint's own shade field and the sheen below
    // fades it in as a gradient instead of stamping it on. Only the bright side is grown: a window, a tyre or a
    // dark shut line beside the paint stays exactly the art's own pixels.
    for (int pass = 0; pass < 2; pass++)
    {
        std::vector<unsigned char> grown = paintish;
        for (int y = 1; y < h - 1; y++)
        {
            for (int x = 1; x < w - 1; x++)
            {
                const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
                if (paintish[at] || (pixels[at] >> 24) == 0u || lum[at] < baseLum * 1.12f)
                {
                    continue;
                }
                bool solid = true;
                bool touches = false;
                for (int dy = -1; dy <= 1 && solid; dy++)
                {
                    for (int dx = -1; dx <= 1; dx++)
                    {
                        const size_t n = static_cast<size_t>(y + dy) * static_cast<size_t>(w) +
                                         static_cast<size_t>(x + dx);
                        if ((pixels[n] >> 24) == 0u)
                        {
                            solid = false;
                            break;
                        }
                        if (paintish[n])
                        {
                            touches = true;
                        }
                    }
                }
                if (solid && touches)
                {
                    grown[at] = 1;
                }
            }
        }
        paintish.swap(grown);
    }
    // The shade field: a Gaussian-weighted average of the paint's own luminance over a wider reach than the old
    // 5x5 box. A box average quantises the gradient into kernel-sized steps, which on a bonnet magnified eight
    // times is the blocky look the lacquer kept; the smooth weights leave a continuous gradient the light shades.
    std::vector<float> blur(count, 0.0f);
    const float kShadeSigma = 2.2f;
    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            if (!paintish[at])
            {
                continue;
            }
            float sum = 0.0f;
            float weight = 0.0f;
            for (int dy = -4; dy <= 4; dy++)
            {
                const int ny = y + dy;
                if (ny < 0 || ny >= h)
                {
                    continue;
                }
                for (int dx = -4; dx <= 4; dx++)
                {
                    const int nx = x + dx;
                    if (nx < 0 || nx >= w)
                    {
                        continue;
                    }
                    const size_t n = static_cast<size_t>(ny) * static_cast<size_t>(w) + static_cast<size_t>(nx);
                    if (!paintish[n])
                    {
                        continue;
                    }
                    const float wgt =
                        expf(-(static_cast<float>(dx * dx + dy * dy)) / (2.0f * kShadeSigma * kShadeSigma));
                    sum += lum[n] * wgt;
                    weight += wgt;
                }
            }
            blur[at] = weight > 0.0f ? sum / weight : lum[at];
        }
    }
    for (int y = 0; y < h; y++)
    {
        for (int x = 0; x < w; x++)
        {
            const size_t at = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            const unsigned int colour = pixels[at];
            if ((colour >> 24) == 0u)
            {
                continue;
            }
            if (!paintish[at])
            {
                continue;
            }
            // A lacquer, not a photograph: the smooth shading the artist painted survives, the pixel noise does
            // not, and a highlight the art drew as a few bright pixels becomes a soft sheen instead of a blob.
            const float shade = blur[at] / std::max(baseLum, 0.12f);
            const float detail = std::max(0.60f, std::min(1.42f,
                1.0f + (shade - 1.0f) * 0.62f + (lum[at] - blur[at]) / std::max(baseLum, 0.16f) * 0.10f));
            const float highlight = std::max(0.0f, std::min(0.65f, (shade - 1.30f) / 0.50f * 0.65f));
            float outR = base[0] * detail;
            float outG = base[1] * detail;
            float outB = base[2] * detail;
            const float sheen = std::max(base[0], std::max(base[1], base[2]));
            outR += (sheen * 1.35f - outR) * highlight;
            outG += (sheen * 1.35f - outG) * highlight;
            outB += (sheen * 1.35f - outB) * highlight;
            pixels[at] = PackRGB(outR, outG, outB, colour & 0xFF000000u);
        }
    }
    return true;
}

// Uploads one sprite's plan, rim and end textures from its stored original pixels at `scale` times the art's own
// resolution (1 = the game's own pixels as they are). Called for the first upload and again whenever a car's
// texture is resampled on the fly; the previous GL names are deleted first so the sprite slot stays one entry.
static void UploadSpriteTextures(const GLFuncs& gl, SpriteTex* pEntry, int scale)
{
    if (!pEntry || pEntry->mSource.empty())
    {
        return;
    }
    sDbgUploads++;
    const int previousScale = pEntry->mScale;
    if (pEntry->mId)
    {
        gl.glDeleteTextures(1, &pEntry->mId);
        pEntry->mId = 0;
    }
    if (pEntry->mRimId)
    {
        gl.glDeleteTextures(1, &pEntry->mRimId);
        pEntry->mRimId = 0;
    }
    if (pEntry->mEndId)
    {
        gl.glDeleteTextures(1, &pEntry->mEndId);
        pEntry->mEndId = 0;
    }
    if (pEntry->mClassId)
    {
        gl.glDeleteTextures(1, &pEntry->mClassId);
        pEntry->mClassId = 0;
    }
    const int scaleUsed = scale < 1 ? 1 : scale;
    const bool upscaled = scaleUsed > 1;
    std::vector<unsigned int> scaled;
    const auto upload = [&](const std::vector<unsigned int>& src, int w, int h, GLuint* pId, bool paintBlur) {
        if (src.empty() || w <= 0 || h <= 0)
        {
            return;
        }
        const unsigned int* pPixels = &src[0];
        int uploadW = w;
        int uploadH = h;
        if (upscaled)
        {
            UpscaleLanczos(&src[0], w, h, scaleUsed, &scaled);
            if (paintBlur)
            {
                BlurPaintTexture(scaled, w * scaleUsed, h * scaleUsed,
                                 PaintBlurSigma() * static_cast<float>(scaleUsed));
            }
            pPixels = &scaled[0];
            uploadW = w * scaleUsed;
            uploadH = h * scaleUsed;
        }
        gl.glGenTextures(1, pId);
        gl.glBindTexture(GL_TEXTURE_2D, *pId);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, uploadW, uploadH, 0, GL_RGBA, GL_UNSIGNED_BYTE, pPixels);
        gl.glGenerateMipmap(GL_TEXTURE_2D);
        SetSpriteTexParams(gl, upscaled);
    };
    upload(pEntry->mSource, pEntry->mSourceW, pEntry->mSourceH, &pEntry->mId, true);
    if (!pEntry->mRimSource.empty() && pEntry->mRimW > 0)
    {
        upload(pEntry->mRimSource, pEntry->mRimW, pEntry->mSourceH, &pEntry->mRimId, false);
    }
    if (!pEntry->mEndSource.empty() && pEntry->mEndH > 0)
    {
        upload(pEntry->mEndSource, pEntry->mSourceW, pEntry->mEndH, &pEntry->mEndId, false);
    }
    if (!pEntry->mClassSource.empty())
    {
        // The class map stays at the art's own resolution: the shader samples it with NEAREST so a pixel's class
        // never bleeds into its neighbour.
        gl.glGenTextures(1, &pEntry->mClassId);
        gl.glBindTexture(GL_TEXTURE_2D, pEntry->mClassId);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, pEntry->mSourceW, pEntry->mSourceH, 0, GL_RGBA,
                        GL_UNSIGNED_BYTE, &pEntry->mClassSource[0]);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    pEntry->mScale = scaleUsed;
    if (getenv("REG2_3D_CARTEXDBG"))
    {
        fprintf(stderr, "[cartex] %p %dx%d scale %d -> %d\n", pEntry->mKey, pEntry->mSourceW, pEntry->mSourceH,
                previousScale, scaleUsed);
    }
}

static int CartexScaleOverride()
{
    static const int sScale = [] {
        const char* pText = getenv("REG2_3D_CARTEXSCALE");
        if (!pText || !pText[0])
        {
            return 0;
        }
        int scale = atoi(pText);
        if (scale < 1)
        {
            scale = 1;
        }
        if (scale > 8)
        {
            scale = 8;
        }
        return scale;
    }();
    return sScale;
}

// How many art texels per screen pixel a car wants right now: the sprite is 64 texels to the cell and a car fills
// a few hundred pixels, so the closest car on screen decides the density. Returns 0 when the fixed upload mode is
// on (REG2_3D_SPRITEUPSCALE) or the numbers are not usable yet.
static float CarTextureExact(const SpriteTex& entry, float planHeight, float distance, float tanHalfFov, int viewportH)
{
    static const bool sFixed = getenv("REG2_3D_SPRITEUPSCALE") != NULL;
    if (sFixed || entry.mSource.empty() || entry.mSourceH <= 0 || planHeight <= 0.05f || distance <= 0.05f ||
        tanHalfFov <= 0.05f || viewportH <= 0)
    {
        return 0.0f;
    }
    const float srcCar = static_cast<float>(entry.mSourceH) * entry.mRect[3];
    if (srcCar < 1.0f)
    {
        return 0.0f;
    }
    const float pxPerCell = static_cast<float>(viewportH) / (2.0f * distance * tanHalfFov);
    return pxPerCell * planHeight / srcCar;
}

// The tier for one car sprite, chosen from the largest texel demand among the instances that wear it (so two
// copies of the same car at different distances cannot ping-pong the texture every frame). Tiers 2/4/8 with a
// margin around each boundary; a change has to clear the current tier before the sprite is resampled.
static int CarTextureTier(const SpriteTex& entry, float exact)
{
    int tier;
    // `exact` is screen pixels per source texel. The old thresholds (2.75 / 5.5, and 3.3 / 6.6 with hysteresis)
    // let a texture stay one tier below the demand until the car was visibly magnifying its pixels: a 4x upload of
    // a 56-pixel car covered a car 300 screen pixels tall, which is the soft look the models kept. Switching one
    // half-step earlier keeps the upload just above 1:1, with the hysteresis still wide enough not to thrash.
    if (entry.mScale <= 0 || (entry.mScale != 2 && entry.mScale != 4 && entry.mScale != 8))
    {
        tier = exact >= 3.4f ? 8 : (exact >= 1.7f ? 4 : 2);
    }
    else
    {
        tier = entry.mScale;
        if (tier == 2 && exact > 2.4f)
        {
            tier = 4;
        }
        else if (tier == 4 && exact < 1.45f)
        {
            tier = 2;
        }
        else if (tier == 4 && exact > 4.8f)
        {
            tier = 8;
        }
        else if (tier == 8 && exact < 3.2f)
        {
            tier = 4;
        }
    }
    // Do not let the longest edge grow past 2048 texels: a wide bus canvas at 8x still fits, while the cap keeps a
    // huge mod sprite from allocating an outsized target.
    int maxScale = 2048 / (entry.mSourceW > entry.mSourceH ? entry.mSourceW : entry.mSourceH);
    if (maxScale < 1)
    {
        maxScale = 1;
    }
    if (tier > maxScale)
    {
        tier = maxScale;
    }
    return tier;
}

// The sprite cache entry for a key, created (source pixels, opaque rectangle, rim/end strips) but NOT uploaded:
// the draw loop chooses one texture tier per sprite per frame from all the cars wearing it, then uploads once.
// Returns the entry even when the loader failed (mSource empty) so a bad key is not retried every frame.
static SpriteTex* EnsureSpriteEntry(const void* pKey, bool carPaint)
{
    if (SpriteTex* pExisting = FindSpriteEntry(pKey))
    {
        // The same sprite may have been first built for a billboard (raw pixels) and then asked for as a car's plan
        // texture: normalise it now and mark it for one re-upload. The entry is updated in place so keys and textures
        // stay one per sprite.
        if (carPaint && !pExisting->mPaintDone)
        {
            pExisting->mPaintDone = true;
            float paint[3];
            if (AnalyzeCarSpritePaint(pExisting->mSource, pExisting->mSourceW, pExisting->mSourceH, paint,
                                      &pExisting->mClassSource))
            {
                memcpy(pExisting->mPaintColour, paint, sizeof(paint));
                int rimW = 0, rimColumns = 0;
                pExisting->mRimSource = BuildRimStrip(pExisting->mSource.data(), pExisting->mSourceW,
                                                      pExisting->mSourceH, &rimW, &rimColumns);
                pExisting->mRimW = rimW;
                pExisting->mRimColumns = rimColumns;
                int endH = 0, endRear = 0, endFront = 0;
                pExisting->mEndSource = BuildEndStrip(pExisting->mSource.data(), pExisting->mSourceW,
                                                       pExisting->mSourceH, &endH, &endRear, &endFront);
                pExisting->mEndH = endH;
                pExisting->mEndRear = endRear;
                pExisting->mEndFront = endFront;
                pExisting->mNeedsUpload = true;
            }
        }
        return pExisting;
    }
    SpriteSource source;
    // The key that reaches the loader from the draw loop has to be the same kind of object the billboard path hands it
    // (a game STexture). Logged, because a bad key is a crash inside the loader, not an error it can report.
    if (getenv("REG2_3D_SPRITETEXDBG"))
    {
        fprintf(stderr, "[spritetex] key %p\n", pKey);
    }
    if (!sSpriteLoader || !sSpriteLoader(pKey, &source) || !source.mPixels || source.mWidth <= 0 ||
        source.mHeight <= 0)
    {
        SpriteTex failed;
        failed.mKey = pKey;
        failed.mId = 0;
        failed.mRect[0] = failed.mRect[1] = failed.mRect[2] = failed.mRect[3] = 0.0f;
        failed.mTexel[0] = failed.mTexel[1] = 0.0f;
        failed.mRimId = 0;
        failed.mRimColumns = 0;
        failed.mEndId = 0;
        failed.mClassId = 0;
        failed.mEndRear = 0;
        failed.mEndFront = 0;
        failed.mScale = 0;
        failed.mSourceW = failed.mSourceH = 0;
        failed.mRimW = 0;
        failed.mEndH = 0;
        failed.mPaintDone = false;
        failed.mNeedsUpload = false;
        failed.mPaintColour[0] = failed.mPaintColour[1] = failed.mPaintColour[2] = 0.0f;
        sSpriteTextures.push_back(failed);
        return &sSpriteTextures.back();
    }
    SpriteTex entry;
    entry.mKey = pKey;
    entry.mId = 0;
    entry.mRimId = 0;
    entry.mEndId = 0;
    entry.mClassId = 0;
    entry.mScale = 0;
    entry.mRimW = 0;
    entry.mEndH = 0;
    entry.mSourceW = source.mWidth;
    entry.mSourceH = source.mHeight;
    entry.mSource.assign(source.mPixels,
                         source.mPixels + static_cast<size_t>(source.mWidth) * static_cast<size_t>(source.mHeight));
    entry.mPaintDone = false;
    entry.mNeedsUpload = false;
    entry.mPaintColour[0] = entry.mPaintColour[1] = entry.mPaintColour[2] = 0.0f;
    if (carPaint)
    {
        float paint[3];
        if (AnalyzeCarSpritePaint(entry.mSource, entry.mSourceW, entry.mSourceH, paint, &entry.mClassSource))
        {
            memcpy(entry.mPaintColour, paint, sizeof(paint));
            entry.mPaintDone = true;
        }
    }
    // The sprite's own opaque rectangle, from its pixels: the art sits inside the canvas with a margin, and the
    // outer ring of a car sprite is the dark outline — inset it a little so it does not smear onto a flank.
    int minX = source.mWidth, minY = source.mHeight, maxX = -1, maxY = -1;
    for (int y = 0; y < source.mHeight; y++)
    {
        for (int x = 0; x < source.mWidth; x++)
        {
            if ((source.mPixels[static_cast<size_t>(y) * static_cast<size_t>(source.mWidth) + x] >> 24) == 0u)
            {
                continue;
            }
            if (x < minX) minX = x;
            if (x > maxX) maxX = x;
            if (y < minY) minY = y;
            if (y > maxY) maxY = y;
        }
    }
    if (maxX < minX || maxY < minY)
    {
        minX = 0;
        minY = 0;
        maxX = source.mWidth - 1;
        maxY = source.mHeight - 1;
    }
    // The sprite pages are authored at twice the game's sprite pixels; 0.75 of a game pixel is the same inset there
    // as 1.5 in the authoring page the tools measured from.
    const float inset = 0.75f;
    const float spanX = static_cast<float>(maxX - minX) - inset * 2.0f;
    const float spanY = static_cast<float>(maxY - minY) - inset * 2.0f;
    entry.mRect[0] = (static_cast<float>(minX) + inset) / static_cast<float>(source.mWidth);
    entry.mRect[1] = (static_cast<float>(minY) + inset) / static_cast<float>(source.mHeight);
    entry.mRect[2] = spanX / static_cast<float>(source.mWidth);
    entry.mRect[3] = spanY / static_cast<float>(source.mHeight);
    entry.mTexel[0] = 1.0f / static_cast<float>(source.mWidth);
    entry.mTexel[1] = 1.0f / static_cast<float>(source.mHeight);
    // The band's size comes from the sprite's own pixels (BandSize): the strip is as wide as the band the
    // measure is sure about, so no band is stretched over a fixed 16 columns.
    entry.mRimColumns = 0;
    entry.mEndRear = 0;
    entry.mEndFront = 0;
    {
        int rimW = 0, rimColumns = 0;
        entry.mRimSource = BuildRimStrip(entry.mSource.data(), entry.mSourceW, entry.mSourceH, &rimW, &rimColumns);
        entry.mRimW = rimW;
        entry.mRimColumns = rimColumns;
    }
    {
        int endH = 0, endRear = 0, endFront = 0;
        entry.mEndSource = BuildEndStrip(entry.mSource.data(), entry.mSourceW, entry.mSourceH, &endH, &endRear,
                                        &endFront);
        entry.mEndH = endH;
        entry.mEndRear = endRear;
        entry.mEndFront = endFront;
    }
    sSpriteTextures.push_back(entry);
    SpriteTex* pEntry = &sSpriteTextures.back();
    if (getenv("REG2_3D_SPRITEBANDS"))
    {
        fprintf(stderr, "[spritebands] %dx%d rect %.3f %.3f %.3f %.3f texel %.4f %.4f rim %d cols, end rear %d front %d\n",
                source.mWidth, source.mHeight, pEntry->mRect[0], pEntry->mRect[1], pEntry->mRect[2], pEntry->mRect[3],
                pEntry->mTexel[0], pEntry->mTexel[1], pEntry->mRimColumns, pEntry->mEndRear, pEntry->mEndFront);
    }
    return pEntry;
}

GLuint SpriteTexture(const GLFuncs& gl, const void* pKey, int wantedScale = 0, bool carPaint = false)
{
    SpriteTex* pEntry = EnsureSpriteEntry(pKey, carPaint);
    if (!pEntry || pEntry->mSource.empty())
    {
        return 0;
    }
    const bool needsUpload = pEntry->mNeedsUpload || pEntry->mId == 0;
    const int target = wantedScale > 0 ? wantedScale : (needsUpload ? SpriteUpscale() : 0);
    if (target > 0 && (target != pEntry->mScale || pEntry->mNeedsUpload))
    {
        UploadSpriteTextures(gl, pEntry, target);
        pEntry->mNeedsUpload = false;
    }
    return pEntry->mId;
}

bool CarPaintSample(const void* pKey, float out[3])
{
    if (!pKey)
    {
        return false;
    }
    SpriteTex* pEntry = EnsureSpriteEntry(pKey, true);
    if (!pEntry || !pEntry->mPaintDone)
    {
        return false;
    }
    out[0] = pEntry->mPaintColour[0];
    out[1] = pEntry->mPaintColour[1];
    out[2] = pEntry->mPaintColour[2];
    return out[0] + out[1] + out[2] > 0.01f;
}

// ---- the walk cycle: a rotation per joint, applied in the joint's own space ----------------

static void MatIdentity(float m[16])
{
    for (int i = 0; i < 16; i++)
    {
        m[i] = 0.0f;
    }
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}

static void MatMultiply(const float a[16], const float b[16], float out[16])
{
    float r[16];
    for (int col = 0; col < 4; col++)
    {
        for (int row = 0; row < 4; row++)
        {
            float sum = 0.0f;
            for (int k = 0; k < 4; k++)
            {
                sum += a[k * 4 + row] * b[col * 4 + k];
            }
            r[col * 4 + row] = sum;
        }
    }
    memcpy(out, r, sizeof(r));
}

static void MatRotationX(float angle, float out[16])
{
    MatIdentity(out);
    const float c = cosf(angle);
    const float s = sinf(angle);
    out[5] = c;
    out[6] = s;
    out[9] = -s;
    out[10] = c;
}

static void MatRotationZ(float angle, float out[16])
{
    MatIdentity(out);
    const float c = cosf(angle);
    const float s = sinf(angle);
    out[0] = c;
    out[1] = s;
    out[4] = -s;
    out[5] = c;
}

// Yaw about the model's own up axis: the hips and the shoulders turn against each other in a walk, and that twist is
// what makes a body read as walking instead of sliding.
static void MatRotationY(float angle, float out[16])
{
    MatIdentity(out);
    const float c = cosf(angle);
    const float s = sinf(angle);
    out[0] = c;
    out[2] = -s;
    out[8] = s;
    out[10] = c;
}

// Two rotations composed, in the order the joint applies them (the first one is the parent-most).
static void MatTwistAndRoll(float yaw, float roll, float lean, float out[16])
{
    float y[16];
    float z[16];
    float x[16];
    MatRotationY(yaw, y);
    MatRotationZ(roll, z);
    MatRotationX(lean, x);
    float yz[16];
    MatMultiply(y, z, yz);
    MatMultiply(yz, x, out);
}

// The extra motion a joint gets this frame. The rig is Blender's: X bends forward and back (a hanging limb swings
// to -Z, the model's front, on a positive angle), which is what a hip, a knee and an elbow all do when walking; Z is
// roll, the side the arms and the hips move in; Y is the twist of the waist and the shoulders.
//
// The walk is the classic four-part cycle, and every part is a function of the same `phase` (0: the leg passes under
// the body going forward, pi/2: the heel lands, 3*pi/2: the toe leaves the road):
//   thigh   swings with sin, the left leg half a cycle from the right,
//   knee    only ever folds (max(0, sin) — backwards, that is negative about X), most just after the foot leaves
//           the ground and a little again as the weight comes onto the leg,
//   foot    counter-rotates so the sole stays level instead of pointing wherever the shin does,
//   toe     rolls at the push-off,
//   arm     swings against its own side's leg (the elbow bending as the arm comes forward) and hangs a little away
//           from the body — the roll that moves the hand away is positive on the left, whose own axis points the
//           other way, and getting that backwards is what pulled both arms into the chest,
//   hips    roll and bob, the chest rolls the other way, the head stays upright.
// `amp` is 0 for a body standing still — the multiplication by it is what makes a standing pedestrian stand.
static float SmoothStep01(float e0, float e1, float v)
{
    const float t = v < e0 ? 0.0f : (v > e1 ? 1.0f : (v - e0) / (e1 - e0));
    return t * t * (3.0f - 2.0f * t);
}

static void JointAnim(const char* pName, float phase, float amp, float run, float weapon, float attack, float punch,
                      float recoil, float smoke, float out[16])
{
    MatIdentity(out);
    const bool left = strstr(pName, ".L") != NULL;
    const float legPhase = left ? phase : phase + 3.14159265f;
    const float stride = sinf(legPhase);
    // `amp` is the size of the stride (0 standing, 1 a full step) and `run` how far the walk has turned into a run
    // (0 walking, 1 running); the caller takes both from the body's own speed, so a body speeding up lengthens its
    // stride and then bends into the run over the in-between strides instead of snapping from a walk to a run.
    // Running means a longer swing, higher knees, the body leaning into it and the arms bent up — a walking pose at
    // a running pace reads as a body skating across the road.
    run = run < 0.0f ? 0.0f : (run > 1.0f ? 1.0f : run);
    amp = amp < 0.0f ? 0.0f : (amp > 1.0f ? 1.0f : amp);
    const float swing = (0.56f + 0.16f * run) * amp * stride;
    // A knee is never locked: a standing body keeps a slight bend, and the walk folds it over that. Only folding
    // made the supporting leg a straight stick that snapped at the hip.
    const float knee = 0.07f + (0.92f + 0.30f * run) * amp * fmaxf(0.0f, sinf(legPhase + 1.42f)) +
                       0.17f * amp * fmaxf(0.0f, sinf(legPhase + 0.62f));
    const float armStride = -stride;
    // With a gun in his hands a pedestrian does not swing his arms: they carry it in front of him and only give a
    // little with the steps.
    const float armed = weapon > 0.0f ? 1.0f : 0.0f;
    const float armSwing = 0.40f * amp * (1.0f + 0.40f * run) * armStride * (1.0f - 0.80f * armed);
    const float elbow = 0.42f * amp * (0.30f + 0.70f * fmaxf(0.0f, sinf(legPhase + 3.14159265f + 1.15f)));
    // Weapon classes: 1 one-handed gun, 2 two-handed long gun, 3 thrown weapon (molotov, grenade) — which the game's
    // own Punching_4 frames animate as a throw. `attack` is the game's bAttacking (aiming / firing), `recoil` the
    // shot's kick, `punch` the game's Punching_4 frame progress (0..1, negative when the body is not punching).
    const float twoHanded = (weapon > 1.5f && weapon < 2.5f) ? 1.0f : 0.0f;
    const float throwable = weapon > 2.5f ? 1.0f : 0.0f;
    const float recoilClamped = recoil < 0.0f ? 0.0f : (recoil > 1.0f ? 1.0f : recoil);
    float pExt = 0.0f;
    float pWind = 0.0f;
    if (punch >= 0.0f)
    {
        const float t = punch > 1.0f ? 1.0f : punch;
        const float s = sinf(3.14159265f * t);
        pExt = s * s; // 0 at the guard, 1 at the strike, back to the guard
        pWind = 1.0f - SmoothStep01(0.22f, 0.55f, t);
    }
    if (strstr(pName, "Hip"))
    {
        // The leg's swing is split over two joints: the hip takes the larger part and its roll lets the leg splay out
        // a little as the knee comes up, and the thigh finishes the stride. One joint swung the whole leg from a
        // single point and read as a doll's leg.
        MatTwistAndRoll(0.0f, left ? -0.055f * amp - 0.03f * run : 0.055f * amp + 0.03f * run, swing * 0.70f, out);
        return;
    }
    if (strstr(pName, "Thigh"))
    {
        // The thigh also rolls a touch inwards, which is how a leg clears the other one instead of passing through it.
        MatTwistAndRoll(0.0f, left ? -0.035f * amp : 0.035f * amp, swing * 0.30f, out);
        return;
    }
    if (strstr(pName, "Calf"))
    {
        // Backwards: the shin swings behind the knee. The rig hangs the leg along -Y, so a knee fold is negative.
        MatRotationX(-knee, out);
        return;
    }
    if (strstr(pName, "Foot"))
    {
        // The shin has already turned the foot by swing - knee; taking most of that back keeps the sole on the road.
        // The rest is the roll of the foot itself: the toe comes up at the heel strike and lies flat through the
        // stance.
        const float heel = 0.20f * amp * fmaxf(0.0f, sinf(legPhase - 0.35f));
        MatRotationX(-(swing - knee) * 0.85f + heel, out);
        return;
    }
    if (strstr(pName, "Toe"))
    {
        MatRotationX(0.34f * amp * fmaxf(0.0f, sinf(legPhase - 2.95f)), out);
        return;
    }
    if (strstr(pName, "UpperArm"))
    {
        const float away = 0.085f * (0.55f + 0.45f * amp) + 0.07f * run;
        const float bob = 0.05f * amp * sinf(legPhase + 3.14159265f);
        // Smoking (Char_B4_state::Smoking_35, the game's own frames 53+4..7): the right hand comes up to the mouth
        // and stays there for the drag, the other arm hangs as it does at rest. The unarmed idle only: with a gun
        // in his hand he is not lighting up.
        if (smoke > 0.01f && !left && weapon <= 0.0f && punch < 0.0f)
        {
            MatTwistAndRoll(0.0f, away * (1.0f - smoke) + 0.44f * smoke, 0.30f * smoke, out);
            return;
        }
        if (weapon > 0.0f && throwable < 0.5f)
        {
            // The gun's own rest pose points down the hanging arm (weapons/wpn_0..1 are modelled in the fist with the
            // muzzle below the hand), so the arm's total forward rotation is what lays the barrel level: the
            // shoulder carries a little and the elbow most of it. Swinging the whole arm out to two radians — which
            // is what this branch did — pointed the barrel up over his shoulder and read as a zombie walking with
            // both arms straight out. A two-handed weapon brings the left arm across to its fore-end; a pistol
            // keeps the left arm free, swinging with the steps and steadying a little when he aims.
            if (left)
            {
                if (twoHanded > 0.5f)
                {
                    // Across the chest to the fore-end: the support arm reaches further forward than the trigger
                    // arm, and the roll brings the hand in onto the gun instead of floating beside it.
                    MatTwistAndRoll(0.0f, -0.42f, 0.56f + 0.26f * attack + bob, out);
                    return;
                }
                MatTwistAndRoll(0.0f, away * (1.0f - 0.6f * attack),
                                armSwing * (1.0f - 0.7f * attack) + 0.10f * attack, out);
                return;
            }
            if (twoHanded > 0.5f)
            {
                MatTwistAndRoll(0.0f, 0.08f, 0.34f + 0.24f * attack + bob + 0.05f * recoilClamped, out);
            }
            else
            {
                // A one-handed gun hangs low at his side on the walk (the elbow still folded, the muzzle down and
                // forward) and comes up to the aim as he fires.
                const float carry = 0.26f + 0.05f * amp;
                MatTwistAndRoll(0.0f, 0.10f + 0.03f * attack,
                                carry + 0.20f * attack + bob + 0.05f * recoilClamped, out);
            }
            return;
        }
        if (throwable > 0.5f)
        {
            if (left)
            {
                // The lead hand points at the target during the throw; walking it swings as free as any other.
                if (punch >= 0.0f)
                {
                    MatTwistAndRoll(0.0f, -0.20f, 0.40f + 0.55f * pExt, out);
                }
                else
                {
                    MatTwistAndRoll(0.0f, away, armSwing, out);
                }
                return;
            }
            const float bob = 0.04f * amp * sinf(legPhase + 3.14159265f);
            if (punch >= 0.0f)
            {
                // An overhand throw: the arm comes up behind the shoulder and swings forward over it.
                MatTwistAndRoll(0.0f, 0.18f, 0.25f + 1.20f * pExt + 0.45f * pWind, out);
            }
            else
            {
                MatTwistAndRoll(0.0f, 0.08f, 0.22f + 0.10f * attack + bob, out);
            }
            return;
        }
        if (punch >= 0.0f)
        {
            if (left)
            {
                // The other hand guards the face and comes across a little with the strike.
                MatTwistAndRoll(0.0f, -0.28f - 0.10f * pExt, 0.50f + 0.15f * pExt, out);
                return;
            }
            MatTwistAndRoll(0.0f, 0.10f + 0.12f * pExt, 0.20f + 1.15f * pExt, out);
            return;
        }
        MatTwistAndRoll(0.0f, left ? away : -away, armSwing, out);
        return;
    }
    if (strstr(pName, "Shoulder"))
    {
        if (punch >= 0.0f && !left)
        {
            MatTwistAndRoll(0.0f, 0.0f, 0.05f + 0.28f * pExt, out);
            return;
        }
        // The shoulder joint itself rides with the arm, and lifts slightly when the arm comes forward.
        const float roll = armSwing * 0.15f;
        MatTwistAndRoll(0.0f, left ? roll : -roll, 0.06f * amp * fmaxf(0.0f, armStride), out);
        return;
    }
    if (strstr(pName, "ForeArm"))
    {
        if (weapon > 0.0f && throwable < 0.5f)
        {
            // The elbow: folded for the carry, opening to a level barrel as he aims (shoulder + elbow is the barrel's
            // angle — about 1.75 radians for the pistol, 1.8 for the long gun), with the shot's kick folding it back.
            if (left)
            {
                if (twoHanded > 0.5f)
                {
                    MatRotationX(0.80f + 0.15f * attack - 0.05f * recoilClamped, out);
                    return;
                }
                MatRotationX(0.16f + 0.20f * amp + elbow + 0.55f * run + 0.10f * attack, out);
                return;
            }
            if (twoHanded > 0.5f)
            {
                MatRotationX(0.72f + 0.52f * attack + 0.18f * recoilClamped, out);
            }
            else
            {
                MatRotationX(0.62f + 0.66f * attack + 0.22f * recoilClamped + 0.10f * amp * (1.0f - attack), out);
            }
            return;
        }
        if (throwable > 0.5f)
        {
            if (left)
            {
                if (punch >= 0.0f)
                {
                    MatRotationX(0.70f + 0.15f * pExt, out);
                    return;
                }
                MatRotationX(0.16f + 0.20f * amp + elbow + 0.55f * run, out);
                return;
            }
            if (punch >= 0.0f)
            {
                MatRotationX(0.15f + 1.45f * pWind, out);
                return;
            }
            MatRotationX(0.95f + 0.15f * attack, out);
            return;
        }
        if (punch >= 0.0f)
        {
            if (left)
            {
                MatRotationX(1.40f - 0.15f * pExt, out);
                return;
            }
            MatRotationX(0.15f + 1.15f * (1.0f - pExt), out);
            return;
        }
        if (smoke > 0.01f && !left && weapon <= 0.0f && punch < 0.0f)
        {
            // The elbow folds until the hand sits at the mouth, and the wrist tips the cigarette in.
            MatRotationX((0.16f + 0.20f * amp + elbow) * (1.0f - smoke) + 2.05f * smoke, out);
            return;
        }
        // Bent up on a run, where a straight arm flailing at the hip reads as a walk.
        MatRotationX(0.16f + 0.20f * amp + elbow + 0.55f * run, out);
        return;
    }
    if (strstr(pName, "Hand"))
    {
        if (smoke > 0.01f && !left && weapon <= 0.0f && punch < 0.0f)
        {
            MatRotationX(0.10f * amp * fmaxf(0.0f, sinf(legPhase + 3.14159265f + 0.2f)) * (1.0f - smoke) + 0.30f * smoke,
                         out);
            return;
        }
        if (punch >= 0.0f)
        {
            if (left)
            {
                MatRotationX(0.10f - 0.10f * pExt, out);
            }
            else if (throwable > 0.5f)
            {
                MatRotationX(0.25f - 0.35f * pExt + 0.35f * pWind, out);
            }
            else
            {
                MatRotationX(0.10f + 0.20f * pExt, out);
            }
            return;
        }
        // The wrist follows the forearm with a lag, so the hand does not look welded on.
        MatRotationX(0.10f * amp * fmaxf(0.0f, sinf(legPhase + 3.14159265f + 0.2f)), out);
        return;
    }
    if (strstr(pName, "Pelvis"))
    {
        float yaw = 0.10f * amp * stride;
        if (punch >= 0.0f && throwable < 0.5f)
        {
            yaw -= 0.10f * pExt;
        }
        // A hip drops and rises twice per cycle, rolls towards the leg that is carrying the weight, and the whole
        // pelvis turns with the leading leg. The bob is a translation: the body sinks into the step instead of only
        // turning. A runner leans into it from the ankles up, so the pelvis carries the first part of that lean.
        // The torso points up (+Y) and the model's front is -Z: a positive X rotation tilts it towards +Z, i.e.
        // backwards. Leaning forward is the negative angle (the hanging limbs are the other way round — they point
        // down, so a positive angle swings them forward).
        MatTwistAndRoll(yaw, 0.055f * amp * sinf(phase), -0.05f * run + 0.015f * recoilClamped, out);
        out[13] -= 0.0075f * amp * (1.0f - cosf(2.0f * phase));
        return;
    }
    if (strstr(pName, "Spine3"))
    {
        // The back bends and twists through three joints between the waist and the chest (Spine, Spine2, Spine3):
        // the chest's share of the twist, the roll and the lean is divided between them, so a running or aiming body
        // curves along the back instead of hinging at the waist.
        float yaw = -0.04f * amp * stride;
        if (punch >= 0.0f)
        {
            yaw += throwable > 0.5f ? (0.06f * pWind - 0.05f * (1.0f - pWind)) : -0.05f * pExt;
        }
        MatTwistAndRoll(yaw, -0.04f * amp * sinf(phase), -(0.02f * amp + 0.07f * run), out);
        return;
    }
    if (strstr(pName, "Spine2"))
    {
        float yaw = -0.04f * amp * stride;
        if (punch >= 0.0f)
        {
            yaw += throwable > 0.5f ? (0.05f * pWind - 0.04f * (1.0f - pWind)) : -0.05f * pExt;
        }
        MatTwistAndRoll(yaw, -0.04f * amp * sinf(phase), -(0.02f * amp + 0.06f * run) + 0.02f * recoilClamped, out);
        return;
    }
    if (strstr(pName, "Spine"))
    {
        float yaw = -0.05f * amp * stride;
        if (punch >= 0.0f)
        {
            if (throwable > 0.5f)
            {
                yaw += 0.12f * pWind - 0.10f * (1.0f - pWind);
            }
            else
            {
                yaw -= 0.10f * pExt;
            }
        }
        // The waist takes the pelvis' twist back out, so the chest turns less than the hips do, and it adds to the
        // forward lean of a run (pelvis 0.05 + spine 0.06 + Spine2 0.06 + Spine3 0.07 + chest 0.21 is about 19
        // degrees over the legs, which is what running looks like from the side).
        MatTwistAndRoll(yaw, -0.07f * amp * sinf(phase), -0.06f * run + 0.02f * recoilClamped, out);
        return;
    }
    if (strstr(pName, "Chest"))
    {
        float yaw = -0.10f * amp * stride * (1.0f - 0.6f * armed);
        float lean = -(0.05f * amp + 0.21f * run + 0.05f * attack);
        if (weapon > 0.0f && throwable < 0.5f)
        {
            // Aiming squares the shoulders on the target; a long gun turns the body slightly into the stock, and
            // the kick of a shot lifts the chest back off it.
            lean -= 0.06f * attack;
            yaw += 0.06f * twoHanded * attack;
            lean += (0.05f + 0.06f * twoHanded) * recoilClamped;
        }
        if (punch >= 0.0f)
        {
            if (throwable > 0.5f)
            {
                // Wind the right shoulder back, then drive it forward with the throw.
                yaw += 0.32f * pWind - 0.34f * pExt;
            }
            else
            {
                yaw -= 0.34f * pExt;
            }
            lean -= 0.12f * pExt;
        }
        // The roll of the shoulders against the hips, a small lean into the step, and the shoulders leading the
        // opposite arm: the yaw is what a real walk shows from above, and it was missing here. Running bends the
        // body forward over the legs; attacking squares the shoulders up on the target.
        MatTwistAndRoll(yaw, 0.12f * amp * sinf(phase), lean, out);
        return;
    }
    if (strstr(pName, "Neck2"))
    {
        float yaw = 0.025f * amp * stride;
        if (punch >= 0.0f)
        {
            yaw += throwable > 0.5f ? (-0.05f * pWind + 0.05f * pExt) : 0.05f * pExt;
        }
        MatTwistAndRoll(yaw, -0.015f * amp * sinf(phase), 0.015f * amp, out);
        return;
    }
    if (strstr(pName, "Neck"))
    {
        float yaw = 0.04f * amp * stride;
        if (punch >= 0.0f)
        {
            yaw += throwable > 0.5f ? (-0.12f * pWind + 0.12f * pExt) : 0.12f * pExt;
        }
        // The neck takes a part of the chest's motion back, which keeps the head steady while the body moves under it.
        MatTwistAndRoll(yaw, -0.03f * amp * sinf(phase), 0.03f * amp, out);
        return;
    }
    if (strstr(pName, "Head"))
    {
        float yaw = 0.05f * amp * stride;
        if (punch >= 0.0f)
        {
            yaw += throwable > 0.5f ? (-0.10f * pWind + 0.10f * pExt) : 0.10f * pExt;
        }
        // A smoker dips his head a little towards the cigarette.
        MatTwistAndRoll(yaw, -0.05f * amp * sinf(phase),
                        0.02f * amp * (1.0f - cosf(2.0f * phase)) - 0.12f * smoke, out);
        return;
    }
    return;
}

// How a body lies once it has gone down, from the game's own lying sprites (Char::UpdateAnimState writes
// baseId + 72 / 80 / 156 / 157: lying on the floor, lying pose 14, 19 and 20). In all four the arms are up beside
// the head with the elbows out and the legs trail — the sprite is not a body folded straight. `pose` 1 is the twisted
// pair (19, 20): one leg drawn up and the arm on that side across the body. `t` runs 0..1 over the fall, so the
// limbs go limp while the body tips instead of appearing folded.
static void ProneAnim(const char* pName, float t, int pose, float out[16])
{
    MatIdentity(out);
    const float k = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    if (k <= 0.0f)
    {
        return;
    }
    const bool left = strstr(pName, ".L") != NULL;
    // One side of the twisted pose: the left leg is drawn up and the right arm comes across the chest.
    const float twist = pose ? 1.0f : 0.0f;
    if (strstr(pName, "Hip"))
    {
        // The sprawl bends at the hip as well as the thigh, so a lying leg is not one straight stick off the pelvis.
        const float roll = (left ? -0.08f : 0.08f) * k;
        const float bend = (left ? 0.12f + 0.18f * twist : 0.03f - 0.03f * twist) * k;
        MatTwistAndRoll(0.0f, roll, bend, out);
        return;
    }
    if (strstr(pName, "Thigh"))
    {
        const float roll = (left ? -0.16f : 0.16f) * k;
        const float bend = (left ? 0.20f + 0.30f * twist : 0.06f - 0.05f * twist) * k;
        MatTwistAndRoll(0.0f, roll, bend, out);
        return;
    }
    if (strstr(pName, "Calf"))
    {
        const float knee = (left ? 0.30f + 0.55f * twist : 0.12f - 0.08f * twist) * k;
        MatRotationX(-knee, out);
        return;
    }
    if (strstr(pName, "Foot"))
    {
        MatRotationX((left ? 0.16f : 0.22f) * k, out);
        return;
    }
    if (strstr(pName, "UpperArm"))
    {
        // A lying body's arms lie on the ground with it. The sprawl is sideways — the roll about the body's own
        // front-back axis — because the whole body is tipped over by uProne: an arm raised about X in the body's own
        // frame (the old 2.3 radians, "up beside the head") pointed straight up out of the pavement on a body lying
        // on its back, and straight down through it on a body on its face, with the shoulder torn open where the
        // upper arm had swung that far. Roll moves the hand away from the body on the left, and in on the right
        // (JointAnim's own sign), so the sprawl takes the side's own sign.
        float roll = (left ? 1.05f : -1.05f);
        float lean = 0.0f;
        if (twist > 0.5f)
        {
            if (left)
            {
                // The left arm is thrown up beside the head (still in the ground's plane).
                roll = 1.50f;
                lean = -0.30f;
            }
            else
            {
                // The right arm folds in across the chest.
                roll = 0.45f;
                lean = 0.35f;
            }
        }
        MatTwistAndRoll(0.0f, roll * k, lean * k, out);
        return;
    }
    if (strstr(pName, "Shoulder"))
    {
        MatTwistAndRoll(0.0f, 0.0f, 0.10f * k, out);
        return;
    }
    if (strstr(pName, "ForeArm"))
    {
        // The elbow folds over the ground, not up off it: a modest bend, a little more on the arm drawn across the
        // chest in the twisted pose.
        const float elbow = (left ? 0.55f + 0.45f * twist : 0.85f + 0.55f * twist) * k;
        MatRotationX(elbow, out);
        return;
    }
    if (strstr(pName, "Hand"))
    {
        MatRotationX(0.15f * k, out);
        return;
    }
    if (strstr(pName, "Spine3"))
    {
        MatTwistAndRoll(0.04f * twist * k, 0.0f, 0.03f * k, out);
        return;
    }
    if (strstr(pName, "Spine2"))
    {
        MatTwistAndRoll(0.06f * twist * k, 0.0f, 0.05f * k, out);
        return;
    }
    if (strstr(pName, "Chest"))
    {
        MatTwistAndRoll(0.12f * twist * k, 0.0f, 0.06f * k, out);
        return;
    }
    if (strstr(pName, "Neck2"))
    {
        MatTwistAndRoll(-0.08f * k, 0.0f, 0.0f, out);
        return;
    }
    if (strstr(pName, "Neck"))
    {
        MatTwistAndRoll(-0.20f * k, 0.0f, 0.0f, out);
        return;
    }
    if (strstr(pName, "Head"))
    {
        // The head lies on its side: turned about the body's long axis (roll), with the chin dropped.
        MatTwistAndRoll(-0.25f * k, 0.35f * k, 0.10f * k, out);
        return;
    }
    if (strstr(pName, "Pelvis"))
    {
        MatTwistAndRoll(0.0f, 0.06f * twist * k, 0.0f, out);
        return;
    }
    return;
}

// The jump, and the vault over a vehicle: `t` runs 0..1 through the frames of the game's own jump (Char::DoJump
// sets Char_Anim_state::Jumping_5 and plays five of them). Both legs fold under the body in a jump; in a vault the
// legs sweep to one side and the leading arm reaches down onto the bonnet. The pose fades in and out with
// sin(pi*t), so the frame the jump starts and the frame it lands are the standing body again.
static void JumpAnim(const char* pName, float t, bool vault, float out[16])
{
    MatIdentity(out);
    const bool left = strstr(pName, ".L") != NULL;
    const float clamped = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    const float rise = sinf(3.14159265f * clamped);
    if (strstr(pName, "Hip"))
    {
        // The legs fold at the hip and the knee as they do in the walk: the hip takes the larger part of the swing.
        const float lead = left == vault ? 1.0f : (vault ? 0.55f : 0.72f);
        const float roll = (vault ? (left ? -0.30f : -0.12f) : (left ? -0.06f : 0.06f)) * rise;
        MatTwistAndRoll(0.0f, roll * 0.7f, 0.66f * rise * lead, out);
        return;
    }
    if (strstr(pName, "Thigh"))
    {
        const float lead = left == vault ? 1.0f : (vault ? 0.55f : 0.72f);
        const float roll = (vault ? (left ? -0.30f : -0.12f) : (left ? -0.06f : 0.06f)) * rise;
        MatTwistAndRoll(0.0f, roll * 0.3f, 0.29f * rise * lead, out);
        return;
    }
    if (strstr(pName, "Calf"))
    {
        const float fold = left == vault ? 0.95f : 0.70f;
        MatRotationX(-(0.20f + fold * rise) * (0.35f + 0.65f * rise), out);
        return;
    }
    if (strstr(pName, "Foot"))
    {
        // Toes pointed down in the air.
        MatRotationX(-0.30f * rise, out);
        return;
    }
    if (strstr(pName, "Toe"))
    {
        MatRotationX(0.10f * rise, out);
        return;
    }
    if (strstr(pName, "UpperArm"))
    {
        float pitch = 0.60f * rise;
        float roll = (left ? 0.40f : -0.40f) * rise;
        if (vault)
        {
            pitch = (left ? 1.15f : 0.30f) * rise;
            roll = (left ? -0.30f : -0.60f) * rise;
        }
        MatTwistAndRoll(0.0f, roll, pitch, out);
        return;
    }
    if (strstr(pName, "Shoulder"))
    {
        MatTwistAndRoll(0.0f, 0.0f, 0.10f * rise, out);
        return;
    }
    if (strstr(pName, "ForeArm"))
    {
        MatRotationX(vault && left ? 0.20f * rise : (0.35f + 0.60f * rise) * rise, out);
        return;
    }
    if (strstr(pName, "Hand"))
    {
        MatRotationX(0.12f * rise, out);
        return;
    }
    if (strstr(pName, "Pelvis"))
    {
        MatTwistAndRoll(0.0f, 0.0f, -(vault ? 0.20f : 0.10f) * rise, out);
        out[13] -= 0.012f * rise;
        return;
    }
    if (strstr(pName, "Spine2"))
    {
        // Half the bend of the joint below it: the back curls through two joints, as it does in the walk, instead of
        // bending the same angle twice at the waist.
        MatTwistAndRoll(0.0f, 0.0f, -0.06f * rise, out);
        return;
    }
    if (strstr(pName, "Spine3"))
    {
        // The third spine joint takes part of the back's curl in the air, as it does in the walk.
        MatTwistAndRoll(0.0f, 0.0f, -0.06f * rise, out);
        return;
    }
    if (strstr(pName, "Spine"))
    {
        MatTwistAndRoll(0.0f, 0.0f, -0.10f * rise, out);
        return;
    }
    if (strstr(pName, "Chest"))
    {
        MatTwistAndRoll(0.0f, 0.0f, -(vault ? 0.18f : 0.08f) * rise, out);
        return;
    }
    if (strstr(pName, "Neck2"))
    {
        MatTwistAndRoll(0.0f, 0.0f, 0.05f * rise, out);
        return;
    }
    if (strstr(pName, "Neck"))
    {
        MatTwistAndRoll(0.0f, 0.0f, 0.10f * rise, out);
        return;
    }
    if (strstr(pName, "Head"))
    {
        MatTwistAndRoll(0.0f, 0.0f, 0.12f * rise, out);
        return;
    }
    return;
}


// The skinning palette: pose(joint) * inverseBind, the pose built from the rest transforms stored with the model.
// The poses the game's own animation states play that the walk cannot carry: getting into a car or dragging its
// driver out (Char_Anim_state Entering_Car_6 / Exiting_Car_7 / Getting_pulled_out_of_car_8 / Carjacking_9, frames
// 0..7) and being electrocuted (Electrocuted_17). `climb` picks which of the three car poses, `t` how far through
// its frames, and `shock` how far the body is locked by the current, which shakes on `clock`. Like ProneAnim it
// returns a local-space animation matrix the caller multiplies into the joint's own animation.
static void CarPoseAnim(const char* pName, int climb, float t, float shock, float clock, float out[16])
{
    MatIdentity(out);
    if (climb <= 0 && shock <= 0.01f)
    {
        return;
    }
    const bool left = strstr(pName, ".L") != NULL;
    if (shock > 0.01f)
    {
        // The body locks: legs straight and together, arms pinned to the sides with the hands curled in, the head
        // tipped back, and the whole pose quivering — the jitter runs through every joint on the same fast clock so
        // the frame reads as one body shaking and not as a dance.
        const float s = shock;
        const float j1 = sinf(clock * 39.0f) * 0.07f * s;
        const float j2 = sinf(clock * 33.0f + 1.1f) * 0.06f * s;
        if (strstr(pName, "Hip"))
        {
            MatTwistAndRoll(j1, (left ? -0.02f : 0.02f) * s, -0.06f * s + j2, out);
            return;
        }
        if (strstr(pName, "Thigh"))
        {
            MatTwistAndRoll(0.0f, (left ? -0.03f : 0.03f) * s, 0.05f * s + j2 * 0.6f, out);
            return;
        }
        if (strstr(pName, "Calf"))
        {
            MatRotationX(-0.05f * s - 0.03f * s * (j1 / 0.07f), out);
            return;
        }
        if (strstr(pName, "UpperArm"))
        {
            // Arms clamped to the ribs, elbows out: the current pulls them back against the body.
            MatTwistAndRoll(0.0f, (left ? -0.16f : 0.16f) * s, -0.18f * s + j1, out);
            return;
        }
        if (strstr(pName, "ForeArm"))
        {
            MatRotationX(0.45f * s + j2, out);
            return;
        }
        if (strstr(pName, "Hand"))
        {
            MatRotationX(0.30f * s, out);
            return;
        }
        if (strstr(pName, "Spine"))
        {
            // The back arches and the frame shakes side to side.
            MatTwistAndRoll(j1 * 0.8f, j2 * 0.5f, 0.05f * s, out);
            return;
        }
        if (strstr(pName, "Chest"))
        {
            MatTwistAndRoll(j1 * 0.6f, j2 * 0.4f, 0.08f * s, out);
            return;
        }
        if (strstr(pName, "Neck") || strstr(pName, "Head"))
        {
            MatTwistAndRoll(-j1, 0.0f, 0.14f * s, out);
            return;
        }
        return;
    }
    // The car poses run over the sprite's eight frames: `t` 0 the standing body at the door, 1 folded into the seat.
    const float k = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    if (climb == 2)
    {
        // Getting out is the same climb backwards, with the body rising onto its feet at the door.
        const float in = 1.0f - k;
        if (strstr(pName, "Pelvis"))
        {
            MatTwistAndRoll(0.0f, 0.0f, -0.42f * in, out);
            out[13] -= 0.14f * in;
            return;
        }
        if (strstr(pName, "Hip"))
        {
            MatTwistAndRoll(0.0f, left ? -0.10f * in : 0.10f * in, (left ? 0.30f : 0.62f) * in, out);
            return;
        }
        if (strstr(pName, "Thigh"))
        {
            MatTwistAndRoll(0.0f, left ? -0.06f * in : 0.06f * in, (left ? 0.14f : 0.26f) * in, out);
            return;
        }
        if (strstr(pName, "Calf"))
        {
            MatRotationX(-(left ? 0.55f : 0.95f) * in, out);
            return;
        }
        if (strstr(pName, "UpperArm"))
        {
            MatTwistAndRoll(0.0f, (left ? -0.12f : 0.12f) * in, (left ? 0.95f : 0.80f) * in, out);
            return;
        }
        if (strstr(pName, "ForeArm"))
        {
            MatRotationX(0.75f * in, out);
            return;
        }
        if (strstr(pName, "Spine"))
        {
            MatTwistAndRoll(0.0f, 0.0f, -0.10f * in, out);
            return;
        }
        if (strstr(pName, "Chest"))
        {
            MatTwistAndRoll(0.0f, 0.0f, -0.12f * in, out);
            return;
        }
        return;
    }
    if (climb == 3)
    {
        // Pulled out through the window (Getting_pulled_out_of_car_8): upright, hauled backwards off his feet with
        // both arms flung out and the legs trailing.
        if (strstr(pName, "Pelvis"))
        {
            MatTwistAndRoll(0.0f, 0.0f, 0.16f * k, out);
            return;
        }
        if (strstr(pName, "Hip"))
        {
            MatTwistAndRoll(0.0f, left ? -0.16f * k : 0.16f * k, (left ? -0.24f : -0.10f) * k, out);
            return;
        }
        if (strstr(pName, "Thigh"))
        {
            MatTwistAndRoll(0.0f, left ? -0.10f * k : 0.10f * k, (left ? -0.10f : -0.04f) * k, out);
            return;
        }
        if (strstr(pName, "Calf"))
        {
            MatRotationX(-(left ? 0.45f : 0.75f) * k, out);
            return;
        }
        if (strstr(pName, "UpperArm"))
        {
            MatTwistAndRoll(0.0f, (left ? -0.55f : 0.55f) * k, (left ? 1.35f : 1.15f) * k, out);
            return;
        }
        if (strstr(pName, "ForeArm"))
        {
            MatRotationX((left ? 0.55f : 0.35f) * k, out);
            return;
        }
        if (strstr(pName, "Chest"))
        {
            MatTwistAndRoll(0.0f, 0.0f, 0.10f * k, out);
            return;
        }
        return;
    }
    if (climb != 1)
    {
        return;
    }
    // Getting in, and a carjacking through the same eight frames: the head and shoulders duck into the doorway,
    // one knee comes up onto the sill, the arms reach in for the wheel, and the body folds down into the seat.
    const float fold = SmoothStep01(0.05f, 0.85f, k);
    if (strstr(pName, "Pelvis"))
    {
        MatTwistAndRoll(0.0f, 0.0f, -0.50f * fold, out);
        out[13] -= 0.16f * fold;
        return;
    }
    if (strstr(pName, "Hip"))
    {
        MatTwistAndRoll(0.0f, left ? -0.08f * fold : 0.08f * fold, (left ? 0.26f : 0.70f) * fold, out);
        return;
    }
    if (strstr(pName, "Thigh"))
    {
        MatTwistAndRoll(0.0f, left ? -0.05f * fold : 0.05f * fold, (left ? 0.12f : 0.34f) * fold, out);
        return;
    }
    if (strstr(pName, "Calf"))
    {
        MatRotationX(-(left ? 0.40f : 1.10f) * fold, out);
        return;
    }
    if (strstr(pName, "Foot"))
    {
        MatRotationX((left ? 0.10f : 0.24f) * fold, out);
        return;
    }
    if (strstr(pName, "UpperArm"))
    {
        MatTwistAndRoll(0.0f, (left ? -0.10f : 0.10f) * fold, (left ? 0.90f : 0.78f) * fold, out);
        return;
    }
    if (strstr(pName, "ForeArm"))
    {
        MatRotationX(0.65f * fold, out);
        return;
    }
    if (strstr(pName, "Spine"))
    {
        MatTwistAndRoll(0.0f, 0.0f, -0.12f * fold, out);
        return;
    }
    if (strstr(pName, "Chest"))
    {
        MatTwistAndRoll(0.0f, 0.0f, -0.14f * fold, out);
        return;
    }
    if (strstr(pName, "Neck") || strstr(pName, "Head"))
    {
        MatTwistAndRoll(0.0f, 0.0f, 0.10f * fold, out);
        return;
    }
}

static int BuildBones(const PortModels3D::Model* pModel, float phase, float amp, float run, float jump, bool vault,
                      float weapon, float attack, float punch, float recoil, float prone, int pronePose, float smoke,
                      float out[32 * 16], float* pHandMatrix, int climb, float climbT, float shock)
{
    const int count = static_cast<int>(pModel->mJoints.size());
    if (count <= 0)
    {
        return 0;
    }
    // The ped rig has 27 bones (three spine joints, a two-joint neck, a hip and a thigh per leg, a shoulder, a hand
    // and a toe per limb); the shader takes 32, so there is room for another joint without touching the shader.
    const int limit = count < 32 ? count : 32;
    float global[32][16];
    bool done[32];
    for (int j = 0; j < limit; j++)
    {
        done[j] = false;
        MatIdentity(global[j]);
    }
    for (int step = 0; step < limit; step++)
    {
        for (int j = 0; j < limit; j++)
        {
            if (done[j])
            {
                continue;
            }
            const int parent = pModel->mJoints[static_cast<size_t>(j)].mParent;
            if (parent >= 0 && parent < limit && !done[parent])
            {
                continue;
            }
            float anim[16];
            // A body in the air has its own pose: the walk is not blended into it, the jump fades in and out of the
            // standing body on its own.
            if (jump > 0.0f)
            {
                JumpAnim(pModel->mJoints[static_cast<size_t>(j)].mName, jump, vault, anim);
            }
            else
            {
                JointAnim(pModel->mJoints[static_cast<size_t>(j)].mName, phase, amp, run, weapon, attack, punch,
                          recoil, smoke, anim);
                if (climb > 0 || shock > 0.01f)
                {
                    // `phase` is the clock the electrocuted body shakes on (the caller adds to it while the current
                    // holds him): a standing body has no stride for it to drive.
                    float pose[16];
                    CarPoseAnim(pModel->mJoints[static_cast<size_t>(j)].mName, climb, climbT, shock, phase, pose);
                    MatMultiply(pose, anim, anim);
                }
                if (prone > 0.01f)
                {
                    // Going down: the limbs fold into the sprawl of the sprite's own lying poses over the fall.
                    float lie[16];
                    ProneAnim(pModel->mJoints[static_cast<size_t>(j)].mName, prone, pronePose, lie);
                    MatMultiply(lie, anim, anim);
                }
            }
            float local[16];
            MatMultiply(pModel->mJoints[static_cast<size_t>(j)].mRest, anim, local);
            if (parent >= 0 && parent < limit)
            {
                MatMultiply(global[parent], local, global[j]);
            }
            else
            {
                memcpy(global[j], local, sizeof(local));
            }
            done[j] = true;
        }
    }
    for (int j = 0; j < limit; j++)
    {
        MatMultiply(global[j], pModel->mJoints[static_cast<size_t>(j)].mInverseBind, &out[j * 16]);
    }
    if (pHandMatrix)
    {
        // The right hand's own matrix, rest model space to posed model space: a weapon authored in the rest pose
        // goes through the same matrix as the hand's own vertices, so it sits in the fist and moves with it.
        int hand = -1;
        for (int j = 0; j < limit; j++)
        {
            const char* pName = pModel->mJoints[static_cast<size_t>(j)].mName;
            if (pName && strcmp(pName, "Hand.R") == 0)
            {
                hand = j;
                break;
            }
        }
        memcpy(pHandMatrix, &out[(hand >= 0 ? hand : 0) * 16], sizeof(float) * 16);
    }
    return limit;
}

// How opaque a body at this distance from the eye is drawn. The game draws a pedestrian's or a car's sprite only
// while it is inside its own drawing range, and the 3D model used to appear and vanish on exactly that frame — a body
// popping into the street a few metres ahead. The last couple of cells of that range fade instead: 1 inside, 0 at
// the edge. The range is the top-down view's own (about twenty cells of screen around the player, +REG2_3D_FADEDIST
// changes the width of the fade band).
// The band over which a body close to the eye fades out of the way: nothing is drawn inside the inner edge, and the
// body is fully there again a little under a cell away (the player's own model is what the boom pushes through).
static const float kNearFadeStart = 0.22f;
static const float kNearFadeEnd = 0.86f;

static float FadeAt(float distance)
{
    static const float sFade = [] {
        float fade = 1.6f;
        if (const char* pWidth = getenv("REG2_3D_FADEDIST"))
        {
            fade = static_cast<float>(atof(pWidth));
            if (fade < 0.2f)
            {
                fade = 0.2f;
            }
        }
        return fade;
    }();
    const float fade = sFade;
    // The game's own drawing range, in cells, measured from the bodies it hands the 3D view: it draws the sprites
    // within about ten and a half cells of the player (REG2_3D_FADEDBG prints the range it is seeing). The model of a
    // pedestrian or a car is drawn exactly as long as its sprite is, so the fade sits just inside that edge.
    const float edge = 10.6f;
    if (distance <= edge - fade)
    {
        return 1.0f;
    }
    if (distance >= edge)
    {
        return 0.0f;
    }
    const float t = (edge - distance) / fade;
    return t * t * (3.0f - 2.0f * t);
}

void Draw(const GLFuncs& gl)
{
    if (!sReady || sInstances.empty())
    {
        return;
    }
    static const bool sModelDbg = getenv("REG2_3D_MODELDBG") != nullptr;
    const bool dbg = sModelDbg;
    if (dbg)
    {
        fprintf(stderr, "[modeldbg] start: err %d, program %u ok %d\n", (int)gl.glGetError(), sProgram.mId,
                sProgram.mOk ? 1 : 0);
    }
    gl.glUseProgram(sProgram.mId);
    PortPass3D::UploadLight(gl, sLight);
    gl.glUniform1f(uReflectionClipOn, PortPass3D::ReflectionClipOn() ? 1.0f : 0.0f);
    gl.glUniform1f(uReflectionClipZ, PortPass3D::ReflectionClipZ());
    static bool sDbgLogged;
    if (!sDbgLogged && getenv("REG2_3D_MODELDBG"))
    {
        sDbgLogged = true;
        for (size_t i = 0; i < sInstances.size(); i++)
        {
            const Instance& instance = sInstances[i];
            BuildModel(gl, instance.mModel);
            const PortModels3D::Model* pModel = PortModels3D::Get(instance.mModel);
            size_t meshes = pModel ? pModel->mMeshes.size() : 0;
            size_t indices = 0;
            for (size_t m = 0; m < meshes; m++)
            {
                indices += pModel->mMeshes[m].mIdx.size();
            }
            fprintf(stderr,
                    "[modeldbg] instance %zu: model %d at %.2f %.2f %.2f scale %.3f angle %.3f; meshes %zu gpu %zu, "
                    "indices %zu, uv %d; uniforms off %.0f/%.0f/%.0f/%.0f/%.0f err %d\n",
                    i, instance.mModel, instance.mX, instance.mY, instance.mZ, instance.mScale, instance.mAngle, meshes,
                    sModels[static_cast<size_t>(instance.mModel)].mMeshes.size(), indices,
                    pModel ? (pModel->mHasUv ? 1 : 0) : -1, (float)uOffset, (float)uScale, (float)uAngle,
                    (float)uColour, (float)uHasTexture, (int)gl.glGetError());
            if (meshes > 0)
            {
                const PortModels3D::Mesh& mesh0 = pModel->mMeshes[0];
                fprintf(stderr, "[modeldbg]   mesh0 min %.3f %.3f %.3f max %.3f %.3f %.3f\n", mesh0.mMin[0],
                        mesh0.mMin[1], mesh0.mMin[2], mesh0.mMax[0], mesh0.mMax[1], mesh0.mMax[2]);
            }
        }
    }
    const bool shadowPass = PortPass3D::ShadowPass();
    // The lamp depth passes run over the same models (see BeginLampShadows): the shader projects into the light's own
    // perspective instead of the camera's, exactly as it does for the sun.
    const bool lampPass = PortPass3D::LampShadowPass();
    // Cull shadow casters to the shadow box/ball being drawn: the near sun cascade (48 cells) and the top-down
    // box (26) used to receive every map tree and model as vertices, only for the GPU to clip them. A lamp pass
    // keeps only its own pool. The 1.42 factor covers the corners of the square sun box.
    const bool casterCull = shadowPass || lampPass;
    const PortPass3D::Vec3 cullCentre = lampPass ? PortPass3D::LampShadowCentre() : PortPass3D::ShadowCentre();
    const float cullReach = lampPass ? PortPass3D::LampShadowReach() : PortPass3D::ShadowExtent() * 1.42f + 8.0f;
    if (sModelDbg)
    {
        static int sLogged;
        if (sLogged < 4)
        {
            sLogged++;
            fprintf(stderr, "[modeldbg] draw: shadow %d, instances %d\n", shadowPass ? 1 : 0,
                    static_cast<int>(sInstances.size()));
        }
    }

    // The sprites pass: visible billboards, and in the depth passes the same sprites as upright cards at their own
    // angle (alpha-tested in the fragment shader) so a fence, a lamp post, a bin or a pick-up casts its own shape
    // into the sun's map the way the top-down view does — the 3D depth pass used to skip sprites entirely, which
    // is why 3D shadows lost every decoration shadow the top-down view has. Ground decals (mFlat) and sprites the
    // game does not shadow (mSpriteShadow false) stay out — unless a flat card asks for a shadow of its own
    // (AddFlatSprite's castsShadow: a picture laid flat that is still meant to be seen, raised off the floor). It
    // runs before the models, which is how the game's own layer is ordered too.
    if (sSpriteProgram != 0)
    {
        const bool depthPass = shadowPass || lampPass;
        // REG2_3D_NOSPRITECASTERS=1: comparison switch — the depth pass draws no sprite cards (what the 3D view did
        // before: only the world and the models cast).
        static const bool sNoSpriteCasters = getenv("REG2_3D_NOSPRITECASTERS") != nullptr;
        const bool spriteCasters = depthPass && !sNoSpriteCasters;
        bool any = false;
        for (size_t i = 0; i < sInstances.size(); i++)
        {
            const Instance& instance = sInstances[i];
            if (instance.mSpriteKey && !instance.mFlame &&
                (!depthPass || (spriteCasters && instance.mSpriteShadow)))
            {
                any = true;
                break;
            }
        }
        if (any)
        {
            // A sprite card is one quad with one winding: any culling the depth pass arrived with threw every one of
            // them away, so a fence, a sign or a pick-up cast no shadow at all. The cards and the models that follow
            // both draw with culling off in a depth pass.
            if (depthPass)
            {
                gl.glDisable(GL_CULL_FACE);
            }
            gl.glUseProgram(sSpriteProgram);
            PortPass3D::UploadLight(gl, sSpriteLight);
            gl.glUniform1f(sSpriteShadowPass, shadowPass ? 1.0f : (lampPass ? 2.0f : 0.0f));
            gl.glUniform1f(sSpriteReflectionClipOn, PortPass3D::ReflectionClipOn() ? 1.0f : 0.0f);
            gl.glUniform1f(sSpriteReflectionClipZ, PortPass3D::ReflectionClipZ());
            gl.glUniform1f(sSpriteEmissive, 0.0f);
            gl.glUniform4f(sSpriteTint, 1.0f, 1.0f, 1.0f, 1.0f);
            gl.glUniform1f(sSpriteSoft, 0.0f);
            gl.glUniform1i(sSpriteSheet, 0);
            gl.glBindSampler(0, 0);
            gl.glBindSampler(1, 0);
            gl.glBindSampler(7, 0);
            gl.glActiveTexture(GL_TEXTURE0);
            gl.glBindVertexArray(sSpriteVao);
            gl.glBindBuffer(GL_ARRAY_BUFFER, sSpriteVbo);
            gl.glEnableVertexAttribArray(0);
            gl.glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 4, reinterpret_cast<const void*>(0));
            gl.glEnableVertexAttribArray(1);
            gl.glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 4,
                                     reinterpret_cast<const void*>(sizeof(float) * 2));
            gl.glActiveTexture(GL_TEXTURE1);
            gl.glBindTexture(GL_TEXTURE_2D, depthPass ? 0 : PortPass3D::ShadowTexture());
            gl.glActiveTexture(GL_TEXTURE7);
            gl.glBindTexture(GL_TEXTURE_2D, depthPass ? 0 : PortPass3D::ShadowNearTexture());
            gl.glActiveTexture(GL_TEXTURE0);
            const PortPass3D::Camera& spriteCam = PortPass3D::GetCamera();
            for (size_t i = 0; i < sInstances.size(); i++)
            {
                const Instance& instance = sInstances[i];
                if (!instance.mSpriteKey || instance.mFlame)
                {
                    continue;
                }
                if (depthPass && (!spriteCasters || !instance.mSpriteShadow))
                {
                    continue;
                }
                if (casterCull)
                {
                    const float dx = instance.mX - cullCentre.mX;
                    const float dy = instance.mY - cullCentre.mY;
                    const float dz = instance.mZ - cullCentre.mZ;
                    const float halfSize = 0.5f * sqrtf(instance.mSpriteWidth * instance.mSpriteWidth +
                                                        instance.mSpriteHeight * instance.mSpriteHeight);
                    const float reach = cullReach + halfSize + 0.5f;
                    if (dx * dx + dy * dy + dz * dz > reach * reach)
                    {
                        continue;
                    }
                }
                // A world sprite card (a poster, a fire escape, a lamp) has no collision of its own: the third-person
                // camera can slide into one and the card then fills the screen or covers the character. Skip the ones
                // the eye is inside or right next to in the colour pass; the shadow pass keeps them, so shadows do
                // not blink.
                if (!depthPass)
                {
                    const float dx = instance.mX - spriteCam.mEye.mX;
                    const float dy = instance.mY - spriteCam.mEye.mY;
                    const float dz = instance.mZ - spriteCam.mEye.mZ;
                    const float reach = 0.5f * sqrtf(instance.mSpriteWidth * instance.mSpriteWidth +
                                                      instance.mSpriteHeight * instance.mSpriteHeight) +
                                        0.25f;
                    if (dx * dx + dy * dy + dz * dz < reach * reach)
                    {
                        continue;
                    }
                }
                const GLuint texture = SpriteTexture(gl, instance.mSpriteKey);
                if (!texture)
                {
                    continue;
                }
                gl.glActiveTexture(GL_TEXTURE0);
                gl.glBindTexture(GL_TEXTURE_2D, texture);
                gl.glUniform3f(sSpriteCentre, instance.mX, instance.mY, instance.mZ);
                gl.glUniform2f(sSpriteSize, instance.mSpriteWidth, instance.mSpriteHeight);
                gl.glUniform1f(sSpriteAngle, instance.mAngle);
                gl.glUniform1f(sSpriteFlat, instance.mFlat ? 1.0f : 0.0f);
                gl.glDrawArrays(GL_TRIANGLES, 0, 6);
            }
            gl.glBindVertexArray(0);
        }
    }
    if (shadowPass || lampPass)
    {
        // A depth pass draws the models with culling off, so the map keeps the side that faces the light — the
        // roof of a car, the shoulders of a body. Keeping the far side instead (what the front-face culling the
        // sprite cards needed left behind) stored a depth a car's own height below its top, which shortened every
        // vehicle shadow to a stub and dropped the greenhouse of a glass-canopy car out of the map entirely.
        gl.glDisable(GL_CULL_FACE);
    }
    gl.glUseProgram(sProgram.mId);
    PortPass3D::UploadLight(gl, sLight);
    gl.glUniform1f(uReflectionClipOn, PortPass3D::ReflectionClipOn() ? 1.0f : 0.0f);
    gl.glUniform1f(uReflectionClipZ, PortPass3D::ReflectionClipZ());
    gl.glUniform1f(uShadowPass, shadowPass ? 1.0f : (lampPass ? 2.0f : 0.0f));
    // Unit 1 is the sun's depth map for the lit pass; the sun's own pass must not have its target bound as a sampler.
    // Units 2 and 3 are the rim textures (the flank and end bands of the sprite, bound per instance below).
    gl.glUniform1i(uRimTex, 2);
    gl.glUniform1i(uEndTex, 3);
    // Unit 11, not 5: the top-down scene shader's light grid is on units 5 and 6 (kLightCellUnit/Unit in
    // gl_renderer.cpp) and a texture left there fed the grid's texelFetch wild light counts — the detail texture on
    // unit 5 hung the GPU the first time the top-down view took its grid path (nine lights on one primitive).
    gl.glUniform1i(uDetail, 11);
    // Unit 10, not 5: the class texture used to sit on the light grid's unit too.
    gl.glUniform1i(uClassTex, 10);
    gl.glBindSampler(5, 0);
    gl.glBindSampler(1, 0);
    gl.glBindSampler(2, 0);
    gl.glBindSampler(3, 0);
    gl.glActiveTexture(GL_TEXTURE1);
    gl.glBindTexture(GL_TEXTURE_2D, shadowPass ? 0 : PortPass3D::ShadowTexture());
    // Unit 4: the lamp's own depth map (unit 1 is the sun's, 2 and 3 the sprite bands).
    gl.glBindSampler(4, 0);
    gl.glActiveTexture(GL_TEXTURE4);
    gl.glBindTexture(GL_TEXTURE_2D, (shadowPass || lampPass) ? 0 : PortPass3D::LampShadowTexture());
    // Unit 7: the near sun map (the 3D view's tight cascade; zero in the depth passes and top-down).
    gl.glBindSampler(7, 0);
    gl.glActiveTexture(GL_TEXTURE7);
    gl.glBindTexture(GL_TEXTURE_2D, (shadowPass || lampPass) ? 0 : PortPass3D::ShadowNearTexture());
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glBindSampler(0, 0);
    if (dbg)
    {
        fprintf(stderr, "[modeldbg] after use/upload: err %d\n", (int)gl.glGetError());
    }
    // The bodies fade out at the edge of the game's own drawing range (FadeAt) instead of vanishing in one frame.
    // That needs the pass to blend — the shader hands the fade out as the pixel's alpha — and the sun's depth pass,
    // which writes no colour at all, stays opaque.
    if (!shadowPass)
    {
        gl.glEnable(GL_BLEND);
        gl.glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    }
    gl.glBindVertexArray(sVao);
    // The viewport height feeds the on-the-fly car texture scale (CarTextureScale): how many screen pixels a cell
    // spans at the car's distance is what decides how much texel density its sprite needs.
    GLint viewport[4] = {0, 0, 0, 0};
    gl.glGetIntegerv(GL_VIEWPORT, viewport);
    const int viewportH = viewport[3] > 0 ? viewport[3] : 0;
    const bool colorPass = !shadowPass && !lampPass;
    static const bool sSpriteTexture = getenv("REG2_3D_SPRITETEX") != NULL;
    static const bool sPlanTexture = getenv("REG2_3D_NOPLANTEX") == NULL;
    const PortPass3D::Camera& viewCam = PortPass3D::GetCamera();
    // One texture tier per car sprite per frame, picked from the largest demand among ALL instances wearing it: the
    // texture is shared, so deciding per instance let two copies of the same car at different distances rebuild
    // the texture back and forth every frame (4x upload + delete + mipmaps, a visible stall).
    // The sprite's own texture is shared by every copy of that car on screen, so the tier it is resampled at has to
    // be one decision per sprite per frame — and one taken from the main view only: the water's reflection pass
    // draws the same models into a smaller target with a mirrored camera, so its viewport height and its distances
    // are not the main view's. Letting that pass take part in the choice made the two passes disagree in turn: the
    // tier flipped 4 <-> 8 every frame, and each flip resampled (Lanczos on the CPU) and re-uploaded the texture —
    // 8 uploads and 14 ms a frame next to water with two cars in view.
    const bool planTiers = colorPass && sPlanTexture && !PortPass3D::ReflectionClipOn();
    const double planT0 = planTiers ? NowMs() : 0.0;
    if (planTiers)
    {
        std::vector<const void*> keys;
        keys.reserve(sInstances.size());
        for (size_t i = 0; i < sInstances.size(); i++)
        {
            const void* pKey = sInstances[i].mPlanKey;
            if (!pKey)
            {
                continue;
            }
            bool known = false;
            for (size_t k = 0; k < keys.size(); k++)
            {
                if (keys[k] == pKey)
                {
                    known = true;
                    break;
                }
            }
            if (!known)
            {
                keys.push_back(pKey);
            }
        }
        // Create the entries first (this can grow sSpriteTextures, so no entry pointer is kept across calls), then
        // find them again to rank and upload.
        for (size_t k = 0; k < keys.size(); k++)
        {
            EnsureSpriteEntry(keys[k], true);
        }
        const int overrideScale = CartexScaleOverride();
        for (size_t k = 0; k < keys.size(); k++)
        {
            SpriteTex* pEntry = FindSpriteEntry(keys[k]);
            if (!pEntry || pEntry->mSource.empty())
            {
                continue;
            }
            int tier = overrideScale;
            if (tier <= 0)
            {
                float bestExact = 0.0f;
                for (size_t i = 0; i < sInstances.size(); i++)
                {
                    const Instance& inst = sInstances[i];
                    if (inst.mPlanKey != keys[k])
                    {
                        continue;
                    }
                    const float dx = inst.mX - viewCam.mEye.mX;
                    const float dy = inst.mY - viewCam.mEye.mY;
                    const float dz = inst.mZ - viewCam.mEye.mZ;
                    const float exact =
                        CarTextureExact(*pEntry, inst.mPlanHeight, sqrtf(dx * dx + dy * dy + dz * dz),
                                        viewCam.mTanHalfFov, viewportH);
                    if (exact > bestExact)
                    {
                        bestExact = exact;
                    }
                }
                tier = bestExact > 0.0f ? CarTextureTier(*pEntry, bestExact)
                                        : (pEntry->mScale > 0 ? pEntry->mScale : SpriteUpscale());
            }
            if (tier > 0 && (pEntry->mId == 0 || tier != pEntry->mScale))
            {
                UploadSpriteTextures(gl, pEntry, tier);
            }
        }
    }
    if (planT0 > 0.0)
    {
        sDbgPlanMs += NowMs() - planT0;
    }
    static const bool sFadeDbg = getenv("REG2_3D_FADEDBG") != nullptr;
    for (size_t i = 0; i < sInstances.size(); i++)
    {
        const Instance& instance = sInstances[i];
        BuildModel(gl, instance.mModel);
        if (instance.mModel < 0 || static_cast<size_t>(instance.mModel) >= sModels.size())
        {
            continue;
        }
        const GpuModel& gpu = sModels[static_cast<size_t>(instance.mModel)];
        const PortModels3D::Model* pModel = PortModels3D::Get(instance.mModel);
        gl.glUniform1f(uAttach, 0.0f);
        if (casterCull)
        {
            const float dx = instance.mX - cullCentre.mX;
            const float dy = instance.mY - cullCentre.mY;
            const float dz = instance.mZ - cullCentre.mZ;
            const float reach = cullReach + gpu.mRadius * instance.mScale + 0.5f;
            if (dx * dx + dy * dy + dz * dz > reach * reach)
            {
                continue;
            }
        }
        // The color pass draws only what is inside the game's drawing range and inside the view: every mesh of an
        // instance behind the camera was still going to the driver (a car is a dozen draw calls every pass).
        float viewDist = 0.0f;
        float fade = 1.0f;
        if ((colorPass || shadowPass || lampPass) && !sCarShadowDraw)
        {
            const float dx = instance.mX - viewCam.mEye.mX;
            const float dy = instance.mY - viewCam.mEye.mY;
            const float dz = instance.mZ - viewCam.mEye.mZ;
            viewDist = sqrtf(dx * dx + dy * dy + dz * dz);
            // A map tree stands where a world tile did, so it keeps the world's drawing range instead of the game's
            // body-sprite fade: trees at the far side of a park must not disappear a few cells from the player.
            fade = (pModel && (pModel->mKind == 4 || instance.mAlwaysDrawn)) ? 1.0f : FadeAt(viewDist);
            if (fade <= 0.001f)
            {
                continue;
            }
        }
        if (colorPass)
        {
            if (viewCam.mValid && gpu.mRadius > 0.0f)
            {
                const float c = cosf(instance.mAngle), s = sinf(instance.mAngle);
                const float lx = gpu.mCenter[0] * instance.mScale;
                const float ly = gpu.mCenter[1] * instance.mScale;
                const float lz = gpu.mCenter[2] * instance.mScale;
                const float wx = lx * c + ly * s + instance.mX;
                const float wy = -lx * s + ly * c + instance.mY;
                const float wz = lz + instance.mZ;
                const float vx = wx - viewCam.mEye.mX;
                const float vy = wy - viewCam.mEye.mY;
                const float vz = wz - viewCam.mEye.mZ;
                const float rad = gpu.mRadius * instance.mScale * 1.08f + 0.08f;
                const float zf = vx * viewCam.mFwd.mX + vy * viewCam.mFwd.mY + vz * viewCam.mFwd.mZ;
                bool visible = true;
                if (zf < -rad)
                {
                    visible = false;
                }
                else if (zf > -rad)
                {
                    const float xr = vx * viewCam.mRight.mX + vy * viewCam.mRight.mY + vz * viewCam.mRight.mZ;
                    const float yu = vx * viewCam.mUp.mX + vy * viewCam.mUp.mY + vz * viewCam.mUp.mZ;
                    const float zmax = zf > 0.0f ? zf : 0.0f;
                    const float tanY = viewCam.mTanHalfFov;
                    const float tanX = tanY * viewCam.mAspect;
                    if (fabsf(xr) > zmax * tanX + rad || fabsf(yu) > zmax * tanY + rad)
                    {
                        visible = false;
                    }
                }
                if (!visible)
                {
                    continue;
                }
            }
        }
        const int sheet = SheetOf(instance.mModel);
        // The glTF models carry the sprite atlas' own swatches rather than a real uv map, so a car is painted from
        // the colours of the sprite it stands in for; a pedestrian likewise.
        const bool hasSheet =
            pModel && sheet >= 0 && sSheets[sheet].mLoaded && pModel->mHasUv && !instance.mHasCarColours &&
            !instance.mHasColours;
        // The model's own texture comes from the game's memory, not from a shipped sheet: the sprite this body stands
        // in for is looked up through the game's texture cache and uploaded on the spot, so nothing has to be exported
        // and every colour variant works without an asset file. REG2_3D_NOSPRITETEX=1 falls back to the sheets.
        GLuint sprite = 0;
        if (colorPass)
        {
            if (sPlanTexture && instance.mPlanKey)
            {
                sprite = SpriteTexture(gl, instance.mPlanKey, 0, true);
            }
            else if (sSpriteTexture && instance.mSpriteKey)
            {
                sprite = SpriteTexture(gl, instance.mSpriteKey);
            }
        }
        const bool planActive = sprite && instance.mPlanKey;
        gl.glUniform1f(uPlanTex, planActive ? 1.0f : 0.0f);
        const GLuint classTex = planActive ? FindSpriteClass(instance.mPlanKey) : 0;
        gl.glActiveTexture(GL_TEXTURE0 + 10);
        gl.glBindTexture(GL_TEXTURE_2D, classTex);
        gl.glActiveTexture(GL_TEXTURE0);
        // The rim textures of the same sprite (the bands just inside its silhouette): the flanks and the ends of
        // the model sample them instead of the plan. Texture units 2 and 3; unit 0 is the sprite, unit 1 the shadow.
        static const bool sRimOn = getenv("REG2_3D_NORIM") == NULL;
        SpriteBands bands = {0, 0, 1.0f, 1.0f, 1.0f};
        if (planActive && sRimOn)
        {
            FindSpriteRim(instance.mPlanKey, &bands);
        }
        const bool rimReady = bands.mRim && bands.mEnd && bands.mRimColumns > 0.0f && bands.mEndRear > 0.0f &&
                              bands.mEndFront > 0.0f;
        gl.glUniform1f(uRimOn, rimReady ? 1.0f : 0.0f);
        gl.glUniform3f(uRimBand, rimReady ? bands.mRimColumns : 1.0f, rimReady ? bands.mEndRear : 1.0f,
                       rimReady ? bands.mEndFront : 1.0f);
        gl.glActiveTexture(GL_TEXTURE2);
        gl.glBindTexture(GL_TEXTURE_2D, rimReady ? bands.mRim : 0);
        gl.glActiveTexture(GL_TEXTURE3);
        gl.glBindTexture(GL_TEXTURE_2D, rimReady ? bands.mEnd : 0);
        // Our own detail texture (the bumper bar's rubber): unit 11 keeps clear of the top-down light grid's units.
        gl.glActiveTexture(GL_TEXTURE0 + 11);
        gl.glBindTexture(GL_TEXTURE_2D, sDetailTex.mLoaded ? sDetailTex.mId : 0);
        gl.glActiveTexture(GL_TEXTURE0);
        // The sprite mapping the shader runs: the sprite's own opaque rectangle (from its pixels) and the car's
        // footprint and height (from the game's car table and the model's bounds). Set per instance, before the
        // material loop picks which materials are paint.
        float planRect[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        float planTexel[2] = {0.0f, 0.0f};
        float modelTop = 0.0f;
        if (pModel)
        {
            for (size_t m = 0; m < pModel->mMeshes.size(); m++)
            {
                if (pModel->mMeshes[m].mMax[1] > modelTop)
                {
                    modelTop = pModel->mMeshes[m].mMax[1];
                }
            }
        }
        if (planActive)
        {
            FindSpriteTexture(instance.mPlanKey, nullptr, planRect, planTexel);
        }
        gl.glUniform4f(uPlanRect, planRect[0], planRect[1], planRect[2], planRect[3]);
        gl.glUniform2f(uPlanTexel, planTexel[0], planTexel[1]);
        gl.glUniform3f(uPlanSize, instance.mPlanWidth, instance.mPlanHeight, modelTop);
        gl.glUniform3f(uPaint, instance.mCarColours[0][0], instance.mCarColours[0][1], instance.mCarColours[0][2]);
        // The body's dents: the game's own damage bits name the corner that was hit (CarDeltaBitsEnum:
        // BottomRightDamage_2 = front-left, BottomLeftDamage_3 = front-right, TopRightDamage_1 = rear-left,
        // TopLeftDamage_0 = rear-right) and `damage` is how hard the car has been hit in total. The bits are the
        // game's damage flags, not the lamp bits the first version read: a lamp bit is set while the lamp is on and
        // the corner is whole, so reading those dented the healthy corners of a lit car and left the hit corner
        // straight (turn 249). A corner the game flagged is dented deeply enough to see at once, because the game
        // sets the flag on the first solid hit while 16000 damage points (where `damage` would read 1.0) is a car
        // already half wrecked. A car that has taken real damage without its corner flags set (a scripted hit)
        // dents all four corners, less deeply.
        // The four corner strengths, uploaded per mesh below: a wheel is bodywork's neighbour, not bodywork.
        float dentFR = 0.0f, dentFL = 0.0f, dentRR = 0.0f, dentRL = 0.0f;
        {
            const unsigned bits = instance.mDamageBits;
            const float dent = instance.mDamage < 0.0f ? 0.0f : (instance.mDamage > 1.0f ? 1.0f : instance.mDamage);
            const float hit = 0.55f + 0.45f * dent;
            float fr = (bits & (1u << 2)) ? hit : 0.0f; // BottomRightDamage_2: front-left
            float fl = (bits & (1u << 3)) ? hit : 0.0f; // BottomLeftDamage_3: front-right
            float rr = (bits & (1u << 1)) ? hit : 0.0f; // TopRightDamage_1: rear-left
            float rl = (bits & (1u << 0)) ? hit : 0.0f; // TopLeftDamage_0: rear-right
            if (fr + fl + rr + rl <= 0.0f && dent > 0.12f)
            {
                const float all = 0.18f + 0.42f * ((dent - 0.12f) / 0.88f);
                fr = fl = rr = rl = all;
            }
            dentFR = fr;
            dentFL = fl;
            dentRR = rr;
            dentRL = rl;
            gl.glUniform1f(uWreck, instance.mWreck);
            gl.glUniform1f(uCrack, (pModel && pModel->mKind == 0 && (bits & (1u << 4))) ? 1.0f : 0.0f);
        }
        if (sprite)
        {
            gl.glActiveTexture(GL_TEXTURE0);
            gl.glBindTexture(GL_TEXTURE_2D, sprite);
        }
        const bool textured = sprite != 0 || hasSheet;
        if (hasSheet && !sprite)
        {
            gl.glActiveTexture(GL_TEXTURE0);
            gl.glBindTexture(GL_TEXTURE_2D, sSheets[sheet].mId);
        }
        // 2 = the leaf atlas: the shader cuts foliage cards by alpha in the depth pass as well as the colour pass.
        gl.glUniform1f(uHasTexture, textured ? (hasSheet && !sprite && sheet == 2 ? 2.0f : 1.0f) : 0.0f);
        // A pedestrian walks: the joints move with a cycle timed from the clock, and every body is a little out of
        // step with its neighbour.
        float bones[32 * 16];
        float handMatrix[16];
        bool haveHand = false;
        int boneCount = 0;
        if (pModel && !pModel->mJoints.empty())
        {
            // The gait comes from the caller, which knows how far the body moved this frame: a body standing still
            // keeps its legs under it, and one walking swings them with the distance it covered. The old cycle ran
            // on a clock for every body on screen, walking or not, and at a rate that had the legs windmilling.
            boneCount = BuildBones(pModel, instance.mWalkPhase, instance.mWalkSwing, instance.mWalkRun,
                                   instance.mJump, instance.mVault != 0, instance.mWeapon, instance.mAttack,
                                   instance.mPunch, instance.mRecoil, instance.mProne ? instance.mFall : 0.0f,
                                   instance.mPronePose, instance.mSmoke, bones, handMatrix, instance.mClimb,
                                   instance.mClimbT, instance.mShock);
            haveHand = boneCount > 0;
        }
        gl.glUniform1f(uSkinned, boneCount > 0 ? 1.0f : 0.0f);
        if (boneCount > 0)
        {
            gl.glUniformMatrix4fv(uBones, boneCount, GL_FALSE, bones);
        }
        gl.glUniform3f(uOffset, instance.mX, instance.mY, instance.mZ);
        gl.glUniform1f(uScale, instance.mScale);
        gl.glUniform1f(uAngle, instance.mAngle);
        gl.glUniform2f(uTilt, instance.mTilt[0], instance.mTilt[1]);
        gl.glUniform1f(uProne, instance.mProne ? instance.mFall * 1.5707963f * (instance.mProneDir ? -1.0f : 1.0f)
                                                : 0.0f);
        // A pedestrian wears its sprite's own (already lit) palette; a car and the props are lit by the street.
        gl.glUniform1f(uSelfLit, pModel && pModel->mKind == 1 ? 0.62f : 0.0f);
        // How far out into the game's own drawing range this body stands: 1 at the near end, 0 at the far edge, where
        // the game stops drawing its sprite and the model would otherwise vanish in one frame. Close in, a body also
        // fades out of the way: with the boom squeezed against a wall the camera ends up inside the character and he
        // used to fill the screen as an opaque block, which is what the old first-person switch was working around.
        float nearFade = 1.0f;
        if (colorPass && pModel && pModel->mKind == 1)
        {
            nearFade = (viewDist - kNearFadeStart) / (kNearFadeEnd - kNearFadeStart);
            nearFade = nearFade < 0.0f ? 0.0f : (nearFade > 1.0f ? 1.0f : nearFade);
            nearFade = nearFade * nearFade * (3.0f - 2.0f * nearFade);
        }
        gl.glUniform1f(uFade, fade * nearFade);
        if (colorPass && sFadeDbg)
        {
            static float sMin = 1e9f, sMax;
            static int sCount;
            if (viewDist < sMin)
            {
                sMin = viewDist;
            }
            if (viewDist > sMax)
            {
                sMax = viewDist;
            }
            if (++sCount >= 40)
            {
                fprintf(stderr, "[fadedbg] last 40 bodies: %.1f .. %.1f cells\n", sMin, sMax);
                sMin = 1e9f;
                sMax = 0.0f;
                sCount = 0;
            }
        }
        for (size_t m = 0; m < gpu.mMeshes.size(); m++)
        {
            const GpuMesh& range = gpu.mMeshes[m];
            // The ped model carries all the hair styles; a body only wears the one its instance was given.
            if (pModel && pModel->mKind == 1 && range.mMaterial >= 0 &&
                static_cast<size_t>(range.mMaterial) < pModel->mMaterials.size())
            {
                const char* pName = pModel->mMaterials[static_cast<size_t>(range.mMaterial)].mName;
                if (pName && strncmp(pName, "ped_hair_", 9) == 0)
                {
                    const int variant = pName[9] - '0';
                    if (variant >= 0 && variant <= 8 && variant != instance.mHair)
                    {
                        continue;
                    }
                }
                if (pName && strncmp(pName, "ped_beard_", 10) == 0)
                {
                    const int variant = pName[10] - '0';
                    if (variant >= 0 && variant <= 3 && variant != instance.mBeard)
                    {
                        continue;
                    }
                }
                const int shape = FaceShape(pName);
                if (shape >= 0 && shape != instance.mFace)
                {
                    continue;
                }
                // The garment layers: sleeves, vest, gloves, duty belt, boots, cargo pockets (PedWears).
                if (!PedWears(instance, pName))
                {
                    continue;
                }
            }
            bool lampGlass = false;
            bool carGlass = false;
            bool beaconMat = false;
            bool bumperMat = false;
            float colour[3] = {0.72f, 0.72f, 0.78f};
            float spec = 0.10f;
            float shininess = 48.0f;
            if (pModel && range.mMaterial >= 0 &&
                static_cast<size_t>(range.mMaterial) < pModel->mMaterials.size())
            {
                const PortModels3D::Material& material = pModel->mMaterials[static_cast<size_t>(range.mMaterial)];
                colour[0] = material.mBaseColor[0];
                colour[1] = material.mBaseColor[1];
                colour[2] = material.mBaseColor[2];
                // A vehicle wears the sprite's own colours too — except the roof beacons, which keep their red,
                // blue or amber lens colour whatever the paint of the car is.
                beaconMat = material.mName && strstr(material.mName, "beacon") != nullptr;
                if (pModel->mKind == 0 && instance.mHasCarColours && !beaconMat)
                {
                    const int slot = CarSlot(material.mName);
                    colour[0] = instance.mCarColours[slot][0];
                    colour[1] = instance.mCarColours[slot][1];
                    colour[2] = instance.mCarColours[slot][2];
                    if (material.mName && strstr(material.mName, "glass") != nullptr)
                    {
                        // Windows are smoked glass, not the sprite's darkest colour: on a green or brown car the
                        // darkest pixel is dark paint, and the windows came out green or brown with it.
                        colour[0] = 0.045f;
                        colour[1] = 0.058f;
                        colour[2] = 0.075f;
                    }
                }
                // A pedestrian wears the sprite's own colours: the six material slots of the body are the six colours
                // the game would have painted it with.
                if (pModel->mKind == 1)
                {
                    const int slot = PedSlot(material.mName);
                    const int chosen = instance.mHasColours && slot >= 0 ? slot : -1;
                    if (chosen >= 0)
                    {
                        // The sprite's own palette is a poster's, not a street's: the files are drawn flat and
                        // saturated, and on a shaded body in daylight the same colour shouts. The model wears a
                        // muted version of it — the hue stays (the shirt is still red or green) but most of the
                        // chroma is pulled to the colour's own grey and the brightest shades are held back, so a
                        // crowd reads as people in clothes instead of a rack of paint. Skin keeps more of its
                        // colour than cloth, the hair nearly all: a face that has gone grey reads as a mask.
                        float mute;
                        float lift;
                        switch (slot)
                        {
                        case 0: // shirt
                        case 1: // pants
                        case 5: // sleeve
                            mute = 0.42f;
                            lift = 0.94f;
                            break;
                        case 4: // shoes
                            mute = 0.50f;
                            lift = 0.94f;
                            break;
                        case 2: // skin
                            mute = 0.82f;
                            lift = 1.00f;
                            break;
                        case 6: // vest, already a dark leather of the render's own palette
                            mute = 0.35f;
                            lift = 1.00f;
                            break;
                        case 7: // gear: belt, pouches, holster, gloves
                            mute = 0.45f;
                            lift = 0.95f;
                            break;
                        default: // hair
                            mute = 0.90f;
                            lift = 1.00f;
                            break;
                        }
                        // A look with colours of its own (the player's official render: port/src/ped_looks.hpp) has
                        // been mixed for the street already — the mutes and the lift below belong to the sprite's
                        // flat poster palette only.
                        if ((instance.mOutfit & kPedAuthoredColours) != 0u)
                        {
                            mute = 1.0f;
                            lift = 1.0f;
                        }
                        static const bool sPedMute = getenv("REG2_3D_PEDMUTE") != nullptr;
                        static const float sPedMuteValue =
                            sPedMute ? static_cast<float>(atof(getenv("REG2_3D_PEDMUTE"))) : -1.0f;
                        if (sPedMuteValue >= 0.0f && sPedMuteValue <= 1.0f)
                        {
                            // 1 = the sprite's colours untouched, 0 = grey: the switch the comparison is measured with.
                            mute = sPedMuteValue;
                        }
                        for (int c = 0; c < 3; c++)
                        {
                            const float value = instance.mColours[chosen][c];
                            const float luma = 0.299f * instance.mColours[chosen][0] +
                                               0.587f * instance.mColours[chosen][1] +
                                               0.114f * instance.mColours[chosen][2];
                            colour[c] = (luma + (value - luma) * mute) * lift;
                        }
                        // A bright cloth colour with its chroma pulled to grey still stays light: pull the top
                        // down a little as well, or a white shirt turns into a lamp in the sun.
                        if ((instance.mOutfit & kPedAuthoredColours) == 0u)
                        {
                            colour[0] *= 0.94f;
                            colour[1] *= 0.94f;
                            colour[2] *= 0.94f;
                        }
                    }
                    else if (material.mName)
                    {
                        // The details the sprite palette has no slot for (a face at 18 by 16 pixels has no room for
                        // lips or an iris) are shades of the slots it does have: the lips are the skin pulled
                        // towards red and darkened, the iris and the beard the hair colour, the sole the shoe
                        // darkened. They follow the pedestrian they are on, or one man's mouth would be another
                        // man's colour.
                        const bool lip = strstr(material.mName, "ped_lip") != nullptr;
                        const bool iris = strstr(material.mName, "ped_iris") != nullptr;
                        const bool sole = strstr(material.mName, "ped_sole") != nullptr;
                        const bool beard = strstr(material.mName, "ped_beard") != nullptr;
                        if (instance.mHasColours && (lip || iris || sole || beard))
                        {
                            const int source = lip ? 2 : (sole ? 4 : 3);
                            for (int c = 0; c < 3; c++)
                            {
                                colour[c] = instance.mColours[source][c];
                            }
                            const float luma = 0.299f * colour[0] + 0.587f * colour[1] + 0.114f * colour[2];
                            if (lip)
                            {
                                colour[0] = luma * 0.42f + colour[0] * 0.52f + 0.045f;
                                colour[1] = luma * 0.42f + colour[1] * 0.52f - 0.020f;
                                colour[2] = luma * 0.42f + colour[2] * 0.52f - 0.018f;
                            }
                            else
                            {
                                const float keep = beard ? 0.92f : (iris ? 0.85f : 0.45f);
                                for (int c = 0; c < 3; c++)
                                {
                                    colour[c] *= keep;
                                }
                            }
                            for (int c = 0; c < 3; c++)
                            {
                                colour[c] = colour[c] < 0.0f ? 0.0f : (colour[c] > 1.0f ? 1.0f : colour[c]);
                            }
                        }
                    }
                }
                // An authored object wears the colours the game's sprite gives it: the phone booth's frame is the
                // phone's gang colour and its handset the colour of the handset in the frame the game is showing.
                if (pModel->mKind == 2 && instance.mHasColours)
                {
                    const int slot = ObjSlot(material.mName);
                    if (slot >= 0)
                    {
                        colour[0] = instance.mColours[slot][0];
                        colour[1] = instance.mColours[slot][1];
                        colour[2] = instance.mColours[slot][2];
                    }
                }
                if (material.mBaseColor[3] > 0.0f && material.mBaseColor[3] < 0.85f)
                {
                    // A translucent material in the file is glass or a lamp lens: a tighter highlight, but a small one.
                    // At 0.55 the whole of a flat windscreen sat inside the lobe and blew out to a grey slab the
                    // sprite's own windows never had.
                    spec = 0.18f;
                    shininess = 96.0f;
                    lampGlass = true;
                }
                // The lamps of the car models are named for what they are (tools/regen_cars.py writes car_lamp and
                // car_lamp_rear), so a smashed headlight is found by name, not only by the translucency of the file.
                if (material.mName && strstr(material.mName, "lamp") != nullptr)
                {
                    lampGlass = true;
                }
                if (beaconMat)
                {
                    spec = 0.65f;
                    shininess = 90.0f;
                }
                if (material.mName && strstr(material.mName, "glass") != nullptr)
                {
                    // The builder writes the glass with full alpha (an opaque material in the file), so the
                    // translucency test above never saw it: the windows took the paint's highlight instead of the
                    // tight one glass gets. The name says what it is.
                    carGlass = true;
                    spec = 0.18f;
                    shininess = 96.0f;
                }
                // A window's glass still casts its shadow, but it is pushed `glassPush` into the body in the depth
                // passes: the panes are laid a couple of millimetres off the cabin, and with their own depth the
                // paint under them picked up the pane's shadow as a thin bar along its edge (the dark sticks
                // standing out of the roof rails and the bonnet, turn 253). Pushed inside the body, a pane over
                // paint never reaches the map ahead of the paint, while a canopy that IS the body's surface — the
                // bubble, the teardrop/Schmidt, the beetle dome — casts its own silhouette.
                gl.glUniform1f(uShadowPush, (carGlass && (shadowPass || lampPass)) ? glassPush : 0.0f);
                if (pModel->mKind == 0 && material.mName && strstr(material.mName, "paint") != nullptr)
                {
                    // Lacquer: a glossier, tighter highlight than a matte surface, on top of the metallic sheen the
                    // shader adds for the same material (uMetal).
                    spec = 0.34f;
                    shininess = 64.0f;
                }
                if (pModel->mKind == 0 && material.mName && strstr(material.mName, "bumper") != nullptr)
                {
                    // A moulded plastic bumper: softer and broader than lacquer, but with more sheen than the matte
                    // trim it used to be, so the bar's rounded edges catch the sun and the street lamps.
                    spec = 0.26f;
                    shininess = 36.0f;
                    bumperMat = true;
                }
                // The materials the car builder already splits the model into (tools/models/blender/build_car.py
                // MATERIALS) each get their own look here: the file names the part, the renderer gives it the
                // surface. Rubber is matte and broad, the metals mirror the street, the lamp lenses are glossy glass,
                // the trim and the underbody are matte plastic (turn 265).
                if (pModel->mKind == 0 && material.mName)
                {
                    const char* pMat = material.mName;
                    if (strstr(pMat, "tyre") != nullptr)
                    {
                        // Rubber: hardly any highlight and a very broad one — a tyre is the one part of a car that
                        // must never sparkle, and at spec 0.10 / shininess 48 it did under the street lamps.
                        spec = 0.025f;
                        shininess = 10.0f;
                    }
                    else if (strstr(pMat, "chrome") != nullptr || strstr(pMat, "rim") != nullptr)
                    {
                        // Steel, chrome and the wheel rims: a tight, bright highlight (a dielectric-like 0.10 / 48
                        // read as painted plastic) and the mirrored street the metal branch adds below.
                        spec = 0.62f;
                        shininess = 190.0f;
                    }
                    else if (strstr(pMat, "lamp") != nullptr)
                    {
                        // The lenses: polished glass over the reflector — glossy, and the mesh's own glow still wins
                        // when the game lights it.
                        spec = 0.46f;
                        shininess = 150.0f;
                    }
                    else if (strstr(pMat, "trim") != nullptr || strstr(pMat, "underbody") != nullptr)
                    {
                        // Matte black plastic, the grille recess and the shade under the car: a small, wide sheen.
                        spec = 0.07f;
                        shininess = 26.0f;
                    }
                }
            }
            gl.glUniform3f(uColour, colour[0], colour[1], colour[2]);
            // The glow belongs to the object's handset material only (slot 3), never to its frame, body or sign.
            float glow = 0.0f;
            float glowColour[3] = {1.0f, 0.45f, 0.14f};
            // A car's lamps: the game's own delta bits say when the sprite draws the lit headlights and the brake
            // lights (Car::SetHeadlightDeltas / UpdateBrakeLights), and the lens meshes of the model light up with
            // them — white at the front, red at the back — so a model in the dark reads the same as its sprite.
            if (pModel && pModel->mKind == 0 && range.mMaterial >= 0 &&
                static_cast<size_t>(range.mMaterial) < pModel->mMaterials.size() &&
                pModel->mMaterials[static_cast<size_t>(range.mMaterial)].mName)
            {
                const char* pLampName = pModel->mMaterials[static_cast<size_t>(range.mMaterial)].mName;
                if (strstr(pLampName, "lamp_rear") != nullptr)
                {
                    glow = instance.mLampRear * 0.95f;
                    glowColour[0] = 1.00f;
                    glowColour[1] = 0.16f;
                    glowColour[2] = 0.09f;
                }
                else if (strstr(pLampName, "lamp") != nullptr)
                {
                    glow = instance.mLampFront * 0.85f;
                    glowColour[0] = 1.00f;
                    glowColour[1] = 0.93f;
                    glowColour[2] = 0.76f;
                }
            }
            if (pModel && pModel->mKind == 2 && range.mMaterial >= 0 &&
                static_cast<size_t>(range.mMaterial) < pModel->mMaterials.size() &&
                ObjSlot(pModel->mMaterials[static_cast<size_t>(range.mMaterial)].mName) == 3)
            {
                glow = instance.mGlow;
            }
            // A traffic light's lit lens (slot 2): the lamp glows in its own colour — the hook reads it from the
            // lighting sprite the game switched to for the current phase.
            if (pModel && pModel->mKind == 2 && range.mMaterial >= 0 &&
                static_cast<size_t>(range.mMaterial) < pModel->mMaterials.size() &&
                ObjSlot(pModel->mMaterials[static_cast<size_t>(range.mMaterial)].mName) == 2)
            {
                glow = instance.mGlow;
                glowColour[0] = instance.mColours[2][0];
                glowColour[1] = instance.mColours[2][1];
                glowColour[2] = instance.mColours[2][2];
            }
            if (beaconMat && !instance.mSiren)
            {
                // The car's emergency lights are off (a parked police car, an ambulance on a quiet street): the roof
                // lightbar is a dark plastic lens, not a flashing beacon. Only a car that actually runs its siren
                // (Car::AreEmergencyLightsOn) pulses below.
                glow = 0.0f;
                for (int c = 0; c < 3; c++)
                {
                    colour[c] *= 0.42f;
                }
                gl.glUniform3f(uColour, colour[0], colour[1], colour[2]);
            }
            else if (beaconMat)
            {
                // Emergency lightbars: red and blue lenses flash alternately on the frame clock, offset by the
                // car's position so a row of police cars does not blink in lockstep; a fire truck's amber beacon
                // turns with a slower, softer pulse.
                const char* pName = pModel->mMaterials[static_cast<size_t>(range.mMaterial)].mName;
                const float offset = fmodf(instance.mX * 0.37f + instance.mY * 0.53f, 6.2831853f);
                if (strstr(pName, "beacon_red"))
                {
                    const float wave = sinf(sClock * 8.0f + offset);
                    glow = 0.14f + 0.86f * (wave > 0.0f ? wave * wave : 0.0f);
                    glowColour[0] = 1.00f;
                    glowColour[1] = 0.09f;
                    glowColour[2] = 0.07f;
                }
                else if (strstr(pName, "beacon_blue"))
                {
                    const float wave = -sinf(sClock * 8.0f + offset);
                    glow = 0.14f + 0.86f * (wave > 0.0f ? wave * wave : 0.0f);
                    glowColour[0] = 0.10f;
                    glowColour[1] = 0.30f;
                    glowColour[2] = 1.00f;
                }
                else
                {
                    const float wave = 0.5f + 0.5f * sinf(sClock * 4.5f + offset);
                    glow = 0.30f + 0.70f * wave * wave;
                    glowColour[0] = 1.00f;
                    glowColour[1] = 0.46f;
                    glowColour[2] = 0.05f;
                }
                // The lens that is off goes dark instead of staying its bright red/blue paint: without this both
                // halves of the bar read as lit and the flash was only a slight brightness wobble.
                for (int c = 0; c < 3; c++)
                {
                    colour[c] *= 0.14f + 0.86f * glow;
                }
                gl.glUniform3f(uColour, colour[0], colour[1], colour[2]);
            }
            gl.glUniform1f(uGlow, glow);
            gl.glUniform3f(uGlowColour, glowColour[0], glowColour[1], glowColour[2]);
            // The painted panels wear the sprite's plan (the mask in the shader decides which pixels are lacquer);
            // the glass is the material's own tint and reads nothing of the picture. The tyres, rims, chrome and
            // lamps keep their own materials, painted from the sprite's dark and bright palette entries.
            gl.glUniform1f(uPlanPaint,
                           (pModel && pModel->mKind == 0 && planActive && range.mMaterial >= 0 &&
                            static_cast<size_t>(range.mMaterial) < pModel->mMaterials.size() &&
                            pModel->mMaterials[static_cast<size_t>(range.mMaterial)].mName[0] &&
                            strstr(pModel->mMaterials[static_cast<size_t>(range.mMaterial)].mName, "paint") != nullptr)
                               ? 1.0f
                               : 0.0f);
            gl.glUniform1f(uDamage, instance.mDamage);
            // The crush belongs to the bodywork: a tyre or a rim inside the crushed corner would be pulled away from
            // its own wheel arch, so the wheels keep their shape and the wing folds around them.
            const bool wheelMat = pModel && pModel->mKind == 0 && range.mMaterial >= 0 &&
                                  static_cast<size_t>(range.mMaterial) < pModel->mMaterials.size() &&
                                  pModel->mMaterials[static_cast<size_t>(range.mMaterial)].mName &&
                                  (strstr(pModel->mMaterials[static_cast<size_t>(range.mMaterial)].mName, "tyre") !=
                                       nullptr ||
                                   strstr(pModel->mMaterials[static_cast<size_t>(range.mMaterial)].mName, "rim") !=
                                       nullptr);
            gl.glUniform4f(uDent, wheelMat ? 0.0f : dentFR, wheelMat ? 0.0f : dentFL, wheelMat ? 0.0f : dentRR,
                           wheelMat ? 0.0f : dentRL);
            gl.glUniform1f(uGlass, carGlass ? 1.0f : 0.0f);
            gl.glUniform1f(uGrime, (pModel && pModel->mKind == 2) ? 1.0f : 0.0f);
            // Cloth detail: the fabric slots of a pedestrian (shirt, pants, sleeve, vest, gear) at full strength, the
            // shoes a little, and nothing on skin, hair or the eyes.
            {
                float cloth = 0.0f;
                if (pModel && pModel->mKind == 1 && range.mMaterial >= 0 &&
                    static_cast<size_t>(range.mMaterial) < pModel->mMaterials.size())
                {
                    const int slot = PedSlot(pModel->mMaterials[static_cast<size_t>(range.mMaterial)].mName);
                    if (slot == 0 || slot == 1 || slot == 5 || slot == 6 || slot == 7)
                    {
                        cloth = 1.0f;
                    }
                    else if (slot == 4)
                    {
                        cloth = 0.55f;
                    }
                    else if (slot == 2)
                    {
                        // Below the cloth range the same uniform asks for the skin's own detail instead (fine grain
                        // and creases); the shader picks the branch by the value.
                        cloth = 0.40f;
                    }
                    else if (slot == 3)
                    {
                        // Hair: the lowest band, where the shader draws strands instead of weave.
                        cloth = 0.22f;
                    }
                }
                gl.glUniform1f(uCloth, cloth);
            }
            // The game's own lamp bits (FrontRightHeadlight_6, FrontLeftHeadlight_23, BottomLeftRoofLight_15) on the
            // translucent materials — the glass and the lenses.
            // A smashed lamp: the game's damage patches (BottomRightDamage_2 / BottomLeftDamage_3 on the front
            // corners, TopLeftDamage_0 / TopRightDamage_1 on the rear) mean the lens is broken, so it stays dark
            // even while the car's other lamp is lit. The delta bits themselves only say "this lamp is on", which
            // is why a lit headlight used to be dressed down as a broken one.
            {
                bool lampBroken = false;
                if (pModel && pModel->mKind == 0 && range.mMaterial >= 0 &&
                    static_cast<size_t>(range.mMaterial) < pModel->mMaterials.size() &&
                    pModel->mMaterials[static_cast<size_t>(range.mMaterial)].mName)
                {
                    const char* pLampName = pModel->mMaterials[static_cast<size_t>(range.mMaterial)].mName;
                    if (strstr(pLampName, "lamp_rear") != nullptr)
                    {
                        lampBroken = (instance.mDamageBits & ((1u << 0) | (1u << 1))) != 0u;
                    }
                    else if (strstr(pLampName, "lamp") != nullptr)
                    {
                        lampBroken = (instance.mDamageBits & ((1u << 2) | (1u << 3))) != 0u;
                    }
                }
                gl.glUniform1f(uLampBroken, lampBroken ? 1.0f : 0.0f);
            }
            gl.glUniform1f(uSpecStrength, spec);
            gl.glUniform1f(uShininess, shininess);
            // A bumper bar reads our own rubber texture through the model's own uv (nothing of the sprite), and only
            // while that texture loaded: without it the bar falls back to the plan like the rest of the body.
            gl.glUniform1f(uBumper, bumperMat && sDetailTex.mLoaded ? 1.0f : 0.0f);
            // Metallic lacquer on a car's painted panels only (the body, the doors, the turret): glass is already a
            // different branch of the shader, and rubber, chrome and lamps keep their own looks.
            {
                static const bool sNoMetal = getenv("REG2_3D_NOMETAL") != nullptr;
                const char* pMetalName =
                    pModel && pModel->mKind == 0 && !carGlass && !lampGlass && range.mMaterial >= 0 &&
                            static_cast<size_t>(range.mMaterial) < pModel->mMaterials.size()
                        ? pModel->mMaterials[static_cast<size_t>(range.mMaterial)].mName
                        : nullptr;
                // The lacquer reflects the street at 1.0; chrome and the rims are a real metal and reflect it harder
                // (the shader's mirror term is multiplied by this); everything else is a dielectric and takes none.
                float metal = 0.0f;
                if (pMetalName)
                {
                    if (strstr(pMetalName, "paint") != nullptr)
                    {
                        metal = 1.0f;
                    }
                    else if (strstr(pMetalName, "chrome") != nullptr || strstr(pMetalName, "rim") != nullptr)
                    {
                        metal = 1.9f;
                    }
                }
                gl.glUniform1f(uMetal, sNoMetal ? 0.0f : metal);
            }
            // A door panel: swung out by the open fraction the game's own Car_Door keeps. The hinge and the side are
            // the mesh's own (BuildModel), so the same code opens every door of every model.
            if (range.mDoor >= 0)
            {
                gl.glUniform1f(uDoorAngle, instance.mDoors[range.mDoor & 3] * range.mDoorSide * 1.30f);
                gl.glUniform2f(uDoorHinge, range.mDoorHinge[0], range.mDoorHinge[1]);
                gl.glUniform1f(uDoorLift, range.mLift ? 1.0f : 0.0f);
            }
            else
            {
                gl.glUniform1f(uDoorAngle, 0.0f);
                gl.glUniform2f(uDoorHinge, 0.0f, 0.0f);
                gl.glUniform1f(uDoorLift, 0.0f);
            }
            if (range.mTurret)
            {
                gl.glUniform1f(uTurretAngle, instance.mTurretAngle);
                gl.glUniform2f(uTurretPivot, range.mTurretPivot[0], range.mTurretPivot[1]);
            }
            else
            {
                gl.glUniform1f(uTurretAngle, 0.0f);
                gl.glUniform2f(uTurretPivot, 0.0f, 0.0f);
            }
            gl.glBindBuffer(GL_ARRAY_BUFFER, range.mVbo);
            gl.glEnableVertexAttribArray(0);
            gl.glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<const void*>(0));
            gl.glEnableVertexAttribArray(1);
            gl.glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                                     reinterpret_cast<const void*>(sizeof(float) * 3));
            gl.glEnableVertexAttribArray(2);
            gl.glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                                     reinterpret_cast<const void*>(sizeof(float) * 6));
            gl.glEnableVertexAttribArray(3);
            gl.glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                                     reinterpret_cast<const void*>(sizeof(float) * 8));
            gl.glEnableVertexAttribArray(4);
            gl.glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                                     reinterpret_cast<const void*>(sizeof(float) * 12));
            gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, range.mIbo);
            const int before = dbg ? (int)gl.glGetError() : 0;
            gl.glDrawElements(GL_TRIANGLES, range.mIndexCount, GL_UNSIGNED_INT, nullptr);
            if (dbg)
            {
                const int after = (int)gl.glGetError();
                if (before || after)
                {
                    fprintf(stderr, "[modeldbg] mesh %zu: count %d err before %d after %d\n", m, range.mIndexCount,
                            before, after);
                }
            }
        }
        // The gun in the hand: the weapon model hangs off the right hand's joint, so it follows the arm as the body
        // carries it, raises it to aim and fires. It goes through the same program as the body, with the hand's own
        // joint matrix in place of skinning, so it lands in the shadow and lamp passes too.
        if (pModel && pModel->mKind == 1 && instance.mWeaponModel >= 0 && haveHand && !instance.mProne)
        {
            const int weaponModel = PortModels3D::FindWeapon(instance.mWeaponModel);
            if (weaponModel >= 0)
            {
                BuildModel(gl, weaponModel);
                const PortModels3D::Model* pWeapon = PortModels3D::Get(weaponModel);
                if (pWeapon && static_cast<size_t>(weaponModel) < sModels.size())
                {
                    const GpuModel& weaponGpu = sModels[static_cast<size_t>(weaponModel)];
                    gl.glUniform1f(uAttach, 1.0f);
                    gl.glUniformMatrix4fv(uAttachMatrix, 1, GL_FALSE, handMatrix);
                    gl.glUniform1f(uHasTexture, 0.0f);
                    gl.glUniform1f(uPlanTex, 0.0f);
                    gl.glUniform1f(uPlanPaint, 0.0f);
                    gl.glUniform1f(uCloth, 0.0f);
                    gl.glUniform1f(uGrime, 0.0f);
                    gl.glUniform1f(uGlass, 0.0f);
                    gl.glUniform1f(uGlow, 0.0f);
                    gl.glUniform1f(uDamage, 0.0f);
                    gl.glUniform1f(uLampBroken, 0.0f);
                    gl.glUniform1f(uBumper, 0.0f);
                    gl.glUniform1f(uMetal, 0.0f);
                    gl.glUniform1f(uSelfLit, 0.0f);
                    gl.glUniform1f(uProne, 0.0f);
                    gl.glUniform4f(uDent, 0.0f, 0.0f, 0.0f, 0.0f);
                    gl.glUniform1f(uWreck, 0.0f);
                    gl.glUniform1f(uCrack, 0.0f);
                    gl.glUniform1f(uDoorAngle, 0.0f);
                    gl.glUniform2f(uDoorHinge, 0.0f, 0.0f);
                    gl.glUniform1f(uDoorLift, 0.0f);
                    gl.glUniform1f(uTurretAngle, 0.0f);
                    gl.glUniform2f(uTurretPivot, 0.0f, 0.0f);
                    for (size_t m = 0; m < weaponGpu.mMeshes.size(); m++)
                    {
                        const GpuMesh& range = weaponGpu.mMeshes[m];
                        float colour[3] = {0.19f, 0.19f, 0.21f};
                        float spec = 0.16f;
                        float shininess = 48.0f;
                        if (range.mMaterial >= 0 &&
                            static_cast<size_t>(range.mMaterial) < pWeapon->mMaterials.size())
                        {
                            const PortModels3D::Material& material =
                                pWeapon->mMaterials[static_cast<size_t>(range.mMaterial)];
                            colour[0] = material.mBaseColor[0];
                            colour[1] = material.mBaseColor[1];
                            colour[2] = material.mBaseColor[2];
                            if (material.mName && strstr(material.mName, "metal") != nullptr)
                            {
                                spec = 0.55f;
                                shininess = 72.0f;
                            }
                        }
                        gl.glUniform3f(uColour, colour[0], colour[1], colour[2]);
                        gl.glUniform1f(uSpecStrength, spec);
                        gl.glUniform1f(uShininess, shininess);
                        gl.glBindBuffer(GL_ARRAY_BUFFER, range.mVbo);
                        gl.glEnableVertexAttribArray(0);
                        gl.glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                                                 reinterpret_cast<const void*>(0));
                        gl.glEnableVertexAttribArray(1);
                        gl.glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                                                 reinterpret_cast<const void*>(sizeof(float) * 3));
                        gl.glEnableVertexAttribArray(2);
                        gl.glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                                                 reinterpret_cast<const void*>(sizeof(float) * 6));
                        gl.glEnableVertexAttribArray(3);
                        gl.glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                                                 reinterpret_cast<const void*>(sizeof(float) * 8));
                        gl.glEnableVertexAttribArray(4);
                        gl.glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                                                 reinterpret_cast<const void*>(sizeof(float) * 12));
                        gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, range.mIbo);
                        gl.glDrawElements(GL_TRIANGLES, range.mIndexCount, GL_UNSIGNED_INT, nullptr);
                    }
                    gl.glUniform1f(uAttach, 0.0f);
                }
            }
        }
    }
    // The flame stream: the game's own flamethrower particles are drawn after the bodies, additive and unlit, so
    // the overlapping frames join into a continuous jet from the muzzle instead of dark cut-out cards covering the
    // shooter. Depth test keeps them behind walls and bodies in front of them; they write no depth so the puffs
    // add up instead of occluding each other.
    if (!shadowPass && !lampPass && sSpriteProgram != 0)
    {
        bool anyFlame = false;
        for (size_t i = 0; i < sInstances.size(); i++)
        {
            if (sInstances[i].mFlame && sInstances[i].mSpriteKey)
            {
                anyFlame = true;
                break;
            }
        }
        if (anyFlame)
        {
            gl.glUseProgram(sSpriteProgram);
            PortPass3D::UploadLight(gl, sSpriteLight);
            gl.glUniform1f(sSpriteShadowPass, 0.0f);
            gl.glUniform1f(sSpriteEmissive, 1.0f);
            gl.glUniform4f(sSpriteTint, 1.0f, 1.0f, 1.0f, 1.0f);
            gl.glUniform1f(sSpriteSoft, 0.0f);
            gl.glUniform1i(sSpriteSheet, 0);
            gl.glBindSampler(0, 0);
            gl.glActiveTexture(GL_TEXTURE0);
            gl.glBindVertexArray(sSpriteVao);
            gl.glBindBuffer(GL_ARRAY_BUFFER, sSpriteVbo);
            gl.glEnableVertexAttribArray(0);
            gl.glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 4, reinterpret_cast<const void*>(0));
            gl.glEnableVertexAttribArray(1);
            gl.glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 4,
                                     reinterpret_cast<const void*>(sizeof(float) * 2));
            gl.glEnable(GL_DEPTH_TEST);
            gl.glDepthMask(GL_FALSE);
            gl.glEnable(GL_BLEND);
            gl.glBlendFunc(GL_SRC_ALPHA, GL_ONE);
            for (size_t i = 0; i < sInstances.size(); i++)
            {
                const Instance& instance = sInstances[i];
                if (!instance.mFlame || !instance.mSpriteKey)
                {
                    continue;
                }
                const GLuint texture = SpriteTexture(gl, instance.mSpriteKey);
                if (!texture)
                {
                    continue;
                }
                gl.glActiveTexture(GL_TEXTURE0);
                gl.glBindTexture(GL_TEXTURE_2D, texture);
                gl.glUniform3f(sSpriteCentre, instance.mX, instance.mY, instance.mZ);
                gl.glUniform2f(sSpriteSize, instance.mSpriteWidth, instance.mSpriteHeight);
                gl.glUniform1f(sSpriteAngle, instance.mAngle);
                gl.glUniform1f(sSpriteFlat, instance.mFlat ? 1.0f : 0.0f);
                gl.glDrawArrays(GL_TRIANGLES, 0, 6);
            }
            gl.glDepthMask(GL_TRUE);
            gl.glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            gl.glUniform1f(sSpriteEmissive, 0.0f);
        }
    }
    // The port's own 3D particle effects (smoke, fire, sparks, water spray, flashes): soft tinted billboards with
    // procedural textures, alpha-blended smoke first and the additive fire/sparks over it, neither writing depth.
    if (!shadowPass && !lampPass && sSpriteProgram != 0 && !sEffects.empty())
    {
        EnsureEffectTextures(gl);
        gl.glUseProgram(sSpriteProgram);
        PortPass3D::UploadLight(gl, sSpriteLight);
        gl.glUniform1f(sSpriteShadowPass, 0.0f);
        gl.glUniform1f(sSpriteReflectionClipOn, PortPass3D::ReflectionClipOn() ? 1.0f : 0.0f);
        gl.glUniform1f(sSpriteReflectionClipZ, PortPass3D::ReflectionClipZ());
        gl.glUniform1i(sSpriteSheet, 0);
        gl.glUniform1f(sSpriteSoft, 1.0f);
        gl.glBindSampler(0, 0);
        gl.glActiveTexture(GL_TEXTURE0);
        gl.glBindVertexArray(sSpriteVao);
        gl.glBindBuffer(GL_ARRAY_BUFFER, sSpriteVbo);
        gl.glEnableVertexAttribArray(0);
        gl.glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 4, reinterpret_cast<const void*>(0));
        gl.glEnableVertexAttribArray(1);
        gl.glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 4,
                                 reinterpret_cast<const void*>(sizeof(float) * 2));
        gl.glEnable(GL_DEPTH_TEST);
        gl.glDepthMask(GL_FALSE);
        gl.glEnable(GL_BLEND);
        static const bool sNoEffects = getenv("REG2_3D_NOFX") != NULL;
        for (int pass = 0; pass < 2 && !sNoEffects; pass++)
        {
            const bool additive = pass == 1;
            gl.glBlendFunc(GL_SRC_ALPHA, additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
            gl.glUniform1f(sSpriteEmissive, additive ? 1.0f : 0.0f);
            GLuint bound = 0;
            for (int over = 0; over < 2; over++)
            {
                // The quads that keep the depth test first, then the ones drawn over the bodies without it.
                if (over == 0)
                {
                    gl.glEnable(GL_DEPTH_TEST);
                }
                else
                {
                    gl.glDisable(GL_DEPTH_TEST);
                }
                for (size_t i = 0; i < sEffects.size(); i++)
                {
                    const EffectQuad& e = sEffects[i];
                    if (e.mAdditive != additive || e.mNoDepth != (over == 1))
                    {
                        continue;
                    }
                    const GLuint texture = sEffectTex[e.mSlot];
                    if (!texture)
                    {
                        continue;
                    }
                    if (texture != bound)
                    {
                        gl.glBindTexture(GL_TEXTURE_2D, texture);
                        bound = texture;
                    }
                    gl.glUniform3f(sSpriteCentre, e.mX, e.mY, e.mZ);
                    gl.glUniform2f(sSpriteSize, e.mW, e.mH);
                    gl.glUniform1f(sSpriteAngle, e.mAngle);
                    gl.glUniform1f(sSpriteFlat, e.mFlat ? 1.0f : 0.0f);
                    gl.glUniform4f(sSpriteTint, e.mColour[0], e.mColour[1], e.mColour[2], e.mColour[3]);
                    gl.glDrawArrays(GL_TRIANGLES, 0, 6);
                }
            }
        }
        gl.glEnable(GL_DEPTH_TEST);
        gl.glDepthMask(GL_TRUE);
        gl.glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        gl.glUniform1f(sSpriteSoft, 0.0f);
        gl.glUniform1f(sSpriteEmissive, 0.0f);
        gl.glUniform4f(sSpriteTint, 1.0f, 1.0f, 1.0f, 1.0f);
    }
    gl.glBindVertexArray(0);
    gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    if (!shadowPass)
    {
        gl.glDisable(GL_BLEND);
        gl.glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
}

void BeginCarShadowCapture()
{
    sCarShadowCaptured.clear();
}

void CaptureCarShadow(const CarShadow& caster)
{
    sCarShadowCaptured.push_back(caster);
}

unsigned int CommitCarShadows()
{
    sCarShadowCommitted.swap(sCarShadowCaptured);
    sCarShadowCaptured.clear();
    unsigned int hash = 2166136261u;
    auto mix = [&hash](const void* pData, size_t size)
    {
        const unsigned char* pBytes = static_cast<const unsigned char*>(pData);
        for (size_t i = 0; i < size; i++)
        {
            hash ^= pBytes[i];
            hash *= 16777619u;
        }
    };
    for (size_t i = 0; i < sCarShadowCommitted.size(); i++)
    {
        const CarShadow& c = sCarShadowCommitted[i];
        mix(&c.mModel, sizeof(c.mModel));
        const float transform[6] = {c.mX, c.mY, c.mZ, c.mScale, c.mAngle, c.mPlanWidth};
        mix(transform, sizeof(transform));
        const float shape[2] = {c.mPlanHeight, c.mDamage};
        mix(shape, sizeof(shape));
        mix(&c.mDamageBits, sizeof(c.mDamageBits));
        mix(c.mDoors, sizeof(c.mDoors));
    }
    return hash;
}

void ClearCarShadows()
{
    sCarShadowCaptured.clear();
    sCarShadowCommitted.clear();
}

int CarShadowCount()
{
    return static_cast<int>(sCarShadowCommitted.size());
}

void DrawCarShadows(const GLFuncs& gl)
{
    if (sCarShadowCommitted.empty())
    {
        return;
    }
    if (!Ensure(gl) || !sReady)
    {
        return;
    }
    // The 3D view's model program draws them: inside BeginShadow the sun's pass is active, so uShadowPass carries the
    // cars' own models into the depth map exactly as it does for the 3D view's models.
    std::vector<Instance> saved;
    saved.swap(sInstances);
    sInstances.reserve(sCarShadowCommitted.size());
    for (size_t i = 0; i < sCarShadowCommitted.size(); i++)
    {
        const CarShadow& c = sCarShadowCommitted[i];
        Instance instance = {};
        instance.mModel = c.mModel;
        instance.mX = c.mX;
        instance.mY = c.mY;
        instance.mZ = c.mZ;
        instance.mScale = c.mScale;
        instance.mAngle = c.mAngle;
        instance.mHasColours = false;
        instance.mHasCarColours = true;
        instance.mSpriteKey = nullptr;
        instance.mSpriteShadow = false;
        instance.mFlat = false;
        instance.mProne = false;
    instance.mFall = 1.0f;
    instance.mProneDir = 0;
    instance.mPronePose = 0;
        instance.mPlanKey = nullptr;
        instance.mPlanWidth = c.mPlanWidth;
        instance.mPlanHeight = c.mPlanHeight;
        instance.mDamage = c.mDamage;
        instance.mDamageBits = c.mDamageBits;
        for (int d = 0; d < 4; d++)
        {
            instance.mDoors[d] = c.mDoors[d];
        }
        instance.mPunch = -1.0f;
        sInstances.push_back(instance);
    }
    const bool savedCarShadowDraw = sCarShadowDraw;
    sCarShadowDraw = true;
    Draw(gl);
    sCarShadowDraw = savedCarShadowDraw;
    sInstances.swap(saved);
}

void BeginPedShadowCapture()
{
    sPedShadowCaptured.clear();
}

void CapturePedShadow(const PedShadow& caster)
{
    sPedShadowCaptured.push_back(caster);
}

unsigned int CommitPedShadows()
{
    sPedShadowCommitted.swap(sPedShadowCaptured);
    sPedShadowCaptured.clear();
    unsigned int hash = 2166136261u;
    auto mix = [&hash](const void* pData, size_t size)
    {
        const unsigned char* pBytes = static_cast<const unsigned char*>(pData);
        for (size_t i = 0; i < size; i++)
        {
            hash ^= pBytes[i];
            hash *= 16777619u;
        }
    };
    for (size_t i = 0; i < sPedShadowCommitted.size(); i++)
    {
        const PedShadow& c = sPedShadowCommitted[i];
        mix(&c.mModel, sizeof(c.mModel));
        const float transform[6] = {c.mX, c.mY, c.mZ, c.mScale, c.mAngle, c.mPhase};
        mix(transform, sizeof(transform));
        const float motion[2] = {c.mSwing, c.mRun};
        mix(motion, sizeof(motion));
        mix(c.mColours, sizeof(c.mColours));
        mix(&c.mOutfit, sizeof(c.mOutfit));
        const unsigned char down = c.mDown ? 1 : 0;
        mix(&down, sizeof(down));
        const float fall[3] = {c.mFall, static_cast<float>(c.mFallDir), static_cast<float>(c.mFallPose)};
        mix(fall, sizeof(fall));
    }
    return hash;
}

void ClearPedShadows()
{
    sPedShadowCaptured.clear();
    sPedShadowCommitted.clear();
}

int PedShadowCount()
{
    return static_cast<int>(sPedShadowCommitted.size());
}

void DrawPedShadows(const GLFuncs& gl)
{
    if (sPedShadowCommitted.empty())
    {
        return;
    }
    if (!Ensure(gl) || !sReady)
    {
        return;
    }
    std::vector<Instance> saved;
    saved.swap(sInstances);
    sInstances.reserve(sPedShadowCommitted.size());
    for (size_t i = 0; i < sPedShadowCommitted.size(); i++)
    {
        const PedShadow& c = sPedShadowCommitted[i];
        if (c.mDown)
        {
            AddPedLying(c.mModel, c.mX, c.mY, c.mZ, c.mScale, c.mAngle, c.mColours, c.mFall, c.mOutfit,
                        c.mFallDir, c.mFallPose);
        }
        else
        {
            AddPed(c.mModel, c.mX, c.mY, c.mZ, c.mScale, c.mAngle, c.mColours, c.mPhase, c.mSwing, 0.0f, false,
                   0.0f, 0.0f, 0, 0, 0, -1.0f, 0.0f, c.mOutfit, 0.0f, c.mRun);
        }
    }
    const bool savedCarShadowDraw = sCarShadowDraw;
    sCarShadowDraw = true;
    Draw(gl);
    sCarShadowDraw = savedCarShadowDraw;
    sInstances.swap(saved);
}

void Shutdown()
{
    sCarShadowCaptured.clear();
    sCarShadowCommitted.clear();
    sPedShadowCaptured.clear();
    sPedShadowCommitted.clear();
    sReady = false;
}
} // namespace PortModels3DDraw
