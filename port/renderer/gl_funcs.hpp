// OpenGL 3.3 core entry points, all loaded at runtime through a platform supplied loader.
#pragma once

#define GL_GLEXT_PROTOTYPES 0
#include <GL/glcorearb.h>

#define GTA2GL_FUNCS(X)                                                    \
    X(PFNGLGETERRORPROC, glGetError)                                       \
    X(PFNGLGETSTRINGPROC, glGetString)                                     \
    X(PFNGLGETSTRINGIPROC, glGetStringi)                                   \
    X(PFNGLGETINTEGERVPROC, glGetIntegerv)                                 \
    X(PFNGLENABLEPROC, glEnable)                                           \
    X(PFNGLDISABLEPROC, glDisable)                                         \
    X(PFNGLBLENDFUNCPROC, glBlendFunc)                                     \
    X(PFNGLBLENDFUNCSEPARATEPROC, glBlendFuncSeparate)                     \
    X(PFNGLBLENDEQUATIONPROC, glBlendEquation)                             \
    X(PFNGLVIEWPORTPROC, glViewport)                                       \
    X(PFNGLSCISSORPROC, glScissor)                                         \
    X(PFNGLCLEARCOLORPROC, glClearColor)                                   \
    X(PFNGLCLEARPROC, glClear)                                             \
    X(PFNGLPIXELSTOREIPROC, glPixelStorei)                                 \
    X(PFNGLREADPIXELSPROC, glReadPixels)                                   \
    X(PFNGLREADBUFFERPROC, glReadBuffer)                                   \
    X(PFNGLGENTEXTURESPROC, glGenTextures)                                 \
    X(PFNGLDELETETEXTURESPROC, glDeleteTextures)                           \
    X(PFNGLBINDTEXTUREPROC, glBindTexture)                                 \
    X(PFNGLTEXIMAGE2DPROC, glTexImage2D)                                   \
    X(PFNGLTEXSUBIMAGE2DPROC, glTexSubImage2D)                             \
    X(PFNGLTEXIMAGE3DPROC, glTexImage3D)                                   \
    X(PFNGLTEXSUBIMAGE3DPROC, glTexSubImage3D)                             \
    X(PFNGLTEXPARAMETERIPROC, glTexParameteri)                             \
    X(PFNGLACTIVETEXTUREPROC, glActiveTexture)                             \
    X(PFNGLDRAWARRAYSPROC, glDrawArrays)                                   \
    X(PFNGLGENBUFFERSPROC, glGenBuffers)                                   \
    X(PFNGLDELETEBUFFERSPROC, glDeleteBuffers)                             \
    X(PFNGLBINDBUFFERPROC, glBindBuffer)                                   \
    X(PFNGLBUFFERDATAPROC, glBufferData)                                   \
    X(PFNGLBUFFERSUBDATAPROC, glBufferSubData)                             \
    X(PFNGLGENVERTEXARRAYSPROC, glGenVertexArrays)                         \
    X(PFNGLDELETEVERTEXARRAYSPROC, glDeleteVertexArrays)                   \
    X(PFNGLBINDVERTEXARRAYPROC, glBindVertexArray)                         \
    X(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray)         \
    X(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer)                 \
    X(PFNGLVERTEXATTRIBIPOINTERPROC, glVertexAttribIPointer)               \
    X(PFNGLCREATESHADERPROC, glCreateShader)                               \
    X(PFNGLDELETESHADERPROC, glDeleteShader)                               \
    X(PFNGLSHADERSOURCEPROC, glShaderSource)                               \
    X(PFNGLCOMPILESHADERPROC, glCompileShader)                             \
    X(PFNGLGETSHADERIVPROC, glGetShaderiv)                                 \
    X(PFNGLGETSHADERINFOLOGPROC, glGetShaderInfoLog)                       \
    X(PFNGLCREATEPROGRAMPROC, glCreateProgram)                             \
    X(PFNGLDELETEPROGRAMPROC, glDeleteProgram)                             \
    X(PFNGLATTACHSHADERPROC, glAttachShader)                               \
    X(PFNGLBINDATTRIBLOCATIONPROC, glBindAttribLocation)                   \
    X(PFNGLLINKPROGRAMPROC, glLinkProgram)                                 \
    X(PFNGLGETPROGRAMIVPROC, glGetProgramiv)                               \
    X(PFNGLGETPROGRAMINFOLOGPROC, glGetProgramInfoLog)                     \
    X(PFNGLUSEPROGRAMPROC, glUseProgram)                                   \
    X(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation)                   \
    X(PFNGLUNIFORM1IPROC, glUniform1i)                                     \
    X(PFNGLUNIFORM1FPROC, glUniform1f)                                     \
    X(PFNGLUNIFORM2FPROC, glUniform2f)                                     \
    X(PFNGLUNIFORM3FPROC, glUniform3f)                                     \
    X(PFNGLUNIFORM4FPROC, glUniform4f)                                     \
    X(PFNGLGENFRAMEBUFFERSPROC, glGenFramebuffers)                         \
    X(PFNGLDELETEFRAMEBUFFERSPROC, glDeleteFramebuffers)                   \
    X(PFNGLBINDFRAMEBUFFERPROC, glBindFramebuffer)                         \
    X(PFNGLFRAMEBUFFERTEXTURE2DPROC, glFramebufferTexture2D)               \
    X(PFNGLFRAMEBUFFERTEXTURELAYERPROC, glFramebufferTextureLayer)         \
    X(PFNGLCHECKFRAMEBUFFERSTATUSPROC, glCheckFramebufferStatus)           \
    X(PFNGLGENSAMPLERSPROC, glGenSamplers)                                 \
    X(PFNGLDELETESAMPLERSPROC, glDeleteSamplers)                           \
    X(PFNGLBINDSAMPLERPROC, glBindSampler)                                 \
    X(PFNGLSAMPLERPARAMETERIPROC, glSamplerParameteri)                     \
    X(PFNGLSAMPLERPARAMETERFPROC, glSamplerParameterf)                     \
    X(PFNGLGENRENDERBUFFERSPROC, glGenRenderbuffers)                       \
    X(PFNGLDELETERENDERBUFFERSPROC, glDeleteRenderbuffers)                 \
    X(PFNGLBINDRENDERBUFFERPROC, glBindRenderbuffer)                       \
    X(PFNGLRENDERBUFFERSTORAGEMULTISAMPLEPROC, glRenderbufferStorageMultisample) \
    X(PFNGLFRAMEBUFFERRENDERBUFFERPROC, glFramebufferRenderbuffer)         \
    X(PFNGLBLITFRAMEBUFFERPROC, glBlitFramebuffer)                         \
    X(PFNGLDRAWBUFFERSPROC, glDrawBuffers)                                 \
    X(PFNGLCLEARBUFFERFVPROC, glClearBufferfv)                             \
    X(PFNGLBINDBUFFERBASEPROC, glBindBufferBase)                           \
    X(PFNGLGETUNIFORMBLOCKINDEXPROC, glGetUniformBlockIndex)               \
    X(PFNGLUNIFORMBLOCKBINDINGPROC, glUniformBlockBinding)               \
    X(PFNGLFENCESYNCPROC, glFenceSync)                                     \
    X(PFNGLCLIENTWAITSYNCPROC, glClientWaitSync)                           \
    X(PFNGLDELETESYNCPROC, glDeleteSync)                                   \
    /* reG2-3D: the entry points the 3D pass adds on top of upstream's list — depth/cull state, element draws, \
       mipmaps and the matrix uniform. Appended at the end so the list stays one hunk (docs-3d/UPSTREAM-3D.md). */ \
    X(PFNGLDEPTHMASKPROC, glDepthMask)                                     \
    X(PFNGLCOLORMASKPROC, glColorMask)                                     \
    X(PFNGLDEPTHFUNCPROC, glDepthFunc)                                     \
    X(PFNGLCULLFACEPROC, glCullFace)                                       \
    X(PFNGLTEXPARAMETERFPROC, glTexParameterf)                             \
    X(PFNGLGENERATEMIPMAPPROC, glGenerateMipmap)                           \
    X(PFNGLDRAWELEMENTSPROC, glDrawElements)                               \
    X(PFNGLDISABLEVERTEXATTRIBARRAYPROC, glDisableVertexAttribArray)       \
    X(PFNGLUNIFORM4FVPROC, glUniform4fv)                                   \
    X(PFNGLUNIFORMMATRIX4FVPROC, glUniformMatrix4fv)                       \
    X(PFNGLPOLYGONOFFSETPROC, glPolygonOffset)                             \
    /* reG2-3D: the Vulkan V2 model pass reads the model program's uniforms back at each draw (vk_models.cpp). */ \
    X(PFNGLGETUNIFORMFVPROC, glGetUniformfv)

