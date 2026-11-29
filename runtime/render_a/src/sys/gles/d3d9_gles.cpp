#include <d3d9.h>
#include <cstdio>
#include "d3d9_unsupported.h"

void d3dgl_Unsupported(const char *pName) { fprintf(stderr, "d3dgl: unsupported %s\n", pName); }

extern "C" IDirect3D9 *WINAPI Direct3DCreate9(UINT) { return nullptr; }
