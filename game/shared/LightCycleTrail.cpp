#include "StdAfx.h"
#include "LightCycleTrail.h"
#include "LightCycleShared.h"
#include <stdlib.h>

namespace
{
	float Cross2D(float ax, float az, float bx, float bz)
	{
		return ax * bz - az * bx;
	}

	// Intersection of the segments p0-p1 and q0-q1 on the XZ plane.
	bool IntersectXZ(const LTVector& p0, const LTVector& p1, const LTVector& q0, const LTVector& q1, LTVector* pvHit)
	{
		float rx = p1.x - p0.x, rz = p1.z - p0.z;
		float sx = q1.x - q0.x, sz = q1.z - q0.z;
		float fDenom = Cross2D(rx, rz, sx, sz);
		if (fabsf(fDenom) < 1.0e-6f)
		{
			return false;
		}

		float qpx = q0.x - p0.x, qpz = q0.z - p0.z;
		float t = Cross2D(qpx, qpz, sx, sz) / fDenom;
		float u = Cross2D(qpx, qpz, rx, rz) / fDenom;
		if (t < 0.0f || t > 1.0f || u < 0.0f || u > 1.0f)
		{
			return false;
		}

		if (pvHit)
		{
			*pvHit = LTVector(p0.x + rx * t, q0.y, p0.z + rz * t);
		}
		return true;
	}

	// The points of a line can lie a little beside it, on two sides of a whole number. So the longer side gives the direction.
	bool IsAlongZ(const LTVector& vA, const LTVector& vB)
	{
		return fabsf(vB.x - vA.x) <= fabsf(vB.z - vA.z);
	}

	float DistanceXZ(const LTVector& v, const LTVector& a, const LTVector& b)
	{
		float abx = b.x - a.x, abz = b.z - a.z;
		float fLenSqr = abx * abx + abz * abz;
		float t = 0.0f;
		if (fLenSqr > 0.0f)
		{
			t = ((v.x - a.x) * abx + (v.z - a.z) * abz) / fLenSqr;
			t = LTCLAMP(t, 0.0f, 1.0f);
		}
		float dx = v.x - (a.x + abx * t);
		float dz = v.z - (a.z + abz * t);
		return sqrtf(dx * dx + dz * dz);
	}
}

CLightCycleTrail::CLightCycleTrail()
{
	m_fMaxLength = 0.0f;
	Reset();
}

void CLightCycleTrail::Reset()
{
	m_Points.clear();
	m_vHead.Init();
	m_bHasHead = false;
	m_fLineStart = LIGHTCYCLE_LINE_DIST;
	m_fDerezCall = 0.0f;
	m_fDerezStart = -1.0f;
	m_fDerezDuration = 0.0f;
}

void CLightCycleTrail::Start(const LTVector& vPoint)
{
	Reset();
	m_Points.push_back(vPoint);
	m_vHead = vPoint;
	m_bHasHead = true;
}

void CLightCycleTrail::AddCorner(const LTVector& vPoint)
{
	if (m_Points.empty())
	{
		Start(vPoint);
		return;
	}
	m_Points.push_back(vPoint);
	m_vHead = vPoint;
	m_bHasHead = true;
	Trim();
}

void CLightCycleTrail::SetHead(const LTVector& vPoint)
{
	if (m_Points.empty()) return;
	m_vHead = vPoint;
	m_bHasHead = true;
	Trim();
}

void CLightCycleTrail::Trim()
{
	if (m_fMaxLength <= 0.0f || m_Points.empty()) return;

	float fLength = 0.0f;
	for (uint32 i = 0; i < GetNumSegments(); i++)
	{
		LTVector vA, vB;
		GetSegment(i, vA, vB);
		fLength += vA.Dist(vB);
	}

	float fExcess = fLength - m_fMaxLength;
	if (fExcess > 0.0f) MoveLines(fExcess);
	while (fExcess > 0.0f && !m_Points.empty())
	{
		LTVector vNext = (m_Points.size() > 1) ? m_Points[1] : m_vHead;
		float fFirst = m_Points[0].Dist(vNext);
		if (fFirst <= fExcess && m_Points.size() > 1)
		{
			m_Points.erase(m_Points.begin());
			fExcess -= fFirst;
		}
		else
		{
			if (fFirst > 0.0f)
			{
				float t = LTMIN(fExcess / fFirst, 1.0f);
				m_Points[0] = m_Points[0] + (vNext - m_Points[0]) * t;
			}
			break;
		}
	}
}

