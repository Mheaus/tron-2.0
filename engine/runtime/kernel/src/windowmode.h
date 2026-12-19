#ifndef __WINDOWMODE_H__
#define __WINDOWMODE_H__

#include <SDL.h>

// The console variables Windowed (retail name, 1 = window) and BorderlessFullscreen
// (1 = fullscreen on the desktop resolution, 0 = fullscreen with a display mode change).
extern int32 g_CV_Windowed;
extern int32 g_CV_BorderlessFullscreen;

// Gives the game window the mode of the console variables. If the fullscreen fails, the window stays a window,
// and lt_RetryWindowMode tries again.
void lt_ApplyWindowMode(SDL_Window* pWindow);

struct LTLetterbox
{
	int x, y, w, h;
};

// Gives the part of the window, in window points, that shows a picture of bufW x bufH.
// Returns false if the picture fills the window at its own size.
// With the GL shim, the picture is scaled with its aspect and centered.
// dxvk-native 1.9.2 does not scale: it centers the picture at its own size. It also crops the picture
// if Present gets a destination rect, so the dxvk build sends none.
inline bool lt_GetLetterbox(int winW, int winH, int bufW, int bufH, LTLetterbox* pBox)
{
	if (winW <= 0 || winH <= 0 || bufW <= 0 || bufH <= 0 || (winW == bufW && winH == bufH))
		return false;
#ifndef LT_D3D9_GLES
	pBox->w = bufW;
	pBox->h = bufH;
	pBox->x = (winW - bufW) / 2;
	pBox->y = (winH - bufH) / 2;
	return true;
#endif
	// Compare winW/winH with bufW/bufH without a division.
	if ((long long)winW * bufH > (long long)winH * bufW)
	{
		pBox->h = winH;
		pBox->w = (int)((long long)winH * bufW / bufH);
	}
	else
	{
		pBox->w = winW;
		pBox->h = (int)((long long)winW * bufH / bufW);
	}
	pBox->x = (winW - pBox->w) / 2;
	pBox->y = (winH - pBox->h) / 2;
	return true;
}

// After a refused fullscreen change, tries the change again every 30 frames, for 120 frames. Call it once per frame.
void lt_RetryWindowMode(SDL_Window* pWindow);

// Same, for the game window and its render mode.
bool lt_GetWindowLetterbox(SDL_Window* pWindow, int bufW, int bufH, LTLetterbox* pBox);

enum LTSpaceSync
{
	LT_SPACE_SYNC_NONE,
	LT_SPACE_SYNC_ENTER,	// macOS put the window in a fullscreen Space. SDL must record FULLSCREEN_DESKTOP, and Windowed becomes 0.
	LT_SPACE_SYNC_LEAVE,	// macOS took the window out of its Space. SDL must record a window, and Windowed becomes 1.
};

// Compares the fullscreen Space of the NSWindow with the fullscreen flags of SDL.
// SDL_WINDOW_FULLSCREEN (a display mode change) never uses a Space, so it is not a difference.
inline LTSpaceSync lt_GetSpaceSync(bool bInFullscreenSpace, Uint32 nWindowFlags)
{
	const Uint32 nFullscreen = nWindowFlags & SDL_WINDOW_FULLSCREEN_DESKTOP;
	if (bInFullscreenSpace && nFullscreen == 0)
		return LT_SPACE_SYNC_ENTER;
	if (!bInFullscreenSpace && nFullscreen == SDL_WINDOW_FULLSCREEN_DESKTOP)
		return LT_SPACE_SYNC_LEAVE;
	return LT_SPACE_SYNC_NONE;
}

// macOS: gives the window the fullscreen button, and makes SDL and Windowed follow the fullscreen Space
// that the button or the Window menu gives. Call it for each window event, before the game gets the event.
// Returns true if it changed Windowed. On other systems, does nothing.
bool lt_SyncWindowMode(SDL_Window* pWindow);

#ifdef __APPLE__
// Logs the collection behaviour, the style mask and the state of the fullscreen button.
void lt_LogWindowButton(SDL_Window* pWindow);
#endif

// True for Alt+Enter, or Command+Enter: the key that switches the window mode. The game input does not get it.
inline bool lt_IsWindowModeKey(const SDL_Event& e)
{
	return (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) &&
		(e.key.keysym.sym == SDLK_RETURN || e.key.keysym.sym == SDLK_KP_ENTER) && (e.key.keysym.mod & (KMOD_ALT | KMOD_GUI));
}

#endif
