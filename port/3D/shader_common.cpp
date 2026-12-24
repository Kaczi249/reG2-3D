#include "shader_common.hpp"

#include "reg2_shaders_text.hpp"

#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace PortShader
{
namespace
{
// Turn 694: the Android low profile's shaders (REG2_LOW in shader/*.glsl) drop the sun shadow taps, the tile
// relief/parallax, the ambient occlusion lookups, the water wave layers, the lamp specular and the model shader's
// procedural detail — the fragment work that keeps a phone at a frame a second. A desktop compiles the full shaders
// unless REG2_3D_LOW=1 asks for the same cut, for an A/B measurement.
bool LowProfile()
{
    static const bool sLow = [] {
        if (const char* pSwitch = getenv("REG2_3D_LOW"))
        {
            if (*pSwitch)
            {
                return atoi(pSwitch) != 0;
            }
        }
#if defined(__ANDROID__)
        return true;
#else
        return false;
#endif
    }();
    return sLow;
}

// The GLSL version header the context needs: the port asks for GLES 3.2 on a GLES driver and for 3.3 core elsewhere.
// The int precision is spelled out on the GLES side as well: the fragment stage's default int precision is mediump
// (16 bits), and the lighting indexes its arrays and bit-tests its group counters with ints. Desktop drivers default
// to highp, phones do not, and a 16-bit index into a 256-light table is how a light loop reads the wrong light.
std::string VersionHeader(bool es)
{
    // sampler3D too: the 3D view's ambient occlusion (SceneOcclusion in lighting.glsl) samples the top-down view's
    // baked AO volumes, and GLSL ES has no default precision for a 3D sampler.
    std::string header = es ? "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\n"
                              "precision highp sampler3D;\n"
                            : "#version 330 core\n";
    if (LowProfile())
    {
        header += "#define REG2_LOW 1\n";
    }
    // Turn 767: the GL 3D programs compile the Vulkan lighting extras (ambient GI hemisphere, the lamps' bounce and
    // shadow fill, the sun's bounce, the soft graded shadows, the highlight shoulder) behind the runtime weight
    // `uVkLook` (REG2_3D_GLVK, default 1; 0 = the OpenGL look of turns 293/363/371). A program that does not upload
    // the uniform sees 0 and keeps the old picture; the top-down scene shader has its own header and never sees the
    // define at all.
    header += "#define REG2_GL_VKLOOK 1\n";
    return header;
}

GLuint Compile(const GLFuncs& gl, GLenum type, const char* body, bool es, const char* tag)
{
    const std::string header = VersionHeader(es);
    const char* pHeader = header.c_str();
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
const char* kCameraGlsl = PortShaderText::kCamera;

// The sun's side: the basis the depth pass renders from and the fragment stage samples with. An orthographic box
// around the character, `uLightExtent` cells to each side, `uLightDepth` from the near to the far plane along the sun.
const char* kLightGlsl = PortShaderText::kLight;

// The lighting, in the top-down view's own arithmetic: the art as it is, times the level's ambient, times the lights
// that reach the pixel. Nothing is decoded, tonemapped or graded — the palette of the tiles is the palette the
// original draws with. The 3D view adds only what the top-down view has not got: a sun (or moon) direction and its
// shadows, which modulate that light instead of replacing it.
const char* kLightingGlsl = PortShaderText::kLighting;
} // namespace PortShader
