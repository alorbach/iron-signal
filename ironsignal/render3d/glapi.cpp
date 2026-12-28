// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
#include "glapi.h"

#if !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
#include <SDL.h>

#define IRONSIGNAL_GL_DEFINE(R, NAME, ARGS) R(GL_APIENTRY* isgl##NAME) ARGS = nullptr;
IRONSIGNAL_GL_LIST(IRONSIGNAL_GL_DEFINE)

bool Load_GL()
{
    bool complete = true;
#define IRONSIGNAL_GL_FETCH(R, NAME, ARGS)                                                                            \
    isgl##NAME = (R(GL_APIENTRY*) ARGS)SDL_GL_GetProcAddress("gl" #NAME);                                              \
    complete = complete && isgl##NAME != nullptr;
    IRONSIGNAL_GL_LIST(IRONSIGNAL_GL_FETCH)
    return complete;
}
#endif
