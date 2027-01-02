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

typedef CLightCycleTrail T;

// The start of the first line of the trail on the x axis, or -1.
static float FirstLine(const T& trail)
{
	std::vector<T::Piece> aPieces;
	trail.GetPieces(false, aPieces);
	for (const T::Piece& piece : aPieces)
	{
		if (piece.eType == T::ePieceLine) return piece.vFrom.x;
	}
	return -1.0f;
}

static void TestPieces()
{
	std::vector<T::Piece> aPieces;
	T trail;
	trail.Start(LTVector(0.0f, 0.0f, 0.0f));
	trail.SetHead(LTVector(1400.0f, 0.0f, 0.0f));
	trail.GetPieces(true, aPieces);
	const float aFrom[] = { 0.0f, 500.0f, 508.0f, 1008.0f, 1016.0f, 1220.0f };
	const float aTo[] = { 500.0f, 508.0f, 1008.0f, 1016.0f, 1220.0f, 1348.0f };
	const T::EPiece aTypes[] = { T::ePieceWall, T::ePieceLine, T::ePieceWall, T::ePieceLine, T::ePieceWall, T::ePieceFront };
	Check(aPieces.size() == 6, "the number of pieces", 0.0f, (float)aPieces.size());
	for (size_t i = 0; i < 6 && aPieces.size() == 6; i++)
	{
		Check(aPieces[i].eType == aTypes[i], "the kind of a piece", (float)i, (float)aPieces[i].eType);
		Check(fabsf(aPieces[i].vFrom.x - aFrom[i]) < 0.01f && fabsf(aPieces[i].vTo.x - aTo[i]) < 0.01f, "the place of a piece", aPieces[i].vFrom.x, aPieces[i].vTo.x);
	}

	trail.SetHead(LTVector(30.0f, 0.0f, 0.0f));
	trail.GetPieces(true, aPieces);
	Check(aPieces.empty(), "no wall under the cycle", 0.0f, (float)aPieces.size());
	trail.SetHead(LTVector(152.0f, 0.0f, 0.0f));
	trail.GetPieces(true, aPieces);
	Check(aPieces.size() == 1 && aPieces[0].eType == T::ePieceFront && fabsf(aPieces[0].vTo.x - 100.0f) < 0.01f, "a short front", 0.0f, (float)aPieces.size());

	// The distance between two lines goes over a corner. No piece is longer than that distance.
	trail.Start(LTVector(0.0f, 0.0f, 0.0f));
	trail.AddCorner(LTVector(300.0f, 0.0f, 0.0f));
	trail.SetHead(LTVector(300.0f, 0.0f, 400.0f));
	trail.GetPieces(false, aPieces);
	Check(aPieces.size() == 4 && aPieces[2].eType == T::ePieceLine && fabsf(aPieces[2].vFrom.z - 200.0f) < 0.01f, "a line after a corner", 0.0f, (float)aPieces.size());

	// The lines stand still while the tail moves, over more than one line too.
	T shortTrail;
	shortTrail.SetMaxLength(1000.0f);
	shortTrail.Start(LTVector(0.0f, 0.0f, 0.0f));
	for (float x = 10.0f; x < 5000.0f; x += 7.0f)
	{
		shortTrail.SetHead(LTVector(x, 0.0f, 0.0f));
		const float fLine = FirstLine(shortTrail);
		if (fLine < 0.0f || x - fLine < 9.0f) continue;
		const float fOff = fmodf(fLine - 500.0f + 0.5f, 508.0f);
		Check(fabsf(fOff - 0.5f) < 0.3f, "a line stands still", x, fLine);
	}

	// A wall keeps its color until the derez, and is dark after two seconds.
	trail.StartDerez(10.0f, 3.0f, 0.5f);
	Check(trail.GetFade(10.0f) == 0.0f && fabsf(trail.GetFade(11.0f) - 0.5f) < 0.01f && trail.GetFade(12.5f) == 1.0f, "the fade", 0.0f, trail.GetFade(11.0f));
	Check(trail.GetHeightScale(12.9f) == 1.0f && trail.IsGone(13.6f), "the wall sinks after the delay", 0.0f, trail.GetHeightScale(12.9f));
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
	TestPieces();
	if (s_nFailed) printf("%d checks failed\n", s_nFailed);
	else printf("all ok\n");
	return s_nFailed ? 1 : 0;
}
