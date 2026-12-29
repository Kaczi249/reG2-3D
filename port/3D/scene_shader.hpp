// One shader core for both views: the lighting, the water and the surface shading shared by the 3D view and the
// top-down game. The two modes differ in how they get the vertices on screen (a camera projection against a tile of
// the map, or the game's own screen-space quads), not in how a surface is lit: a street lamp, the level's ambient,
// the sun and its shadows, the specular of paint and chrome, and the ripple of water are the same maths in both.
//
// A pass includes the core by putting the SCENE_CORE marker in its own fragment source; PortScene::WithCore does the
// substitution. Everything the core reads comes through uniforms whose names and units are the same in both passes —
// the comment above each function says which.
#pragma once

#include <string>
#include <vector>

#include "gl_funcs.hpp"

namespace PortScene
{
// The shared GLSL: SceneLightContribution, SceneSpecular, SceneWater, SceneSunTerm, SceneFog.
const char* CoreGlsl();

// The texture unit the water specular map is bound to in both programs that run SceneWater (the 3D world shader and
// the top-down scene shader). One unit, far above the tile/shadow/AO/light-grid units the two passes already use.
const int kWaterSpecMapUnit = 8;

// The tileable water specular map SceneWater samples: R/G a ripple normal, B the specular intensity, A a crest mask.
// Generated procedurally once (no game art is copied into it) and left bound on the current texture unit; 0 when the
// GL context could not make it.
GLuint WaterSpecularMap(const GLFuncs& gl);

// The same map's pixels (RGBA8, size x size), for a renderer that needs the texels without GL (the Vulkan world
// pass, port/3D/vk3d.cpp): generated once, the same noise and the same encoding the GL texture holds.
void WaterSpecularPixels(int* pSize, std::vector<unsigned char>* pPixels);

// Turn 831: the world's environment cube map — the sky around the map (horizon/zenith gradient, sun or moon glow,
// the ground's own bounce below the horizon), generated on the CPU from the frame's sun and weather values and
// uploaded as a GL cube map with a mip chain (the mip level is the roughness blur). The water's sky reflection and
// the world's glossy surfaces (the tile specular map) sample it. kEnvCubeUnit is the unit the world pass binds it to.
const int kEnvCubeUnit = 14;

struct EnvCubeParams
{
    float mHorizon[3];
    float mTop[3];
    float mGround[3];     // the lower hemisphere's colour (the street's own bounce), already in colour units
    float mSunDir[3];
    float mSunColour[3];  // the sun/moon disc's colour, pre-scaled by its strength
    float mCloudCover;
};

// The cube faces' pixels (six RGBA8 faces, size x size, +X -X +Y -Y +Z -Z, GL cube map layout) for one parameter set.
void EnvCubePixels(const EnvCubeParams& params, int size, std::vector<unsigned char>* pPixels);

// Uploads (or refreshes, when the frame's values moved) the cube map and leaves it bound on the current unit.
// `pChanged` reports whether the texture was regenerated; 0 when GL refused the texture.
GLuint EnvCubeMap(const GLFuncs& gl, const EnvCubeParams& params, bool* pChanged = nullptr);

// Forgets both maps: their GL context is gone (PortFrame3D::ContextLost).
void ContextLost();

// `body` with the SCENE_CORE marker replaced by the core (unchanged when the marker is absent).
// `cloudMap`: the clouds' shadow is read from the 3D pass's map (pass3d.cpp, UploadLight) and not asked of the field.
std::string WithCore(const std::string& body, bool cloudMap = false);
bool CloudMapOn();
int CloudShadowOn();
// The shadow kernel's radius and the fog's layers on this device; Vulkan's modules take them as specialization constants.
int PcfRadius();
int FogSteps(); // whether the clouds throw a shadow at all (REG2_3D_CLOUDSHADOW)
} // namespace PortScene