void CLightCycleTrail::MoveLines(float fTailMove)
{
	m_fLineStart -= fTailMove;
	if (m_fLineStart >= 0.0f) return;
	const float fPeriod = LIGHTCYCLE_LINE_DIST + LIGHTCYCLE_LINE_WIDTH;
	m_fLineStart = fmodf(m_fLineStart, fPeriod) + fPeriod;
}

void CLightCycleTrail::GetPieces(bool bFront, std::vector<Piece>& rPieces) const
{
	rPieces.clear();
	const uint32 nSegments = GetNumSegments();
	float fNext = m_fLineStart;
	for (uint32 i = 0; i < nSegments; i++)
	{
		Piece piece;
		LTVector vA, vB, vFrontEnd;
		GetSegment(i, vA, vB);
		LTVector vDir = vB - vA;
		float fLength = vDir.Mag();
		if (fLength > 0.0f) vDir /= fLength;

		const bool bLast = bFront && i + 1 == nSegments;
		if (bLast)
		{
			vFrontEnd = vA + vDir * LTMAX(0.0f, fLength - LIGHTCYCLE_FRONT_GAP);
			fLength = LTMAX(0.0f, fLength - LIGHTCYCLE_FRONT_GAP - LIGHTCYCLE_FRONT_LENGTH);
			vB = vA + vDir * fLength;
		}

		// A line that does not fit before a corner moves back to it.
		float fAt = 0.0f;
		while (fLength - fAt > fNext && fLength - fAt > LIGHTCYCLE_LINE_WIDTH)
		{
			const float fLine = LTMIN(fAt + fNext, fLength - LIGHTCYCLE_LINE_WIDTH);
			const float fMoved = fAt + fNext - fLine;
			piece.eType = ePieceWall;
			piece.vFrom = vA + vDir * fAt;
			piece.vTo = vA + vDir * fLine;
			if (fLine > fAt) rPieces.push_back(piece);
			piece.eType = ePieceLine;
			piece.vFrom = piece.vTo;
			piece.vTo = vA + vDir * (fLine + LIGHTCYCLE_LINE_WIDTH);
			rPieces.push_back(piece);
			fAt = fLine + LIGHTCYCLE_LINE_WIDTH;
			fNext = LIGHTCYCLE_LINE_DIST + fMoved;
		}
		if (fLength > fAt)
		{
			piece.eType = ePieceWall;
			piece.vFrom = vA + vDir * fAt;
			piece.vTo = vB;
			rPieces.push_back(piece);
			fNext = LTMAX(0.0f, fNext - (fLength - fAt));
		}
		if (bLast && vFrontEnd != vB)
		{
			piece.eType = ePieceFront;
			piece.vFrom = vB;
			piece.vTo = vFrontEnd;
			rPieces.push_back(piece);
		}
	}
}

uint32 CLightCycleTrail::GetNumSegments() const
{
	if (m_Points.empty()) return 0;
	return (uint32)m_Points.size() - 1 + (m_bHasHead ? 1 : 0);
}

void CLightCycleTrail::GetSegment(uint32 i, LTVector& vA, LTVector& vB) const
{
	vA = m_Points[i];
	vB = (i + 1 < m_Points.size()) ? m_Points[i + 1] : m_vHead;
}

void CLightCycleTrail::StartDerez(float fNow, float fDelay, float fDuration)
{
	if (IsDerezzing()) return;
	m_fDerezCall = fNow;
	m_fDerezStart = fNow + fDelay;
	m_fDerezDuration = fDuration;
}

float CLightCycleTrail::GetHeightScale(float fNow) const
{
	if (!IsDerezzing() || fNow < m_fDerezStart) return 1.0f;
	if (m_fDerezDuration <= 0.0f) return 0.0f;
	return LTMAX(0.0f, 1.0f - (fNow - m_fDerezStart) / m_fDerezDuration);
}

float CLightCycleTrail::GetFade(float fNow) const
{
	return IsDerezzing() ? LTCLAMP((fNow - m_fDerezCall) * 0.5f, 0.0f, 1.0f) : 0.0f;
}

