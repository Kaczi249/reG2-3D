#include "gl_funcs.hpp"

#include <string.h>

const char* GLFuncs::Load(Loader loader)
{
#define GTA2GL_LOAD(type, name)               \
    name = (type)loader(#name);               \
    if (!name)                                \
    {                                         \
        return #name;                         \
    }
    GTA2GL_FUNCS(GTA2GL_LOAD)
#undef GTA2GL_LOAD
    // reG2-3D (turn 884): the optional program-binary entry points — the shader cache uses them when the driver has
    // them and compiles from source when it does not.
    glGetProgramBinary = (PFNGLGETPROGRAMBINARYPROC)loader("glGetProgramBinary");
    glProgramBinary = (PFNGLPROGRAMBINARYPROC)loader("glProgramBinary");
    glProgramParameteri = (PFNGLPROGRAMPARAMETERIPROC)loader("glProgramParameteri");
    glMapBufferRange = (PFNGLMAPBUFFERRANGEPROC)loader("glMapBufferRange");
    glUnmapBuffer = (PFNGLUNMAPBUFFERPROC)loader("glUnmapBuffer");
    glCompressedTexImage2D = (PFNGLCOMPRESSEDTEXIMAGE2DPROC)loader("glCompressedTexImage2D");
    // An ES loader may hand out a pointer for a name the driver does not have: the extension's own name decides there.
    glMultiDrawArrays = 0;
    glMultiDrawElements = 0;
    typedef const GLubyte*(APIENTRY * GetString)(GLenum);
    typedef const GLubyte*(APIENTRY * GetStringi)(GLenum, GLuint);
    typedef void(APIENTRY * GetIntegerv)(GLenum, GLint*);
    const GetString getString = (GetString)loader("glGetString");
    const GetStringi getStringi = (GetStringi)loader("glGetStringi");
    const GetIntegerv getIntegerv = (GetIntegerv)loader("glGetIntegerv");
    const char* version = getString ? (const char*)getString(GL_VERSION) : 0;
    const char* suffix = version && !strstr(version, "OpenGL ES") ? "" : 0;
    GLint extensions = 0;
    if (!suffix && getStringi && getIntegerv)
    {
        getIntegerv(GL_NUM_EXTENSIONS, &extensions);
    }
    for (GLint i = 0; i < extensions && !suffix; i++)
    {
        const char* name = (const char*)getStringi(GL_EXTENSIONS, (GLuint)i);
        suffix = name && !strcmp(name, "GL_EXT_multi_draw_arrays") ? "EXT" : 0;
    }
    if (suffix)
    {
        glMultiDrawArrays = (PFNGLMULTIDRAWARRAYSPROC)loader(*suffix ? "glMultiDrawArraysEXT" : "glMultiDrawArrays");
        glMultiDrawElements = (PFNGLMULTIDRAWELEMENTSPROC)loader(*suffix ? "glMultiDrawElementsEXT" : "glMultiDrawElements");
    }
    return 0;
}
