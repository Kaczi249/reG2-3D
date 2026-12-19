#include "shader_common.hpp"

#include <cstring>
#include <vector>

namespace PortShader
{
namespace
{
// The GLSL version header the context needs: the port asks for GLES 3.2 on a GLES driver and for 3.3 core elsewhere.
// The int precision is spelled out on the GLES side as well: the fragment stage's default int precision is mediump
// (16 bits), and the lighting indexes its arrays and bit-tests its group counters with ints. Desktop drivers default
// to highp, phones do not, and a 16-bit index into a 256-light table is how a light loop reads the wrong light.
const char* VersionHeader(bool es)
{
    return es ? "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\n"
              : "#version 330 core\n";
}

GLuint Compile(const GLFuncs& gl, GLenum type, const char* body, bool es, const char* tag)
{
    const char* pHeader = VersionHeader(es);
    GLuint shader = gl.glCreateShader(type);
    const char* sources[2] = {pHeader, body};
    gl.glShaderSource(shader, 2, sources, nullptr);
    gl.glCompileShader(shader);
    GLint ok = 0;
    gl.glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok)
    {
        char log[2048];
        gl.glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        fprintf(stderr, "[%s] shader error: %s\n", tag, log);
        gl.glDeleteShader(shader);
        return 0;
    }
    return shader;
}
} // namespace

Program Build(const GLFuncs& gl, bool es, const char* vs, const char* fs, const char* tag)
{
    return BuildWithAttributes(gl, es, vs, fs, tag, nullptr, 0);
}

Program BuildWithAttributes(const GLFuncs& gl, bool es, const char* vs, const char* fs, const char* tag,
                            const char* const* pNames, int attributeCount)
{
    Program program = {0, false};
    GLuint vert = Compile(gl, GL_VERTEX_SHADER, vs, es, tag);
    GLuint frag = Compile(gl, GL_FRAGMENT_SHADER, fs, es, tag);
    if (!vert || !frag)
    {
        if (vert)
        {
            gl.glDeleteShader(vert);
        }
        if (frag)
        {
            gl.glDeleteShader(frag);
        }
        return program;
    }
    program.mId = gl.glCreateProgram();
    gl.glAttachShader(program.mId, vert);
    gl.glAttachShader(program.mId, frag);
    for (int i = 0; i < attributeCount; i++)
    {
        gl.glBindAttribLocation(program.mId, static_cast<GLuint>(i), pNames[i]);
    }
    gl.glLinkProgram(program.mId);
    gl.glDeleteShader(vert);
    gl.glDeleteShader(frag);
    GLint ok = 0;
    gl.glGetProgramiv(program.mId, GL_LINK_STATUS, &ok);
    if (!ok)
    {
        char log[2048];
        gl.glGetProgramInfoLog(program.mId, sizeof(log), nullptr, log);
        fprintf(stderr, "[%s] link error: %s\n", tag, log);
        return program;
    }
    program.mOk = true;
    return program;
}

GLint Uniform(const GLFuncs& gl, const Program& program, const char* name)
{
    return program.mOk ? gl.glGetUniformLocation(program.mId, name) : -1;
}

// World position from the instance transform, then the camera's basis: the port has no matrix uniforms in its
// function table, so the view is three dot products and the projection is written out.
const char* kCameraGlsl =
    "uniform vec3 uEye;\n"
    "uniform vec3 uRight;\n"
    "uniform vec3 uUp;\n"
    "uniform vec3 uFwd;\n"
    "uniform float uTanHalf;\n"
    "uniform float uAspect;\n"
    "uniform vec2 uNearFar;\n"
    // The planar-reflection pass clips everything below the water plane so the water surface and everything under it
    // cannot appear in its own mirror. Off (0) in every ordinary pass.
    "uniform float uReflectionClipOn;\n"
    "uniform float uReflectionClipZ;\n"
    "vec4 ProjectWorld(vec3 world, out vec3 viewDir)\n"
    "{\n"
    "  vec3 rel = world - uEye;\n"
    "  vec3 view = vec3(dot(rel, uRight), dot(rel, uUp), dot(rel, uFwd));\n"
    "  viewDir = normalize(rel);\n"
    // The clip w is the true view depth, not clamped to the near plane: clamping gave geometry behind the eye a
    // positive w, so a wall right beside the camera was projected across the screen instead of being clipped by the
    // near plane. The projection itself is unchanged for view.z > near (clip.xy stay unmultiplied, w = view.z).
    "  float z = view.z;\n"
    "  float scale = 1.0 / (uTanHalf * uAspect);\n"
    "  return vec4(view.x * scale, view.y / uTanHalf, (z * (uNearFar.x + uNearFar.y) - 2.0 * uNearFar.x * uNearFar.y)\n"
    "              / (uNearFar.y - uNearFar.x), z);\n"
    "}\n";