bool CLightCycleTrail::Sweep(const LTVector& vFrom, const LTVector& vTo, bool bOwnTrail, LTVector* pvHit, float* pfLastDist) const
{
	uint32 nSegments = GetNumSegments();
	if (bOwnTrail)
	{
		nSegments = (nSegments > 2) ? nSegments - 2 : 0;
	}

	float fBest = -1.0f;
	for (uint32 i = 0; i < nSegments; i++)
	{
		LTVector vA, vB, vHit;
		GetSegment(i, vA, vB);
		if (fabsf(vA.y - vFrom.y) > LIGHTCYCLE_WALL_LEVEL_DIFF) continue;
		if (!IntersectXZ(vFrom, vTo, vA, vB, &vHit)) continue;

		if (pfLastDist) *pfLastDist = vFrom.Dist(vHit);
		float fDist = vFrom.DistSqr(vHit);
		if (fBest < 0.0f || fDist < fBest)
		{
			fBest = fDist;
			if (pvHit) *pvHit = vHit;
		}
	}
	return fBest >= 0.0f;
}

bool CLightCycleTrail::SweepWide(const LTVector& vFrom, const LTVector& vTo, int nHalfWidth, bool bOwnTrail, LTVector* pvHit) const
{
	uint32 nSegments = GetNumSegments();
	if (bOwnTrail)
	{
		nSegments = (nSegments > 2) ? nSegments - 2 : 0;
	}

	const int w = nHalfWidth;
	const int fx = (int)vFrom.x, fz = (int)vFrom.z, tx = (int)vTo.x, tz = (int)vTo.z;
	const int nMoveMinX = LTMIN(fx, tx), nMoveMaxX = LTMAX(fx, tx);
	const int nMoveMinZ = LTMIN(fz, tz), nMoveMaxZ = LTMAX(fz, tz);
	const bool bMoveAlongZ = IsAlongZ(vFrom, vTo);

	bool bHit = false;
	float fBest = 0.0f;
	for (uint32 i = 0; i < nSegments; i++)
	{
		LTVector vA, vB;
		GetSegment(i, vA, vB);
		if (fabsf(vA.y - vFrom.y) > LIGHTCYCLE_WALL_LEVEL_DIFF) continue;

		const int ax = (int)vA.x, az = (int)vA.z, bx = (int)vB.x, bz = (int)vB.z;
		const int nSegMinX = LTMIN(ax, bx), nSegMaxX = LTMAX(ax, bx);
		const int nSegMinZ = LTMIN(az, bz), nSegMaxZ = LTMAX(az, bz);
		LTVector vHit(vTo.x, vTo.y, vTo.z);

		if (IsAlongZ(vA, vB))
		{
			if (bMoveAlongZ)
			{
				if (tx - w > nSegMaxX || tx + w < nSegMinX) continue;
				if (nMoveMinZ > nSegMaxZ || nMoveMaxZ < nSegMinZ) continue;
				vHit.z = (float)((tz > fz) ? LTMAX(fz, nSegMinZ) : LTMIN(fz, nSegMaxZ));
			}
			else
			{
				if (tz - w > nSegMaxZ || tz + w < nSegMinZ) continue;
				if (nMoveMinX > nSegMaxX || nMoveMaxX < nSegMinX) continue;
				vHit.x = (float)ax;
			}
		}
		else
		{
			if (!bMoveAlongZ)
			{
				if (tz - w > nSegMaxZ || tz + w < nSegMinZ) continue;
				if (nMoveMinX > nSegMaxX || nMoveMaxX < nSegMinX) continue;
				vHit.x = (float)((tx > fx) ? LTMAX(fx, nSegMinX) : LTMIN(fx, nSegMaxX));
			}
			else
			{
				if (tx - w > nSegMaxX || tx + w < nSegMinX) continue;
				if (nMoveMinZ > nSegMaxZ || nMoveMaxZ < nSegMinZ) continue;
				vHit.z = (float)az;
			}
		}

		vHit.y = vA.y;
		float fDist = vFrom.DistSqr(vHit);
		if (!bHit || fDist < fBest)
		{
			bHit = true;
			fBest = fDist;
			if (pvHit) *pvHit = vHit;
		}
	}
	return bHit;
}

