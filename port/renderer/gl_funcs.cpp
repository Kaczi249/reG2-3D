#include "gl_funcs.hpp"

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
    return 0;
}
