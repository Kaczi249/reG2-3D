#pragma once

// A phone's frame-time controller (frame3d.cpp's UpdateAdaptiveRenderScale), one Step a second with the window's average
// frame. It has two levers: the 3D target's size, which a GPU short of fill rate answers to, and the reach of the world
// and its models, which a CPU short of draw calls answers to. A lever that did not shorten the frame is put back and the
// other one tried, so a phone held up by its draw calls (or by its display's 30 Hz) is not left with a blurred picture
// that gains nothing.
struct AdaptiveQuality
{
    float mHiMs, mLoMs;         // over the first the quality goes down, under the second it comes back
    float mMinScale, mMaxScale; // the 3D target's size, of the frame
    float mMinReach;            // the reach's floor, of the profile's own
    float mScale;
    float mReach = 1.0f;

    AdaptiveQuality(float hiMs, float loMs, float minScale, float maxScale, float minReach, float scale)
        : mHiMs(hiMs), mLoMs(loMs), mMinScale(minScale), mMaxScale(maxScale), mMinReach(minReach), mScale(scale)
    {
    }

    // True when a lever moved.
    bool Step(float avgMs)
    {
        const Move last = mLast;
        mLast = kNone;
        if (last == kUp && avgMs > mLoMs)
        {
            // The step up cost the frame its place (a missed vsync doubles it): back, and no further try for a while (longer each time).
            mScale = mPrevScale;
            mReach = mPrevReach;
            mPrevMs = avgMs;
            mHold = mUpHold;
            mUpHold = mUpHold < 480 ? mUpHold * 2 : mUpHold;
            mCalm = 0;
            return true;
        }
        const bool helped = avgMs < mPrevMs * 0.97f;
        if (mHold > 0)
        {
            mHold--;
            if (avgMs < mPrevMs * 1.25f)
            {
                return false;
            }
        }
        if (avgMs > mHiMs)
        {
            mCalm = 0;
            bool restored = false;
            if (last == kScaleDown && !helped)
            {
                mDrawBound = true;
                mScale = mPrevScale;
                restored = true;
            }
            else if (last == kReachDown && !helped)
            {
                mDrawBound = false;
                mReach = mPrevReach;
                restored = true;
                if (mScaleTried || mScale <= mMinScale)
                {
                    // Neither lever helps: leave the picture alone.
                    mHold = kHoldWindows;
                    mScaleTried = false;
                    mPrevMs = avgMs;
                    return true;
                }
            }
            mScaleTried = last == kScaleDown && !helped;
            const float over = (mHiMs + mLoMs) * 0.5f / avgMs;
            mPrevScale = mScale;
            mPrevReach = mReach;
            mPrevMs = avgMs;
            if (mReach > mMinReach && (mDrawBound || mScale <= mMinScale))
            {
                mReach = Max(mMinReach, mReach * over);
                mLast = kReachDown;
                return true;
            }
            if (mScale > mMinScale && !mDrawBound)
            {
                mScale = Max(mMinScale, mScale * Max(Sqrt(over), 0.5f));
                mLast = kScaleDown;
                return true;
            }
            mDrawBound = false; // the reach is spent: the size's turn again
            mHold = restored ? kHoldWindows : 0;
            return restored;
        }
        if (avgMs >= mLoMs)
        {
            mCalm = 0;
            return false;
        }
        if (mHold > 0 || ++mCalm < 2 || (mReach >= 1.0f && mScale >= mMaxScale))
        {
            return false;
        }
        mCalm = 0;
        mPrevScale = mScale;
        mPrevReach = mReach;
        mPrevMs = avgMs;
        if (mReach < 1.0f)
        {
            mReach = mReach * 1.12f > 1.0f ? 1.0f : mReach * 1.12f;
        }
        else
        {
            mScale = mScale * 1.12f > mMaxScale ? mMaxScale : mScale * 1.12f;
        }
        mLast = kUp;
        return true;
    }

  private:
    enum Move
    {
        kNone,
        kScaleDown,
        kReachDown,
        kUp,
    };
    static const int kHoldWindows = 30;
    static float Max(float a, float b) { return a > b ? a : b; }
    static float Sqrt(float v)
    {
        float r = v > 1.0f ? v : 1.0f;
        for (int i = 0; i < 12; i++)
        {
            r = 0.5f * (r + v / r);
        }
        return r;
    }
    Move mLast = kNone;
    float mPrevScale = 1.0f, mPrevReach = 1.0f, mPrevMs = 1.0e9f;
    bool mDrawBound = false;
    bool mScaleTried = false;
    int mCalm = 0;
    int mHold = 0;
    int mUpHold = kHoldWindows; // doubles with every step up that failed
};
