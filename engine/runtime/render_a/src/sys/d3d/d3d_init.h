#ifndef __D3D_INIT_H__
#define __D3D_INIT_H__

extern bool		g_bInOptimized2D;

void d3d_ReadExtraConsoleVariables();
void d3d_SetWorldFilter(uint32 nStage, const D3DCAPS9& Caps);

#endif  // __D3D_INIT_H__




