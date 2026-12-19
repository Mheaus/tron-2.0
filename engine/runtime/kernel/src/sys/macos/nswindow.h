#ifndef __LT_NSWINDOW_H__
#define __LT_NSWINDOW_H__

#include <SDL.h>

// Calls to the NSWindow of an SDL window. Each call returns false if the window has no Cocoa window.

struct LTNSWindowState
{
	unsigned long collectionBehavior;
	unsigned long styleMask;
	bool bInFullscreenSpace;
	bool bZoomButtonEnabled;
};

bool ltns_GetWindowState(SDL_Window* pWindow, LTNSWindowState* pState);

// Adds NSWindowCollectionBehaviorFullScreenPrimary. With it, the green button puts the window in a fullscreen Space.
bool ltns_EnableFullscreenButton(SDL_Window* pWindow);

#endif