// The sun's side: the basis the depth pass renders from and the fragment stage samples with. An orthographic box
// around the character, `uLightExtent` cells to each side, `uLightDepth` from the near to the far plane along the sun.
const char* kLightGlsl =
    // The lamp's perspective projection: the same light the fragment stage shadows from, rendered as a depth map
    // along its own direction (a street lamp looks down, a headlight along its beam).
    "uniform float uLampPass;\n"
    "uniform vec3 uLampPos;\n"
    "uniform vec3 uLampRight;\n"
    "uniform vec3 uLampUp;\n"
    "uniform vec3 uLampFwd;\n"
    "uniform float uLampTan;\n"
    "uniform vec2 uLampNearFar;\n"
    // A real perspective projection (w = z) instead of clamping the depth: a wall that rises past the lamp has half
    // its quad behind it, and a clamped w = 1 vertex there drew a depth triangle across the whole map — the street
    // under the lamp went black. With w = z the GPU's own clipping drops exactly what is behind the light.
    "vec4 ProjectLamp(vec3 world)\n"
    "{\n"
    "  vec3 rel = world - uLampPos;\n"
    "  float x = dot(rel, uLampRight);\n"
    "  float y = dot(rel, uLampUp);\n"
    "  float z = dot(rel, uLampFwd);\n"
    "  float ndc = (z - uLampNearFar.x) / max(uLampNearFar.y - uLampNearFar.x, 1e-4) * 2.0 - 1.0;\n"
    "  return vec4(x / uLampTan, y / uLampTan, ndc * z, z);\n"
    "}\n"
    "uniform vec3 uLightRight;\n"
    "uniform vec3 uLightUp;\n"
    "uniform vec3 uLightFwd;\n"
    "uniform vec2 uLightDepth;\n"
    "uniform float uLightExtent;\n"
    "uniform vec3 uLightCentre;\n"
    "vec4 ProjectLight(vec3 world)\n"
    "{\n"
    "  vec3 rel = world - uLightCentre;\n"
    "  float x = dot(rel, uLightRight) / uLightExtent;\n"
    "  float y = dot(rel, uLightUp) / uLightExtent;\n"
    "  float z = (dot(rel, uLightFwd) - uLightDepth.x) / (uLightDepth.y - uLightDepth.x);\n"
    "  return vec4(x, y, z * 2.0 - 1.0, 1.0);\n"
    "}\n";

