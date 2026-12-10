#include "gl.h"
#include <SDL3/SDL.h>

#define SH_GL_DEF(r, n, a) PFN_sh_gl##n sh_gl##n = nullptr;
SH_GL_FUNCS(SH_GL_DEF)
#undef SH_GL_DEF

bool shLoadGL() {
    bool ok = true;
#define SH_GL_LOAD(r, n, a) sh_gl##n = (PFN_sh_gl##n)SDL_GL_GetProcAddress("gl" #n); if (!sh_gl##n) { SDL_Log("GL: нет функции gl%s", #n); ok = false; }
    SH_GL_FUNCS(SH_GL_LOAD)
#undef SH_GL_LOAD
    return ok;
}
