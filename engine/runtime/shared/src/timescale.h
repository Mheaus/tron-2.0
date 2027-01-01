#ifndef __TIMESCALE_H__
#define __TIMESCALE_H__

#include <cmath>
#include <cstdlib>

// Console variable "TimeScale". Both the client and the server read it.
extern float g_ServerTimeScale;

const float k_fMaxTimeScale = 16.0f;

inline float ts_GetTimeScale()
{
    if (!(g_ServerTimeScale > 0.0f))
        return 0.0f;
    return g_ServerTimeScale < k_fMaxTimeScale ? g_ServerTimeScale : k_fMaxTimeScale;
}

// Sounds play faster by the same factor, so that a voice line ends in game time.
inline float ts_GetSoundPitch()
{
    float fScale = ts_GetTimeScale();
    return fScale > 0.0f ? fScale : 1.0f;
}

// LT_TIMESCALE=<n> sets the start value of TimeScale. "+TimeScale <n>" on the
// command line comes after and wins.
inline void ts_InitFromEnvironment()
{
    const char *pValue = getenv("LT_TIMESCALE");
    if (pValue && *pValue)
    {
        float fScale = (float)atof(pValue);
        if (fScale > 0.0f)
            g_ServerTimeScale = fScale;
    }
}

// Number of simulation steps for one frame of fRealFrameTime seconds.
// Each step is at most as long as a step at scale 1 with the same frame
// rate (or 60 Hz, if the frame is shorter), and at most 0.1 s: after a longer frame, a fast lift would move further
// in one step than its rider is high. The collision refuses that, and the lift stays too low (m05-02).
inline unsigned ts_GetStepCount(float fRealFrameTime)
{
    float fScale = ts_GetTimeScale();
    const float fLongestStep = 0.1f;
    if (fRealFrameTime <= 0.0f || (fScale <= 1.0f && fRealFrameTime <= fLongestStep))
        return 1;
    float fMaxStep = fRealFrameTime > (1.0f / 60.0f) ? fRealFrameTime : (1.0f / 60.0f);
    if (fMaxStep > fLongestStep) fMaxStep = fLongestStep;
    float fSteps = std::ceil(fRealFrameTime * fScale / fMaxStep - 0.001f);
    return fSteps < 1.0f ? 1 : (unsigned)fSteps;
}

#endif // __TIMESCALE_H__