// The lighting, in the top-down view's own arithmetic: the art as it is, times the level's ambient, times the lights
// that reach the pixel. Nothing is decoded, tonemapped or graded — the palette of the tiles is the palette the
// original draws with. The 3D view adds only what the top-down view has not got: a sun (or moon) direction and its
// shadows, which modulate that light instead of replacing it.
const char* kLightingGlsl =
    // The shared core (port/renderer/scene_shader.cpp): uEye, uSunDir, uSunColour, uAmbientLight, uSkyColour,
    // uFogDensity and the surface lighting itself — the same functions the top-down view's scene shader includes.
    "SCENE_CORE\n"
    // The sun's box, its shadow map and its shape (ShadowCoord, SceneShadow, SceneSunTerm, uShadeLo, uModern) are
    // the shared core's now: the top-down view samples the same map with the same functions.
    "// The frame's moving lights: the level's lamps and the game's light effects, the same list the top-down view adds\n"
    "// up (LightSum in gl_renderer.cpp). The 3D view keeps the strongest candidates around the character (256 on a\n"
    "// desktop): at 128 a busy night street cut off lamps about twenty cells away, so their pools popped in as the\n"
    "// player walked. How many this program holds is the count PortPass3D::DynLightCount() chose for the driver and\n"
    "// substituted for REG2_DYN_LIGHT_COUNT below (pass3d.cpp, LightingGlsl).\n"
    "#define kMaxDynLights REG2_DYN_LIGHT_COUNT\n"
    // The grouping the CPU side fills (pass3d.hpp kDynLightGroup / kDynGroups): 16 lights per bounding sphere.
    "#define kDynLightGroup 16\n"
    "#define kDynGroups (kMaxDynLights / kDynLightGroup)\n"
    // The arrays are a std140 uniform block, not plain uniforms. As plain uniforms 256 lights were 1024 fragment\n"
    "// uniform vectors on their own (three vec4 per light plus its shadow-slot row), and a GLES 3.0 fragment stage may\n"
    "// report as few as 224 for everything: the world and model programs failed to link on the phone, which is why the\n"
    "// 3D view drew nothing there while the top-down view (a block already) kept working. A block is sized by\n"
    "// GL_MAX_UNIFORM_BLOCK_SIZE instead, and one glBufferData replaces the thousand glUniform calls of a pass.\n"
    "//\n"
    "// std140, in this order (UploadDynLights in pass3d.cpp writes exactly these offsets, 16 bytes an element):\n"
    "//   vec4 uDynPosRange[kMaxDynLights]    xyz the light, w its reach in cells\n"
    "//   vec4 uDynColourCeil[kMaxDynLights]  rgb the light, w the height it stops at\n"
    "//   vec4 uDynDir[kMaxDynLights]         xy a beam's direction, z its half width, w 1 for a beam\n"
    "//   int  uDynShadowSlot[kMaxDynLights]  the lamp shadow slot that shadows this light, or -1\n"
    "//   vec4 uDynGroup[kDynGroups]          one bounding sphere (xyz centre, w radius) per 16 lights\n"
    "//   int  uDynCount                      how many of the arrays are filled this frame\n"
    "layout(std140) uniform DynLights {\n"
    "  vec4 uDynPosRange[kMaxDynLights];\n"
    "  vec4 uDynColourCeil[kMaxDynLights];\n"
    "  vec4 uDynDir[kMaxDynLights];\n"
    "  int uDynShadowSlot[kMaxDynLights];\n"
    "  vec4 uDynGroup[kDynGroups];\n"
    "  int uDynCount;\n"
    "};\n"
    "// The original's own arithmetic: art times the level's ambient plus the lights that reach the pixel (LightSum in\n"
    "// gl_renderer.cpp), in the colours the art is drawn in. On top of it, what the top-down view has not got: the sun\n"
    "// shapes that light and a specular lobe for paint, glass, chrome and water.\n"
    "//\n"
    "// The shape is measured against a flat, sunlit surface, not against the sun's own incidence: 1.0 there, so the\n"
    "// 3D view draws a road or a roof exactly as bright as the top-down view draws the same tile at any hour (with the\n"
    "// sun at 0.1 the old ndl put the whole level at half the top-down brightness). A face turned from the sun and a\n"
    "// shadow both fall to uShadeLo; a wall facing a low sun goes a little above 1.\n"
    "vec3 Shade(vec3 art, vec3 normal, vec3 world, vec3 specular, float shininess, float ao)\n"
    "{\n"
    "  vec3 n = normalize(normal);\n"
    // Facing the eye, not gl_FrontFacing: the world's triangles carry a winding-derived normal whose sign is whatever
    // the block capture produced (world3d.cpp), and this camera's basis is mirrored on purpose (right = up x fwd, see
    // BuildCamera), so gl_FrontFacing says the opposite of "towards the camera" in the 3D view — it turned every
    // normal away from the eye, which made ndl 0 on every surface and the whole level uShadeLo dark (measured: the
    // 3D view drew 0.45 of the top-down brightness, at any hour, with no sun on any face).
    "  if (dot(n, uEye - world) < 0.0) { n = -n; }\n"
    // The level's ambient as a surface sees it (SceneAmbient in the shared core): roofs take the sky's light, walls
    // a little less, the undersides the bounce off the street.
    "  vec3 light = SceneAmbient(n);\n"
    "  // The moving lights, with the very falloff, ceiling and beam the top-down renderer gives them (LightSum in\n"
    "  // gl_renderer.cpp): the same numbers, so a lamp lights a street the same way in both views.\n"
    "  vec3 spots = vec3(0.0);\n"
    // The lights' own specular lobe (wet road under a street lamp, chrome and paint at night): a Blinn-Phong
    // half vector per light against the view, tinted after the loop by the material's own specular map, so a
    // matte tile stays matte and a lamp only glints where the art says the surface is shiny.
    "  vec3 viewDir = normalize(uEye - world);\n"
    "  vec3 lampSpec = vec3(0.0);\n"
    "  float shadowTexelOn = uLampShadowTexel > 0.0 ? 1.0 : 0.0;\n"
    "  int lightCount = uDynCount < kMaxDynLights ? uDynCount : kMaxDynLights;\n"
    "  int groupCount = (lightCount + kDynLightGroup - 1) / kDynLightGroup;\n"
    "  for (int g = 0; g < groupCount; g++)\n"
    "  {\n"
    // The group's bounding sphere first: the set is sorted spatially (SetDynamicLights in pass3d.cpp), so most
    // groups are nowhere near the pixel and cost one dot product instead of sixteen light tests.
    "    vec4 groupBounds = uDynGroup[g];\n"
    "    vec3 toGroup = world - groupBounds.xyz;\n"
    "    if (dot(toGroup, toGroup) > groupBounds.w * groupBounds.w) { continue; }\n"
    "    int first = g * kDynLightGroup;\n"
    "    int last = first + kDynLightGroup < lightCount ? first + kDynLightGroup : lightCount;\n"
    "    for (int i = first; i < last; i++)\n"
    "    {\n"
    // The reach test, reading only the light's position and radius: a pixel is out of reach of most of the lights,
    // and fetching their colour, ceiling, beam and shadow slot (or calling the contribution with its sqrt and
    // ceiling test) only to get a zero back was the per-pixel cost of every night frame.
    "      vec4 posRange = uDynPosRange[i];\n"
    "      vec3 toLamp = posRange.xyz - world;\n"
    "      float r = max(posRange.w, 1e-6);\n"
    "      float len2 = dot(toLamp, toLamp);\n"
    "      if (len2 > r * r) { continue; }\n"
    // The lamp itself is SceneLightContribution in the shared core — the same function the top-down scene shader
    // calls, so a street lamp lights the street identically in both views.
    "      vec4 colourCeil = uDynColourCeil[i];\n"
    "      vec4 beamDir = uDynDir[i];\n"
    "      float haze = 0.0;\n"
    "      vec3 lamp = SceneLightContribution(world, posRange.xyz, posRange.w, colourCeil.rgb, colourCeil.w, beamDir,\n"
    "                                         0.0, haze);\n"
    // Every light that has a slot this frame (up to kLampShadowSlots nearby lamps) shadows its own pool: a body standing in one
    // keeps its own shadow, and the next lamp down the street does not wait to be the chosen one. The slot is
    // already resolved per light index by UploadLight, so there is no loop over the slot table here.
    "      if (shadowTexelOn > 0.5)\n"
    "      {\n"
    "        int shadowSlot = uDynShadowSlot[i];\n"
    "        if (shadowSlot >= 0) { lamp *= ShadowLampSlot(world, n, shadowSlot); }\n"
    "      }\n"
    "      if (beamDir.w > 0.0) { spots += lamp; }\n"
    "      else { light += lamp; }\n"
    "      if (lamp.r + lamp.g + lamp.b > 0.002)\n"
    "      {\n"
    "        if (len2 > 1e-4)\n"
    "        {\n"
    "          vec3 hv = normalize(toLamp * inversesqrt(len2) + viewDir);\n"
    "          lampSpec += lamp * pow(max(dot(n, hv), 0.0), shininess);\n"
    "        }\n"
    "      }\n"
    "    }\n"
    "  }\n"
    "  // The beams together add no more than this (kSpotCap in gbh_api.cpp): a row of cars must not light a junction.\n"
    "  light += min(spots, vec3(0.6));\n"
    // The sun's shape on this surface, and the shadow that goes with it (SceneSunTerm in the shared core): 1.0 on a
    // flat lit face, uShadeLo in shadow, 1.0 everywhere in the classic mode.
    "  float ndl = 0.0;\n"
    "  float shadow = 1.0;\n"
    "  float shape = SceneSunTerm(n, world, ndl, shadow);\n"
    "  vec3 colour = art * light * uSunColour * shape;\n"
    "  // The sun's specular (SceneSpecular in the shared core): enough for paint, glass and water.\n"
    "  colour += SceneSpecular(n, world, viewDir, specular, shininess, ndl, shadow) * 0.5;\n"
    // The lamps' specular: each light's own lobe, tinted by the surface's specular map. A lamp two cells away
    // gives a glint on wet tarmac and on chrome that the flat diffuse sum never shows; a matte tile's
    // specular is near zero, so the street stays as the original paints it.
    "  colour += specular * lampSpec * (shininess + 8.0) / 25.0 * 0.5;\n"
    "  return colour;\n"
    "}\n"
    "\n"
    "vec3 FogAndFade(vec3 colour, vec3 world)\n"
    "{\n"
    "  return SceneFog(colour, world);\n"
    "}\n";
} // namespace PortShader
