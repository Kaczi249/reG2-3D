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
// The shared GLSL: SceneAmbient, SceneLightContribution, SceneSpecular, SceneWater, SceneFog.
const char* CoreGlsl();

// The texture unit the water specular map is bound to in both programs that run SceneWater (the 3D world shader and
// the top-down scene shader). One unit, far above the tile/shadow/AO/light-grid units the two passes already use.
const int kWaterSpecMapUnit = 8;

// The tileable water specular map SceneWater samples: R/G a ripple normal, B the specular intensity, A a crest mask.
// Generated procedurally once (no game art is copied into it) and left bound on the current texture unit; 0 when the
// GL context could not make it.
GLuint WaterSpecularMap(const GLFuncs& gl);

// The same map's pixels (RGBA8, size x size), for a renderer that needs the texels without GL (the Vulkan world
// pass, Source/3D/vk3d.cpp): generated once, the same noise and the same encoding the GL texture holds.
void WaterSpecularPixels(int* pSize, std::vector<unsigned char>* pPixels);

// `body` with the SCENE_CORE marker replaced by the core (unchanged when the marker is absent).
std::string WithCore(const std::string& body);
} // namespace PortScene