bool CLightCycleTrail::SeverAt(const LTVector& vPoint, std::vector<LTVector>& rCut)
{
	rCut.clear();
	uint32 nSegments = GetNumSegments();
	if (nSegments == 0) return false;

	uint32 nBest = 0;
	float fBest = -1.0f;
	for (uint32 i = 0; i < nSegments; i++)
	{
		LTVector vA, vB;
		GetSegment(i, vA, vB);
		float fDist = DistanceXZ(vPoint, vA, vB);
		if (fBest < 0.0f || fDist < fBest)
		{
			fBest = fDist;
			nBest = i;
		}
	}

	// Retail OBJECT.LTO 0x100bd7f0 moves each new end LIGHTCYCLE_SEVER_GAP units away from the cut point.
	LTVector vA, vB;
	GetSegment(nBest, vA, vB);
	LTVector vDir(vB.x - vA.x, 0.0f, vB.z - vA.z);
	float fLength = vDir.Mag();
	float fAt = 0.0f;
	if (fLength > 0.0f)
	{
		vDir /= fLength;
		fAt = LTCLAMP((vPoint.x - vA.x) * vDir.x + (vPoint.z - vA.z) * vDir.z, 0.0f, fLength);
	}
	float fCutEnd = LTMAX(0.0f, fAt - LIGHTCYCLE_SEVER_GAP);
	float fKeepStart = LTMIN(fLength, fAt + LIGHTCYCLE_SEVER_GAP);

	float fTailMove = fKeepStart;
	for (uint32 i = 0; i < nBest; i++)
	{
		LTVector vC, vD;
		GetSegment(i, vC, vD);
		fTailMove += vC.Dist(vD);
	}
	MoveLines(fTailMove);

	rCut.assign(m_Points.begin(), m_Points.begin() + nBest + 1);
	if (fCutEnd > 0.0f) rCut.push_back(vA + vDir * fCutEnd);

	std::vector<LTVector> rest(m_Points.begin() + nBest + 1, m_Points.end());
	m_Points.clear();
	if (fKeepStart < fLength || rest.empty()) m_Points.push_back(vA + vDir * fKeepStart);
	m_Points.insert(m_Points.end(), rest.begin(), rest.end());
	return true;
}

int CLightCycleTrail::SideGap(const LTVector& vFrom, const LTVector& vTo, int nHalfWidth, bool bOwnTrail, int nBest, LTVector* pToWall) const
{
	uint32 nSegments = GetNumSegments();
	if (bOwnTrail)
	{
		nSegments = (nSegments > 2) ? nSegments - 2 : 0;
	}

	const int w = nHalfWidth;
	const int fx = (int)vFrom.x, fz = (int)vFrom.z, tx = (int)vTo.x, tz = (int)vTo.z;
	const bool bMoveAlongZ = IsAlongZ(vFrom, vTo);
	for (uint32 i = 0; i < nSegments; i++)
	{
		LTVector vA, vB;
		GetSegment(i, vA, vB);
		if (fabsf(vA.y - vFrom.y) > LIGHTCYCLE_WALL_LEVEL_DIFF) continue;

		const int ax = (int)vA.x, az = (int)vA.z, bx = (int)vB.x, bz = (int)vB.z;
		const bool bSegmentAlongZ = IsAlongZ(vA, vB);
		if (bSegmentAlongZ != bMoveAlongZ) continue;
		int nLine, nAt, nMoveMin, nMoveMax, nSegMin, nSegMax;
		if (bSegmentAlongZ)
		{
			nLine = ax; nAt = tx;
			nMoveMin = LTMIN(fz, tz); nMoveMax = LTMAX(fz, tz); nSegMin = LTMIN(az, bz); nSegMax = LTMAX(az, bz);
		}
		else
		{
			nLine = az; nAt = tz;
			nMoveMin = LTMIN(fx, tx); nMoveMax = LTMAX(fx, tx); nSegMin = LTMIN(ax, bx); nSegMax = LTMAX(ax, bx);
		}

		if (nAt - w <= nLine && nAt + w >= nLine) continue;
		const int nGap = LTMIN(abs(nAt - w - nLine), abs(nAt + w - nLine));
		if (nGap >= nBest) continue;
		if (nMoveMin >= nSegMax || nMoveMax <= nSegMin) continue;
		nBest = nGap;
		const float fSide = nLine > nAt ? 1.0f : -1.0f;
		if (pToWall) *pToWall = bSegmentAlongZ ? LTVector(fSide, 0.0f, 0.0f) : LTVector(0.0f, 0.0f, fSide);
	}
	return nBest;
}
