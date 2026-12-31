#include "device_bench.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

namespace PortDeviceBench
{
void (*gStartHook)(const GLFuncs& gl) = nullptr;

namespace
{
const int kSize = 1024;       // the target's side
const int kNoise = 256;       // the texture's side
const Uint64 kFillNs = 180000000ull;  // the fill test runs at least this long...
const int kFillMaxBatches = 96;       // ...and at most this many batches of kFillQuads
const int kFillQuads = 2;
const int kDrawCalls = 2000;          // a batch of the draw call test
const Uint64 kDrawsNs = 120000000ull;
const int kDrawsMaxBatches = 40;

// A triangle over the whole target, from the vertex number: no buffer to fill.
const char* const kVS = R"(
out vec2 vUv;
uniform vec4 uRect;
void main()
{
    vec2 corner = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    vUv = corner;
    gl_Position = vec4(uRect.xy + corner * uRect.zw, 0.0, 1.0);
}
)";

// What a pixel of the 3D view costs, in kind: a normal and a colour from textures, a loop over 16 lights with a
// distance falloff each, and one read that depends on the result. Added to the target (blending), so a tile renderer
// that drops hidden pixels still shades every one of them.
const char* const kFillFS = R"(
uniform sampler2D uTex;
uniform vec4 uSeed;
in vec2 vUv;
out vec4 oColor;
void main()
{
    vec3 n = normalize(texture(uTex, vUv * 4.0).xyz * 2.0 - 1.0 + vec3(0.0, 0.0, 1.5));
    vec3 albedo = texture(uTex, vUv * 7.0 + uSeed.xy).rgb;
    vec3 p = vec3(vUv * 32.0, 0.0);
    vec3 sum = albedo * 0.1;
    for (int i = 0; i < 16; i++)
    {
        float fi = float(i);
        vec3 lp = vec3(16.0 + 12.0 * sin(fi * 1.7 + uSeed.z), 16.0 + 12.0 * cos(fi * 2.3 + uSeed.w), 2.0);
        vec3 d = lp - p;
        float r2 = dot(d, d);
        vec3 l = d * inversesqrt(r2);
        sum += albedo * max(dot(n, l), 0.0) / (1.0 + 0.3 * r2);
    }
    sum += texture(uTex, vUv * 2.0 + sum.xy * 0.01).rgb * 0.05;
    oColor = vec4(sum * 0.004, 1.0);
}
)";

const char* const kDrawFS = R"(
uniform vec4 uSeed;
in vec2 vUv;
out vec4 oColor;
void main()
{
    oColor = vec4(uSeed.rgb * 0.01 + vUv.xyx * 0.001, 1.0);
}
)";

GLuint Compile(const GLFuncs& gl, GLenum kind, const std::string& source)
{
    const GLuint shader = gl.glCreateShader(kind);
    const char* pText = source.c_str();
    gl.glShaderSource(shader, 1, &pText, nullptr);
    gl.glCompileShader(shader);
    GLint ok = 0;
    gl.glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok)
    {
        char log[512] = "";
        gl.glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        fprintf(stderr, "[tier] benchmark shader: %s\n", log);
        gl.glDeleteShader(shader);
        return 0;
    }
    return shader;
}

GLuint Link(const GLFuncs& gl, bool es, const char* pFragment)
{
    // The headers the port's own programs get (PortShader::VersionHeader); spelled out here because that file reads
    // the shader profile, which is not chosen yet when this runs.
    const std::string header = es ? "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\n"
                                  : "#version 330 core\n";
    const GLuint vs = Compile(gl, GL_VERTEX_SHADER, header + kVS);
    const GLuint fs = vs ? Compile(gl, GL_FRAGMENT_SHADER, header + pFragment) : 0;
    if (!fs)
    {
        if (vs)
        {
            gl.glDeleteShader(vs);
        }
        return 0;
    }
    const GLuint program = gl.glCreateProgram();
    gl.glAttachShader(program, vs);
    gl.glAttachShader(program, fs);
    gl.glLinkProgram(program);
    gl.glDeleteShader(vs);
    gl.glDeleteShader(fs);
    GLint ok = 0;
    gl.glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok)
    {
        char log[512] = "";
        gl.glGetProgramInfoLog(program, sizeof(log), nullptr, log);
        fprintf(stderr, "[tier] benchmark program: %s\n", log);
        gl.glDeleteProgram(program);
        return 0;
    }
    return program;
}

