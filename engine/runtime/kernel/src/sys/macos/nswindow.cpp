#include "nswindow.h"

#include <SDL_syswm.h>
#include <objc/message.h>
#include <objc/runtime.h>

namespace
{
const unsigned long kStyleMaskFullScreen = 1UL << 14;
const unsigned long kCollectionBehaviorFullScreenPrimary = 1UL << 7;
const unsigned long kZoomButton = 2;

id GetNSWindow(SDL_Window* pWindow)
{
	SDL_SysWMinfo info;
	SDL_VERSION(&info.version);
	if (!pWindow || !SDL_GetWindowWMInfo(pWindow, &info) || info.subsystem != SDL_SYSWM_COCOA)
		return nil;
	return (id)info.info.cocoa.window;
}

unsigned long GetValue(id object, const char* pSelector)
{
	return ((unsigned long (*)(id, SEL))objc_msgSend)(object, sel_registerName(pSelector));
}
}

bool ltns_GetWindowState(SDL_Window* pWindow, LTNSWindowState* pState)
{
	id nsWindow = GetNSWindow(pWindow);
	if (!nsWindow)
		return false;
	pState->collectionBehavior = GetValue(nsWindow, "collectionBehavior");
	pState->styleMask = GetValue(nsWindow, "styleMask");
	pState->bInFullscreenSpace = (pState->styleMask & kStyleMaskFullScreen) != 0;
	id zoomButton = ((id (*)(id, SEL, unsigned long))objc_msgSend)(nsWindow, sel_registerName("standardWindowButton:"), kZoomButton);
	pState->bZoomButtonEnabled = zoomButton && ((BOOL (*)(id, SEL))objc_msgSend)(zoomButton, sel_registerName("isEnabled"));
	return true;
}

bool ltns_EnableFullscreenButton(SDL_Window* pWindow)
{
	id nsWindow = GetNSWindow(pWindow);
	if (!nsWindow)
		return false;
	const unsigned long nBehavior = GetValue(nsWindow, "collectionBehavior");
	if (!(nBehavior & kCollectionBehaviorFullScreenPrimary))
		((void (*)(id, SEL, unsigned long))objc_msgSend)(nsWindow, sel_registerName("setCollectionBehavior:"),
			nBehavior | kCollectionBehaviorFullScreenPrimary);
	return true;
}
