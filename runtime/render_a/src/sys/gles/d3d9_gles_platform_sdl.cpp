#include "d3d9_gles_platform.h"

#include <SDL.h>

namespace d3dgl
{
namespace platform
{
bool NeedsWindow()
{
    return true;
}

void *CreateContext(void *pWindow)
{
    return SDL_GL_CreateContext((SDL_Window *)pWindow);
}

void DeleteContext(void *pWindow, void *pContext)
{
    SDL_GL_MakeCurrent((SDL_Window *)pWindow, nullptr);
    SDL_GL_DeleteContext((SDL_GLContext)pContext);
}

void MakeCurrent(void *pWindow, void *pContext)
{
    if (SDL_GL_GetCurrentContext() != pContext)
        SDL_GL_MakeCurrent((SDL_Window *)pWindow, (SDL_GLContext)pContext);
}

bool HasCurrentContext()
{
    return SDL_GL_GetCurrentContext() != nullptr;
}

void SetSwapInterval(int interval)
{
    SDL_GL_SetSwapInterval(interval);
}

void GetWindowSize(void *pWindow, int &w, int &h)
{
    SDL_GetWindowSize((SDL_Window *)pWindow, &w, &h);
}

void SetWindowSize(void *pWindow, int w, int h)
{
    SDL_SetWindowSize((SDL_Window *)pWindow, w, h);
}

void GetDrawableSize(void *pWindow, int &w, int &h)
{
    SDL_GL_GetDrawableSize((SDL_Window *)pWindow, &w, &h);
}

void Swap(void *pWindow)
{
    SDL_GL_SwapWindow((SDL_Window *)pWindow);
}

bool GetDesktopMode(int &w, int &h, int &refreshRate)
{
    SDL_DisplayMode mode;
    if (SDL_GetDesktopDisplayMode(0, &mode) != 0)
        return false;
    w = mode.w;
    h = mode.h;
    refreshRate = mode.refresh_rate;
    return true;
}
} // namespace platform
} // namespace d3dgl
