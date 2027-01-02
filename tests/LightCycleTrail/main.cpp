// The crash test of a light cycle against a trail, with a trail on and beside whole coordinates.
#include "StdAfx.h"
#include "LightCycleTrail.h"
#include <stdio.h>

static int s_nFailed = 0;

static void Check(bool bOk, const char* szWhat, float fLine, float fHead)
{
	if (bOk) return;
	s_nFailed++;
	printf("FAIL %s (line %.3f, head %.3f)\n", szWhat, fLine, fHead);
}

// A point with its two axes changed, so that each case runs along x and along z.
static LTVector Point(bool bSwap, float fAcross, float fAlong)
{
	return bSwap ? LTVector(fAlong, 0.0f, fAcross) : LTVector(fAcross, 0.0f, fAlong);
}

int main()
{
	const int kHalfWidth = 8;
	const float aLines[] = { 3500.0f, 3500.5f, 0.0f, -3500.0f };
	const float aErrors[] = { 0.0f, 0.16f, -0.16f };
	for (int nSwap = 0; nSwap < 2; nSwap++)
	{
		const bool bSwap = nSwap != 0;
		for (float fLine : aLines)
		{
			for (float fError : aErrors)
			{
				const float fHead = fLine + fError;
				CLightCycleTrail trail;
				trail.Start(Point(bSwap, fLine, 0.0f));
				trail.SetHead(Point(bSwap, fHead, 1000.0f));
				LTVector vHit;
				Check(trail.SweepWide(Point(bSwap, fLine - 20.0f, 500.0f), Point(bSwap, fLine + 20.0f, 500.0f), kHalfWidth, false, &vHit),
					"a cycle crosses the newest piece", fLine, fHead);
				Check(trail.SweepWide(Point(bSwap, fLine + 2.0f, -20.0f), Point(bSwap, fLine + 2.0f, 20.0f), kHalfWidth, false, &vHit),
					"a cycle meets the end of the piece", fLine, fHead);
				Check(!trail.SweepWide(Point(bSwap, fLine - 60.0f, 500.0f), Point(bSwap, fLine - 20.0f, 500.0f), kHalfWidth, false, &vHit),
					"a cycle stops before the piece", fLine, fHead);
				Check(!trail.SweepWide(Point(bSwap, fLine - 20.0f, 1020.0f), Point(bSwap, fLine + 20.0f, 1020.0f), kHalfWidth, false, &vHit),
					"a cycle passes in front of the head", fLine, fHead);
				Check(!trail.SweepWide(Point(bSwap, fLine + 20.0f, 400.0f), Point(bSwap, fLine + 20.1f, 440.0f), kHalfWidth, false, &vHit),
					"a cycle rides beside the piece", fLine, fHead);
				const int nGap = trail.SideGap(Point(bSwap, fLine + 20.5f, 400.0f), Point(bSwap, fLine + 20.5f, 440.0f), kHalfWidth, false, 1000);
				Check(nGap >= 11 && nGap <= 13, "the gap to the piece", fLine, fHead);
			}
		}
	}
	if (s_nFailed) printf("%d checks failed\n", s_nFailed);
	else printf("all ok\n");
	return s_nFailed ? 1 : 0;
}