// Everything drawn so far is on the target when this returns: one pixel read back.
void Finish(const GLFuncs& gl)
{
    unsigned char pixel[4];
    gl.glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
}
} // namespace

namespace
{
// The time a test took, without what another program's work on the GPU added to it: where the quickest batch is more than
// three times quicker than the average one, the rest were waiting in line, and the quickest speaks for them all. (Turn
// 1151: an RX 9070 XT came out LOW because something else was drawing while the game started.)
double Undisturbed(double seconds, int batches, double quickest)
{
    return batches > 1 && quickest * 3.0 * batches < seconds ? quickest * batches : seconds;
}
} // namespace

Result Run(const GLFuncs& gl)
{
    Result result = {};
    const char* pGpu = reinterpret_cast<const char*>(gl.glGetString(GL_RENDERER));
    snprintf(result.mGpu, sizeof(result.mGpu), "%s", pGpu ? pGpu : "?");
    const char* pVersion = reinterpret_cast<const char*>(gl.glGetString(GL_VERSION));
    const bool es = pVersion && strncmp(pVersion, "OpenGL ES", 9) == 0;

    GLint viewport[4] = {0, 0, 0, 0};
    gl.glGetIntegerv(GL_VIEWPORT, viewport);

    const GLuint fill = Link(gl, es, kFillFS);
    const GLuint draws = fill ? Link(gl, es, kDrawFS) : 0;
    GLuint target = 0, noise = 0, fbo = 0, vao = 0;
    gl.glGenTextures(1, &target);
    gl.glBindTexture(GL_TEXTURE_2D, target);
    gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kSize, kSize, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    {
        std::vector<unsigned char> pixels(static_cast<size_t>(kNoise) * kNoise * 4);
        unsigned state = 0x2545F491u;
        for (unsigned char& value : pixels)
        {
            state = state * 1664525u + 1013904223u;
            value = static_cast<unsigned char>(state >> 24);
        }
        gl.glGenTextures(1, &noise);
        gl.glBindTexture(GL_TEXTURE_2D, noise);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kNoise, kNoise, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        gl.glGenerateMipmap(GL_TEXTURE_2D);
    }
    gl.glGenFramebuffers(1, &fbo);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target, 0);
    const bool complete = gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    gl.glGenVertexArrays(1, &vao);

    if (fill && draws && complete)
    {
        gl.glBindVertexArray(vao);
        gl.glViewport(0, 0, kSize, kSize);
        gl.glDisable(GL_DEPTH_TEST);
        gl.glDisable(GL_CULL_FACE);
        gl.glDisable(GL_SCISSOR_TEST);
        gl.glEnable(GL_BLEND);
        gl.glBlendFunc(GL_ONE, GL_ONE);
        gl.glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        gl.glClear(GL_COLOR_BUFFER_BIT);
        gl.glActiveTexture(GL_TEXTURE0);
        gl.glBindTexture(GL_TEXTURE_2D, noise);

        // The fill test. The first quad is not timed: the driver finishes the program with it.
        gl.glUseProgram(fill);
        gl.glUniform1i(gl.glGetUniformLocation(fill, "uTex"), 0);
        gl.glUniform4f(gl.glGetUniformLocation(fill, "uRect"), -1.0f, -1.0f, 2.0f, 2.0f);
        const GLint fillSeed = gl.glGetUniformLocation(fill, "uSeed");
        gl.glUniform4f(fillSeed, 0.1f, 0.2f, 0.3f, 0.4f);
        gl.glDrawArrays(GL_TRIANGLES, 0, 3);
        Finish(gl);
        {
            const Uint64 start = SDL_GetTicksNS();
            Uint64 now = start;
            int batches = 0;
            double quickest = 1e9;
            while (batches < kFillMaxBatches && now - start < kFillNs)
            {
                for (int i = 0; i < kFillQuads; i++)
                {
                    const float s = static_cast<float>(batches * kFillQuads + i);
                    gl.glUniform4f(fillSeed, 0.013f * s, 0.029f * s, 0.7f * s, 1.3f * s);
                    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
                }
                Finish(gl);
                batches++;
                const Uint64 last = now;
                now = SDL_GetTicksNS();
                quickest = std::min(quickest, static_cast<double>(now - last) * 1e-9);
            }
            const double seconds = static_cast<double>(now - start) * 1e-9;
            const double own = Undisturbed(seconds, batches, quickest);
            result.mFillMs = static_cast<float>(seconds * 1000.0);
            result.mFill = own > 0.0
                ? static_cast<float>(static_cast<double>(batches) * kFillQuads * kSize * kSize / own * 1e-6)
                : 0.0f;
        }

        // The draw call test: small triangles, each with its own place and colour, as the models' meshes are drawn.
        gl.glUseProgram(draws);
        const GLint rect = gl.glGetUniformLocation(draws, "uRect");
        const GLint seed = gl.glGetUniformLocation(draws, "uSeed");
        gl.glUniform4f(rect, 0.0f, 0.0f, 0.01f, 0.01f);
        gl.glDrawArrays(GL_TRIANGLES, 0, 3);
        Finish(gl);
        {
            const Uint64 start = SDL_GetTicksNS();
            Uint64 now = start;
            int batches = 0;
            double quickest = 1e9;
            while (batches < kDrawsMaxBatches && now - start < kDrawsNs)
            {
                for (int i = 0; i < kDrawCalls; i++)
                {
                    const float x = static_cast<float>(i % 64) / 32.0f - 1.0f;
                    const float y = static_cast<float>((i / 64) % 64) / 32.0f - 1.0f;
                    gl.glUniform4f(rect, x, y, 0.02f, 0.02f);
                    gl.glUniform4f(seed, x, y, 0.5f, 1.0f);
                    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
                }
                Finish(gl);
                batches++;
                const Uint64 last = now;
                now = SDL_GetTicksNS();
                quickest = std::min(quickest, static_cast<double>(now - last) * 1e-9);
            }
            const double seconds = static_cast<double>(now - start) * 1e-9;
            result.mDrawsMs = static_cast<float>(seconds * 1000.0);
            const double own = Undisturbed(seconds, batches, quickest);
            result.mDraws = own > 0.0 ? static_cast<float>(static_cast<double>(batches) * kDrawCalls / own * 1e-3) : 0.0f;
        }
        result.mOk = result.mFill > 0.0f && result.mDraws > 0.0f;
    }

    gl.glDisable(GL_BLEND);
    gl.glBlendFunc(GL_ONE, GL_ZERO);
    gl.glUseProgram(0);
    gl.glBindVertexArray(0);
    gl.glBindTexture(GL_TEXTURE_2D, 0);
    gl.glBindFramebuffer(GL_FRAMEBUFFER, 0);
    gl.glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    gl.glDeleteVertexArrays(1, &vao);
    gl.glDeleteFramebuffers(1, &fbo);
    gl.glDeleteTextures(1, &noise);
    gl.glDeleteTextures(1, &target);
    if (fill)
    {
        gl.glDeleteProgram(fill);
    }
    if (draws)
    {
        gl.glDeleteProgram(draws);
    }
    // The driver's error flag as a new context has it: an error of the test's is not the renderer's.
    while (gl.glGetError() != GL_NO_ERROR)
    {
    }
    return result;
}
} // namespace PortDeviceBench
