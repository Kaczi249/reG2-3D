// The 3D pipeline's shared state: one perspective camera, one sun, one off-screen target that the world and the
// models draw into, and the composite of that target into the game's own frame, under the HUD.
//
// Nothing here reads the game's camera: the game keeps drawing its sprites in its own top-down projection, and this
// is a second, independent view of the same level, built from the level's own blocks and models.
#pragma once

#include "gl_funcs.hpp"
#include "shader_common.hpp"

#include <string>
#include <vector>

class GLRenderer;

namespace PortPass3D
{
// The moving lights that get their own shadow map in a frame: a street lamp, a car's headlights, the one the player
// is about to walk into. One map was not enough: only the nearest light cast shadows, so the next lamp down the
// street had a lit pool with no shadows at all until it became the chosen one and its map popped in.
// This is how many the shader's slot block holds; how many a frame fills is LampSlotCount() below.
constexpr int kLampShadowSlots = 16;

// The frame's dynamic lights are grouped by place (16 per group) for the shader's per-pixel loop: each group has a
// bounding sphere, so a pixel that is out of reach of all 16 lights skips them in one test instead of sixteen.
constexpr int kDynLightGroup = 16;
// The most lights any device is asked for (the CPU keeps at most this many; the shader holds DynLightCount()).
constexpr int kMaxDynLights = 256;
constexpr int kDynGroups = kMaxDynLights / kDynLightGroup;

// How many dynamic lights the shaders are compiled for on this driver. The light arrays are a std140 uniform block,
// so what limits them is GL_MAX_UNIFORM_BLOCK_SIZE ((block - 16) / 65 lights, rounded down to a group) and not the
// 224 fragment uniform vectors a GLES 3.0 phone may report: as plain uniforms 256 lights were 1024 of those and the
// world and model programs did not link on the phone at all. REG2_3D_DYNLIGHTS overrides the count; an Android build
// asks for fewer than a desktop because the per-pixel loop over the lights is the night frame's own cost there.
int DynLightCount();
// How many lamp shadow slots a frame fills: the block holds kLampShadowSlots, and a phone fills fewer, since every
// active slot is a depth pass over the world and the models. REG2_3D_LAMPSLOTS overrides it.
int LampSlotCount();

struct Vec3
{
    float mX, mY, mZ;
};

// The camera: a basis plus a vertical field of view. `mValid` is false until the frame code has set one.
struct Camera
{
    Vec3 mEye;
    Vec3 mRight;
    Vec3 mUp;
    Vec3 mFwd;
    float mTanHalfFov;
    float mAspect;
    bool mValid;
};

// The weather on top of the clock: how much of the sun gets through, how thick the fog is, and the sky's two
// colours. The presets are blended into each other, so a change never snaps.
enum class Weather
{
    Clear,
    Overcast,
    Fog,
    Rain,
};

struct WeatherState
{
    float mSunScale;    // what the sun's colour is multiplied by
    float mAmbientScale;// the hemispheric ambient
    float mFogDensity;
    float mCloudCover;  // 0 clear sky, 1 overcast
    Vec3 mSkyTop;       // straight up
    Vec3 mSkyHorizon;   // where the fog fades to
};


// `name` is clear, overcast, fog or rain; unrecognised names leave the weather alone.
void SetWeather(const char* name);
// Blends towards the preset that is due, and towards the next one when the automatic cycle asks for it.
void UpdateWeather(float seconds);
WeatherState GetWeather();

// The light of the level's clock. `mAmbient` is the level's ambient just as the top-down view multiplies its tiles by
// it (MapRenderer -> port_SetAmbient, read back through PortDayNight::Lighting), and `mShadeLo` is how much of that
// light a face turned from the sun keeps. `mColour` is only the sun's tint on the light it shapes (luminance about
// 1); `mSky` is where the fog fades to. Through all of this the picture keeps the top-down view's own colours, and
// the top-down view has no sun at all — the direction, the shape and the shadows are the 3D view's one addition.
struct Sun
{
    Vec3 mToSun;
    Vec3 mColour;
    Vec3 mAmbient;
    Vec3 mSky;
    float mShadeLo;
    // How strong the directional light is this hour (0..1): high sun strong, low sun weak, the moon weaker still.
    // SceneSunTerm scales the sun's shape by it, so a weak light casts a shallower shadow.
    float mStrength = 1.0f;
    // Turn 329: the global ambient illumination — a sky/ground hemisphere added on top of the flat `mAmbient`.
    // An up-facing surface takes `mAmbientSky`, a wall or an underside `mAmbientGround` (ground bounce), times
    // `mAmbientHemi`: 0 in full daylight (the by-day 3D <-> top-down parity is the flat number alone) and 1 at
    // night/dusk. `Shade` multiplies the sum by the AO, as it does the flat ambient.
    Vec3 mAmbientSky;
    Vec3 mAmbientGround;
    float mAmbientHemi = 0.0f;
};

// Sets the renderer the composite goes through; called from the renderer's own BeginScene.
void SetRenderer(GLRenderer* pRenderer);
GLRenderer* Renderer();

// The GL function table of the renderer the passes go through, for the code that has no renderer argument.
const GLFuncs& Funcs();

void SetCamera(const Camera& camera);
const Camera& GetCamera();
void SetSun(const Sun& sun);
const Sun& GetSun();
// The sun with the weather applied, which is what the passes upload.
Sun EffectiveSun();

// Prepares the target and the composite program.
bool Ensure(GLRenderer* pRenderer);
bool Ready();

// The sun's shadow map. `BeginShadow` binds a depth-only target and sets the light's basis around `centre` (the
// character), the geometry passes then project into the light's space, and `EndShadow` puts the camera's target back
// and arms the sampler. False when the target could not be created: without it the sun simply lights everything.
// At night the directional light is the moon and its shadow is switched off: only the lamps' perspective maps run.
void SetSunShadowsEnabled(bool enabled);
bool SunShadowsEnabled();
// The clock's night weight (0 day, 1 full night): lights the hemisphere ambient's sky/ground balance and widens the
// directional shadow's penumbra, so the moon's own shadow is present but soft while the sun's stays crisp.
void SetNight(float night);
float Night();
bool BeginShadow(const Vec3& centre);
void EndShadow();
bool ShadowPass();
GLuint ShadowTexture();

// A second, tight sun map around the character for the 3D view: the same light and basis as the main box (280 cells
// a side leaves each texel 6 cm wide, so near shadows came out soft next to the top-down view's 1 cm), rendered
// after the main one with a 48-cell box centred on the same point. The scene shader takes it where it is in range
// and crossfades back to the far map at its edge. Never rendered in the top-down view: that one already asks for a
// small box. False when the target could not be created (the far map alone still works).
bool BeginShadowNear(const Vec3& centre);
void EndShadowNear();
bool ShadowNearPass();
GLuint ShadowNearTexture();

// Up to kLampShadowSlots nearby lamps (street lamps at night, car headlights) get perspective depth maps in a 4x3
// atlas, all drawn from the same geometry in the same frame: a body can cast a shadow from several lights at once. Selection keeps a light in its slot while it stays in
// reach, so walking down the street does not make shadows jump from one lamp to the next.
// BeginLampShadows picks the frame's lights around `centre` (the character, not the camera: rotating the view must
// not change which lights cast shadows) and returns how many slots are active (0 when none is near); each active
// slot is then drawn with BeginLampShadowPass / geometry / EndLampShadowPass.
// Optional floor query for the lamps (set by the 3D view from the map): the perspective cone of a street lamp has
// to cover the light's whole pool on the floor under it, and a lamp close to the ground needs a much wider cone
// than a tall one. Without a query the cone falls back to the fixed 6.0.
void SetLampGroundQuery(float (*pQuery)(float x, float y));
int BeginLampShadows(const Vec3& centre);
bool LampShadowSlotActive(int slot);
// The active slot's light: its position and the reach its pool needs (for deciding whether the pool can be on screen).
void LampShadowSlotSphere(int slot, Vec3* pCentre, float* pRadius);
bool BeginLampShadowPass(int slot);
void EndLampShadowPass();
bool LampShadowPass();
int LampShadowPassSlot();
GLuint LampShadowTexture();
// Where the current lamp pass is centred and how far its reach goes, for the geometry cull of that pass.
Vec3 LampShadowCentre();
float LampShadowReach();

// The water's planar reflection: a colour+depth target the same size as the frame, rendered with the camera the
// caller has mirrored across the water plane. The geometry passes clip everything below `clipZ` while it is on, and
// the water shader samples the finished target by screen position. `ReflectionAvailable` is true between a
// successful Begin/End pair (the reflection target holds this frame's mirror); a pass that is not drawn leaves it
// false and the water falls back to the analytic sky reflection.
bool BeginReflection();
void EndReflection();
// True while the water mirror pass runs (the models/sprites drawn then are its capture, mPass -2).
bool ReflectionPass();
bool ReflectionAvailable();
void SetReflectionAvailable(bool on);
GLuint ReflectionTexture();
// Clip plane for the reflection pass: `on` with the world height under which a fragment is dropped (the water
// surface itself must not reflect itself into the mirror target).
void SetReflectionClip(bool on, float z);
bool ReflectionClipOn();
float ReflectionClipZ();
void ScreenSize(int* pWidth, int* pHeight);

// Binds the target, sets the viewport and clears it to the sky. The passes draw between this and Compose.
void Begin();

// Draws the finished target into the game's own frame with the renderer's own pipeline state dropped, so the HUD
// the game draws next lands on top of it.
// The 3D frame's post pass (depth of field, god rays, lens flare) from the completed colour+depth target into its
// own target, which Compose then copies. `focusDistance` is the eye-to-look-at distance in cells.
void PostProcess(GLRenderer* pRenderer, float focusDistance);
// Turn 306: advances the motion blur's previous camera without drawing the GL post pass (Vulkan-only mode).
void AdvancePostCamera();
void Compose(GLRenderer* pRenderer);
// V4's per-frame composite (on by default on a desktop since turn 341; REG2_3D_VULKANFRAME=0 or REG2_3D_VULKAN=0
// turns it off): the Vulkan picture of this frame is drawn into the game's target over the GL one, with the same
// present draw Compose uses. No-op when the frame was not rendered by the Vulkan backend.
void CompositeVulkanFrame(GLRenderer* pRenderer);
// Turn 306: one renderer at a time. With the per-frame Vulkan path on only the Vulkan
// backend draws the 3D picture: the GL passes still walk this frame's world, models and sprites to feed the capture
// the Vulkan shot replays, but nothing is rasterised on GL — no world, no models, no sky, no GL post pass. True from
// the frame after the Vulkan shot first produced a valid picture, so a first frame (or one after a Vulkan failure)
// still draws on GL, and while a gl* debug shot is waiting. REG2_3D_VULKANBOTH=1 keeps the both-renderers mode.
bool VulkanOnly();
// Turn 343: the 2D top-down view's shadow maps through the Vulkan backend. `TopDownShadowsVulkan` says whether they
// come from Vulkan (the default whenever the Vulkan path is on; REG2_3D_TDGL=1 brings the original GL depth passes
// back, and a build without the backend keeps them). `BeginVulkanShadowCapture` arms the caster capture for the
// top-down caster draws, and `VulkanShadowMaps(mask)` renders the maps that state names — mask 1 the sun's far map,
// 4 the lamp atlas, 0 both — and uploads them into the GL depth textures `ShadowTexture()` / `LampShadowTexture()`
// return, which is what the 2D shader still samples.
bool TopDownShadowsVulkan();
// Turn 355: the frame is the Vulkan top-down view (the world pass from the game's own top-down camera with sprites
// instead of models). The per-frame Vulkan picture then has no post pass — the 2D view never had one.
void SetTopDownFrame(bool on);
bool TopDownFrame();
void BeginVulkanShadowCapture();
bool VulkanShadowMaps(int mask);

// Debug: writes the window as the player sees it (after the composite) when REG2_3D_FULLSHOT names a file.
void DumpFullFrame(GLRenderer* pRenderer, unsigned int fbo, int width, int height);

// Writes the frame the game itself drew — in the top-down view, the finished logical frame before the HUD — to a
// PNG. The 3D view can only be judged against the picture the original renderer makes of the same cells.
bool SaveLogicalFrame(const char* pPath);
// A PNG from RGBA pixels, with the fork's own writer (the Vulkan backend dumps its own frames with it).
bool SavePng(const char* pPath, const std::vector<unsigned char>& pixels, int width, int height, bool flip);

// The box the shadow map covers: the sun's pass can skip anything outside it.
Vec3 ShadowCentre();
float ShadowExtent();
// How many cells the far shadow box moves before it is redrawn (4 desktop, 8 Android, REG2_3D_SHADOWSNAP).
int ShadowSnap();
// The half-size of that box in cells for the next pass; 0 goes back to the default (280, or
// REG2_3D_SHADOWEXTENT). The top-down view shows a dozen cells, so it asks for a small box: the same 4096-texel map
// then has five times the resolution there and the sun's pass has a hundredth of the geometry to draw.
void SetShadowExtent(float cells);

// The GLSL the world and the model passes share, so the two cannot drift into different tone mapping or fog.
const char* CameraGlsl();
// The lighting GLSL with this driver's dynamic light count substituted for the REG2_DYN_LIGHT_COUNT marker: the
// light block's arrays are sized by it, so the shader a phone compiles holds as many lights as its block can take.
std::string LightingGlsl();

// The shared lighting uniforms: looked up once per program, uploaded before its draws.
struct LightUniforms
{
    GLint mEye, mRight, mUp, mFwd, mTanHalf, mAspect, mNearFar;
    GLint mSunDir, mSunColour, mAmbientLight, mShadeLo, mSkyColour, mFogDensity, mModern;
    // The cloud layer: its clock (seconds) and the weather state's cloud cover.
    GLint mCloudTime, mCloudCover;
    // Turn 329: the global ambient hemisphere (sky colour, ground bounce, weight).
    GLint mAmbientSky, mAmbientGround, mAmbientHemi;
    // The clock's night weight (0 day, 1 full night) and how wide the directional shadow's penumbra is this frame.
    GLint mNight, mShadowSoft, mSunStrength;
    GLint mLightRight, mLightUp, mLightFwd, mLightDepth, mLightExtent, mLightCentre, mShadowMap, mShadowTexel;
    GLint mLightNearExtent, mLightNearDepth, mShadowNearMap, mShadowNearTexel;
    // The lamp atlas and the projection of the pass being drawn (the scalar ones are the vertex stage's ProjectLamp).
    GLint mLampPass, mLampShadowMap, mLampShadowTexel;
    GLint mLampPos, mLampRight, mLampUp, mLampFwd, mLampTan, mLampNearFar;
    // The two std140 blocks the light arrays live in (DynLights in shader_common.cpp, LampSlots in scene_shader.cpp),
    // as the program's own block indices — -1 when the program has no such block, a depth pass for instance. The
    // arrays behind them are filled by one glBufferData in UploadLight instead of a glUniform per element.
    GLint mDynBlock;
    GLint mLampBlock;
};

// A light that moves with the frame: the level's own lamps and the light effects the game submitted for this frame
// (frame_lights.hpp), so the 3D view lights a street the way the top-down view does. `mRange` is in cells and the
// falloff is linear, as LightSum in gl_renderer.cpp has it; a light with mBeam > 0 spreads along (mDirX, mDirY)
// instead of lighting a ball, and every light stops above mCeiling.
struct DynamicLight
{
    Vec3 mPos;
    Vec3 mColour;
    float mRange;
    float mCeiling = 1e6f;
    float mDirX = 0.0f, mDirY = 0.0f, mWidth = 0.0f, mBeam = 0.0f;
};

// Set once per frame, before the passes draw. Up to kMaxDynamicLights are kept, the ones farthest from `centre` first.
void SetDynamicLights(const DynamicLight* pLights, int count, const Vec3& centre);
int DynamicLightCount();
void LookUpLight(const GLFuncs& gl, const PortShader::Program& program, LightUniforms* pUniforms);
void UploadLight(const GLFuncs& gl, const LightUniforms& uniforms);

// The frame's values as the world shaders see them: 28 vec4 rows in the order of the WorldFrame block in
// Source/3D/vulkan3d/world_frame.glsl (the Vulkan world pass uploads these into its UBO; UploadLight pushes the same
// numbers through glUniform, so the GL and Vulkan pictures are lit by one set of values).
constexpr int kWorldFrameRows = 28;
void GetWorldFrameValues(float pRows[kWorldFrameRows][4]);

// The renderer's baked ambient occlusion volumes (sides, up), their grid and the strength, for the 3D view's own
// AO (SceneOcclusion in Source/3D/shader/lighting.glsl): the same volumes the top-down scene shader samples. False
// when the renderer has none (classic mode, AO off).
bool AoVolumes(unsigned int* pSides, unsigned int* pUp, float* pStrength, float pGrid[3]);
// Turn 292: the same two volumes for the Vulkan backend, which uploads them as 3D images (it cannot sample the GL
// textures): a generation that changes when the renderer re-bakes them, and the volume's RGBA8 texels. The Vulkan
// cache reads again only when the generation moves.
unsigned int AoVolumeGeneration();
// Turn 295: the eye the top-down scene shader turns a surface's normal towards (kSceneFS's wn): the game's own
// top-down camera (CurrentTopDownPose), not the shared core's fake uEye.
void SetTopDownFaceEye(float x, float y, float z);
// Turn 299: the texture filter the top-down view draws its tiles with (gl_texture_filter: 0 bilinear, 1 trilinear,
// 2 anisotropic, 3 pixelated, 4 sharp bilinear). The 3D world samples its tiles the same way, so the two views'
// art matches — linear magnification against the 3D's nearest was the last visible difference on a grazing wall.
int TileTextureFilter();
// Turn 295/299: the game's per-face tile shade (MapRenderer::set_shading_lev) — the top-down view multiplies its
// tile art by it, so the 3D world does too. set_shading_lev produces only eight distinct values (several fields are
// the same expression); the eight are read live each frame, so a script that changes the shading level changes the
// 3D faces with the top-down ones:
//   0 mColourT1 (-x face)        1 mRightColour (+x face)        2 mColourT2 (+y face, = base shade)
//   3 mColourT3 (-y face)        4 mDcolour (lid, diag down-left, = mColor)
//   5 mDiagUpRightColour (= slope west)  6 mSlopeSouthColour (= tri-diag down-right)  7 mSlopeEastColour
// False (all 1) when there is no map renderer yet.
bool FaceShadeGroups(float pGroups[8]);
bool AoVolumePixels(int index, std::vector<unsigned char>* pPixels, int pGrid[3]);

// The two std140 light tables exactly as UploadLight writes them into the GL blocks (DynLights, LampSlots), for the
// Vulkan world pass's descriptor buffers.
void DynLightTable(std::vector<unsigned char>* pOut);
void LampSlotTable(std::vector<unsigned char>* pOut);

// The world-only shots of the Vulkan migration's V1 check: `vkworld` renders the Vulkan world pass and `glworld`
// dumps the GL 3D target right after the world draw. Called once a frame right after PortWorld3D::Draw.
void PumpWorldShots();
// The model shots of V2: BeginModelCapture arms the capture (when `vkmodels` is pending) before the model draw,
// PumpModelShots renders the Vulkan world + model pass and dumps `glmodels` right after the model draw.
void BeginModelCapture();
// True while a vkmodels capture is armed: the shadow passes' caches have to redraw on that frame so the capture
// sees their caster draws.
bool ModelCaptureArmed();
// Snapshot of the reflection pass's frame rows and light tables (when a capture is armed), for the Vulkan reflection
// shot.
void CaptureReflectionFrame();
void PumpModelShots();

// V4: the post pass's inputs — 14 vec4 rows in the order of the PostFrame block (vulkan3d/post_frame.glsl), the same
// numbers the GL post program is handed. The focus distance is the value the frame passes to PostProcess.
constexpr int kPostFrameRows = 14;
void SetPostFocus(float focusDistance);
void GetPostFrameValues(float pRows[kPostFrameRows][4]);

void Shutdown();
} // namespace PortPass3D
