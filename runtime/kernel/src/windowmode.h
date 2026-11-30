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
// The picture keeps its aspect and is centered. Returns false if the picture fills the window.
inline bool lt_GetLetterbox(int winW, int winH, int bufW, int bufH, LTLetterbox* pBox)
{
	if (winW <= 0 || winH <= 0 || bufW <= 0 || bufH <= 0 || (winW == bufW && winH == bufH))
		return false;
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

// True for Alt+Enter, or Command+Enter: the key that switches the window mode. The game input does not get it.
inline bool lt_IsWindowModeKey(const SDL_Event& e)
{
	return (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) &&
		(e.key.keysym.sym == SDLK_RETURN || e.key.keysym.sym == SDLK_KP_ENTER) && (e.key.keysym.mod & (KMOD_ALT | KMOD_GUI));
}

#endif