struct GLFuncs
{
#define GTA2GL_DECLARE(type, name) type name;
    GTA2GL_FUNCS(GTA2GL_DECLARE)
#undef GTA2GL_DECLARE

    typedef void* (*Loader)(const char* name);
    // Returns the name of the first missing function, or NULL when all were found.
    const char* Load(Loader loader);

    // reG2-3D (turn 884): the shader program-binary cache's entry points. glGetProgramBinary is core in GLES 3.0 and
    // desktop GL 4.1 and an extension (GL_ARB_get_program_binary) on a 3.3 context, so they are not part of the
    // mandatory list: Load() looks them up on their own and leaves them null when the driver has no such function.
    PFNGLGETPROGRAMBINARYPROC glGetProgramBinary;
    PFNGLPROGRAMBINARYPROC glProgramBinary;
    PFNGLPROGRAMPARAMETERIPROC glProgramParameteri;
    // reG2-3D: reading back through a buffer (GLRenderer::AoVolumeRead); null where there is no mapping (WebGL).
    PFNGLMAPBUFFERRANGEPROC glMapBufferRange;
    PFNGLUNMAPBUFFERPROC glUnmapBuffer;
    // reG2-3D (turn 1215): many ranges in one call. Core in desktop GL, GL_EXT_multi_draw_arrays on a phone; null without it.
    PFNGLMULTIDRAWARRAYSPROC glMultiDrawArrays;
    PFNGLMULTIDRAWELEMENTSPROC glMultiDrawElements;
    // reG2-3D (turn 1218): the map's tiles in compressed blocks; called only where the driver names the format.
    PFNGLCOMPRESSEDTEXIMAGE2DPROC glCompressedTexImage2D;
};
