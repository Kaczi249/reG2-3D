// Miles Sound System (the AIL_* subset GTA2 uses) on SDL3 audio: 2D samples from the game's sound
// banks, and WAV streams (radio stations, voices) decoded while they play, PCM or IMA ADPCM.
// The 3D provider is in miles3d.cpp.
#include "types.hpp"
#include "3rdParty/mss.h"
#include "miles3d.hpp"
#include "port_platform.hpp"
#include "../../src/net_hooks.hpp" // gPortNoAudio
#include "../../3D/asset_pack.hpp" // reG2-3D: the weather sounds of the asset pack
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <algorithm>
// reG2-3D: for the sounds read from the app's own files and from the asset pack (their names, and which are copied out)
#include <map>
#include <string>
#include <mutex>
#include <vector>

#undef fopen

// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): MIXTAPE's share of the mix (port/src/mixtape.cpp)
void port_MixMixtape(float* pOut, int frames);

namespace
{
const int kOutRate = Miles3D_kRate;

std::recursive_mutex& Lock()
{
    static std::recursive_mutex sLock;
    return sLock;
}

struct Sample
{
    const u8* mData = NULL;
    u32 mLen = 0;
    S32 mFormat = DIG_F_MONO_16;
    bool mSigned8 = false;
    S32 mRate = 22050;
    S32 mVolume = 127;
    S32 mPan = 64;
    S32 mLoopCount = 1;
    S32 mLoopStart = 0;
    S32 mLoopEnd = -1;
    U32 mStatus = SMP_DONE;
    double mPos = 0; // in frames
    float mGain[2] = {-1, -1}; // left and right as mixed, -1 until the first frame
    int mFade = -1;            // frames left in a fade-out, -1 when not stopping
    // When the game started or stopped it, 0 once mixed: the mix puts a start or a stop at the same point of its
    // next buffer, so that the game's rhythm (a shot every 3 steps) survives large audio buffers.
    Uint64 mStartNs = 0;
    Uint64 mStopNs = 0;
    // reG2-3D (turn 1136): a long loop's step from its end back to its start, let down over kSeamFrames.
    float mSeam[2] = {};
    int mSeamLeft = 0;
};

// A WAV file read block by block on the audio thread.
struct Stream
{
    FILE* mFile = NULL;
    int mFormatTag = 1;
    int mChannels = 1;
    int mRate = 22050;
    int mBits = 16;
    int mBlockAlign = 0;
    int mFramesPerBlock = 0;
    long mDataStart = 0;
    u32 mDataSize = 0;
    u32 mTotalFrames = 0;
    S32 mVolume = 127;
    S32 mPlayRate = 0;
    S32 mLoopCount = 1;
    U32 mStatus = SMP_DONE;

#if defined(__EMSCRIPTEN__)
    // A music track the page is still reading from its storage (web/site/app.js): silent until it is there.
    std::string mPendingPath;
    double mPendingMs = 0;
#endif

    std::vector<s16> mBuf; // decoded frames, interleaved
    u32 mBufFirst = 0;     // frame index of mBuf[0]
    double mPos = 0;       // frame position
    float mGain = -1;
    int mFade = -1;

    // The frames on each side of the position, for the interpolation.
    u32 mCurFrame = UINT_MAX;
    float mCur[2] = {};
    float mNext[2] = {};
};

struct Driver
{
    SDL_AudioStream* mDevice = NULL;
    S32 mMasterVolume = 127;
    std::vector<Sample*> mSamples;
    std::vector<Stream*> mStreams;
    // Copies of samples stopped while playing, and closed streams, until their fade-out ends.
    std::vector<Sample*> mFadingSamples;
    std::vector<Stream*> mFadingStreams;
};

// A stop fades out, and a volume or pan change ramps, over this many frames (7.5 ms), as a step in the
// waveform clicks.
const int kRampFrames = kOutRate * 3 / 400;
const int kSeamFrames = kOutRate / 100; // reG2-3D (turn 1136)

float Ramp(float current, float target)
{
    const float step = 1.0f / kRampFrames;
    // reG2-3D (turn 763): a start ramps in from silence too — -1 means "not mixed yet", and stepping straight to the
    // target clicked: the first frame of a sample or of a stream jumped from 0 to its full gain.
    if (current < 0)
    {
        current = 0;
    }
    return current + SDL_clamp(target - current, -step, step);
}

// 1 while playing, then down to 0 over a fade-out; false once it ended.
bool FadeStep(int* pFade, float* pGain)
{
    if (*pFade == 0)
    {
        return false;
    }
    *pGain = *pFade > 0 ? (float)(*pFade)-- / kRampFrames : 1.0f;
    return true;
}

Driver* sDriver;
PortMixerStats sMixerStats; // under Lock(), for port_MixerStats

// GTA2_SOUND_LOG: once a second, the samples started, those stopped before they could play (lost), and the
// delay from a start to its sound; 2: also a line per start and per first frame played.
struct SoundLog
{
    bool mOn = SDL_getenv("GTA2_SOUND_LOG") != NULL;
    bool mEach = mOn && SDL_atoi(SDL_getenv("GTA2_SOUND_LOG")) == 2;
    Uint64 mSince = 0;
    int mStarts = 0;
    int mLost = 0;
    int mPlayed = 0;
    double mDelayMs = 0;
    double mMaxDelayMs = 0;

    // reG2-3D (turn 1136): GTA2_SOUND_LOG=3: a buffer asked for late, or that took longer than it lasts (a crackle).
    bool mBuffers = mOn && SDL_atoi(SDL_getenv("GTA2_SOUND_LOG")) == 3;
    void Buffer(Uint64 began, Uint64 locked, Uint64 done, int frames)
    {
        static Uint64 sLast;
        static double sWorst;
        const double lasts = frames * 1000.0 / kOutRate, gap = sLast ? (began - sLast) / 1e6 : 0.0, took = (done - began) / 1e6;
        sLast = began;
        if (gap > lasts * 1.5 + 2.0 || took > lasts * 0.5 || took > sWorst)
        {
            sWorst = SDL_max(sWorst, took);
            SDL_Log("sound buffer at %.1f: %.1f ms long, %.1f after the last, took %.2f (%.2f waiting)", began / 1e6, lasts, gap, took,
                    (locked - began) / 1e6);
        }
    }

    void Started(const Sample* s, Uint64 now)
    {
        if (now - mSince >= 1000000000)
        {
            if (mSince && mStarts)
            {
                SDL_Log("sound: %d starts, %d lost, played after %.1f ms (at most %.1f)", mStarts, mLost,
                        mPlayed ? mDelayMs / mPlayed : 0.0, mMaxDelayMs);
            }
            *this = SoundLog();
            mSince = now;
        }
        mStarts++;
        if (mEach)
        {
            SDL_Log("sound start %p at %.1f", (const void*)s->mData, now / 1e6);
        }
    }

    void Played(const Sample* s, Uint64 startNs, Uint64 playNs)
    {
        if (mEach)
        {
            SDL_Log("sound mixed %p at %.1f", (const void*)s->mData, playNs / 1e6);
        }
        const double ms = (playNs - startNs) / 1e6;
        mPlayed++;
        mDelayMs += ms;
        mMaxDelayMs = SDL_max(mMaxDelayMs, ms);
    }
} sSoundLog;

const int kImaSteps[89] = {7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80,
    88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876,
    963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894,
    6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
const int kImaIndex[16] = {-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8};

s16 ImaNibble(int nibble, int& predictor, int& index)
{
    const int step = kImaSteps[index];
    int diff = step >> 3;
    if (nibble & 1)
    {
        diff += step >> 2;
    }
    if (nibble & 2)
    {
        diff += step >> 1;
    }
    if (nibble & 4)
    {
        diff += step;
    }
    predictor += (nibble & 8) ? -diff : diff;
    predictor = predictor < -32768 ? -32768 : (predictor > 32767 ? 32767 : predictor);
    index += kImaIndex[nibble];
    index = index < 0 ? 0 : (index > 88 ? 88 : index);
    return (s16)predictor;
}

u16 Rd16(const u8* p)
{
    return (u16)(p[0] | (p[1] << 8));
}

u32 Rd32(const u8* p)
{
    return p[0] | (p[1] << 8) | (p[2] << 16) | ((u32)p[3] << 24);
}

// reG2-3D: the WAV starts where s->mFile stands and ends at `end` of the stream (a file of the asset pack), or at the
// stream's own end for -1.
bool ReadWavHead(Stream* s, long end);

bool OpenWav(Stream* s, const char* path)
{
    char real[PATH_MAX];
    s->mFile = fopen(port_resolve_path(path, real), "rb");
    if (!s->mFile)
    {
        return false;
    }
    // reG2-3D: the head apart from the opening, for a WAV that is a part of a larger file (end: where it ends, -1: at the file's end)
    return ReadWavHead(s, -1);
}

bool ReadWavHead(Stream* s, long end)
{
    u8 hdr[12];
    if (fread(hdr, 1, 12, s->mFile) != 12 || memcmp(hdr, "RIFF", 4) || memcmp(hdr + 8, "WAVE", 4))
    {
        return false;
    }
    bool haveFmt = false;
    u8 chunk[8];
    while (fread(chunk, 1, 8, s->mFile) == 8)
    {
        const u32 size = Rd32(chunk + 4);
        if (!memcmp(chunk, "fmt ", 4))
        {
            u8 fmt[64] = {};
            const u32 n = size < sizeof(fmt) ? size : sizeof(fmt);
            if (fread(fmt, 1, n, s->mFile) != n)
            {
                return false;
            }
            fseek(s->mFile, (long)(size - n + (size & 1)), SEEK_CUR);
            s->mFormatTag = Rd16(fmt);
            s->mChannels = Rd16(fmt + 2);
            s->mRate = (int)Rd32(fmt + 4);
            s->mBlockAlign = Rd16(fmt + 12);
            s->mBits = Rd16(fmt + 14);
            s->mFramesPerBlock = size >= 20 ? Rd16(fmt + 18) : 0;
            haveFmt = true;
        }
        else if (!memcmp(chunk, "data", 4))
        {
            s->mDataStart = ftell(s->mFile);
            // reG2-3D (turn 1031): a file cut short holds less than its header says
            if (end < 0)
            {
                fseek(s->mFile, 0, SEEK_END);
                end = ftell(s->mFile);
            }
            const long left = end - s->mDataStart;
            s->mDataSize = left > 0 && (u32)left < size ? (u32)left : size;
            break;
        }
        else
        {
            fseek(s->mFile, (long)(size + (size & 1)), SEEK_CUR);
        }
    }
    if (!haveFmt || !s->mDataStart || s->mChannels < 1 || s->mChannels > 2)
    {
        return false;
    }
    if (s->mFormatTag == 1 && (s->mBits == 8 || s->mBits == 16))
    {
        s->mTotalFrames = s->mDataSize / (s->mChannels * s->mBits / 8);
        return true;
    }
    if (s->mFormatTag == 0x11 && s->mBits == 4 && s->mBlockAlign > 4 * s->mChannels)
    {
        if (!s->mFramesPerBlock)
        {
            s->mFramesPerBlock = (s->mBlockAlign - 4 * s->mChannels) * 8 / (4 * s->mChannels) + 1;
        }
        s->mTotalFrames = s->mDataSize / s->mBlockAlign * s->mFramesPerBlock;
        return true;
    }
    return false;
}

// Decodes the block holding frame f into mBuf.
bool FillStream(Stream* s, u32 f)
{
    if (f >= s->mTotalFrames)
    {
        return false;
    }
    const int ch = s->mChannels;
    if (s->mFormatTag == 1)
    {
        const u32 chunkFrames = 4096;
        const u32 first = f / chunkFrames * chunkFrames;
        const u32 count = SDL_min(chunkFrames, s->mTotalFrames - first);
        const int bytes = s->mBits / 8;
        std::vector<u8> raw(count * ch * bytes);
        fseek(s->mFile, s->mDataStart + (long)(first * ch * bytes), SEEK_SET);
        const size_t got = fread(raw.data(), 1, raw.size(), s->mFile) / (ch * bytes);
        s->mBuf.resize(got * ch);
        for (size_t i = 0; i < got * ch; i++)
        {
            s->mBuf[i] = bytes == 2 ? (s16)Rd16(&raw[i * 2]) : (s16)((raw[i] - 128) << 8);
        }
        s->mBufFirst = first;
        return got > 0;
    }
    const u32 block = f / s->mFramesPerBlock;
    std::vector<u8> raw(s->mBlockAlign);
    fseek(s->mFile, s->mDataStart + (long)block * s->mBlockAlign, SEEK_SET);
    if (fread(raw.data(), 1, raw.size(), s->mFile) != raw.size())
    {
        return false;
    }
    s->mBuf.assign((size_t)s->mFramesPerBlock * ch, 0);
    int pred[2];
    int index[2];
    for (int c = 0; c < ch; c++)
    {
        pred[c] = (s16)Rd16(&raw[c * 4]);
        index[c] = SDL_min(raw[c * 4 + 2], 88);
        s->mBuf[c] = (s16)pred[c];
    }
    // After the headers, 4 bytes (8 nibbles) per channel in turn.
    const u8* p = &raw[4 * ch];
    const u8* end = raw.data() + raw.size();
    int frame = 1;
    while (p + 4 * ch <= end && frame < s->mFramesPerBlock)
    {
        for (int c = 0; c < ch; c++)
        {
            for (int k = 0; k < 8 && frame + k < s->mFramesPerBlock; k++)
            {
                const int nibble = (p[k >> 1] >> ((k & 1) * 4)) & 15;
                s->mBuf[(frame + k) * ch + c] = ImaNibble(nibble, pred[c], index[c]);
            }
            p += 4;
        }
        frame += 8;
    }
    s->mBufFirst = block * s->mFramesPerBlock;
    return true;
}

bool StreamFrame(Stream* s, u32 f, float* pL, float* pR);

// Frames f and f + 1; moving on by one frame reads only the new one, so a block is not read again.
bool StreamFrames(Stream* s, u32 f)
{
    if (f == s->mCurFrame)
    {
        return true;
    }
    if (s->mCurFrame != UINT_MAX && f == s->mCurFrame + 1)
    {
        s->mCur[0] = s->mNext[0];
        s->mCur[1] = s->mNext[1];
    }
    else if (!StreamFrame(s, f, &s->mCur[0], &s->mCur[1]))
    {
        return false;
    }
    s->mCurFrame = f;
    const u32 next = f + 1 < s->mTotalFrames ? f + 1 : (s->mLoopCount == 1 ? f : 0);
    if (!StreamFrame(s, next, &s->mNext[0], &s->mNext[1]))
    {
        s->mNext[0] = s->mCur[0];
        s->mNext[1] = s->mCur[1];
    }
    return true;
}

bool StreamFrame(Stream* s, u32 f, float* pL, float* pR)
{
    if (f < s->mBufFirst || f >= s->mBufFirst + s->mBuf.size() / s->mChannels)
    {
        if (!FillStream(s, f))
        {
            return false;
        }
    }
    const s16* p = &s->mBuf[(f - s->mBufFirst) * s->mChannels];
    *pL = p[0] / 32768.0f;
    *pR = p[s->mChannels - 1] / 32768.0f;
    return true;
}

// The value at a data index: 16-bit signed, or 8-bit with flip8 0x80 for unsigned data.
template <bool k16>
float SampleValue(const u8* pData, u32 idx, u8 flip8)
{
    if (k16)
    {
        Uint16 v;
        SDL_memcpy(&v, pData + idx * 2, 2);
        return (s16)SDL_Swap16LE(v) / 32768.0f;
    }
    return (s8)(pData[idx] ^ flip8) / 128.0f;
}

u32 SampleFrames(const Sample* s)
{
    const int frameBytes = ((s->mFormat & DIG_F_STEREO_MASK) ? 2 : 1) * ((s->mFormat & DIG_F_16BITS_MASK) ? 2 : 1);
    return s->mLen / frameBytes;
}

// The mixing loop for one data format, on local copies of the sample's state. kSteady: neither fading out
// nor ramping, the gains already at their targets.
template <bool kStereo, bool k16, bool kSteady>
void MixSampleAs(Sample* s, float* out, int frames, u32 loopStart, u32 loopEnd, float left, float right)
{
    const double step = (double)s->mRate / kOutRate;
    const u8* pData = s->mData;
    const u8 flip8 = s->mSigned8 ? 0 : 0x80;
    double pos = s->mPos;
    float gainL = s->mGain[0];
    float gainR = s->mGain[1];
    int fadeLeft = s->mFade;
    // reG2-3D (turn 1136): the game's long loops (the city's hum) do not end where they begin, and every turn of them
    // clicked. An engine's short one is left as it is: its seam is part of its note.
    const bool longLoop = loopEnd - loopStart > static_cast<u32>(s->mRate) / 2;
    float lastL = 0, lastR = 0;
    bool wrapped = false;
    for (int i = 0; i < frames; i++)
    {
        float fade = 1.0f;
        if (!kSteady)
        {
            if (!FadeStep(&fadeLeft, &fade))
            {
                s->mStatus = SMP_DONE;
                break;
            }
            gainL = Ramp(gainL, left);
            gainR = Ramp(gainR, right);
        }
        u32 f = (u32)pos;
        if (f >= loopEnd)
        {
            if (s->mLoopCount == 1)
            {
                s->mStatus = SMP_DONE;
                break;
            }
            if (s->mLoopCount > 1)
            {
                s->mLoopCount--;
            }
            wrapped = longLoop;
            if (kStereo)
            {
                lastL = SampleValue<k16>(pData, (loopEnd - 1) * 2, flip8);
                lastR = SampleValue<k16>(pData, (loopEnd - 1) * 2 + 1, flip8);
            }
            else
            {
                lastL = lastR = SampleValue<k16>(pData, loopEnd - 1, flip8);
            }
            pos = loopStart + (pos - loopEnd);
            f = (u32)pos;
            if (f >= loopEnd)
            {
                s->mStatus = SMP_DONE;
                break;
            }
        }
        const float t = (float)(pos - f);
        const u32 f2 = f + 1 < loopEnd ? f + 1 : f;
        float l;
        float r;
        if (kStereo)
        {
            l = SampleValue<k16>(pData, f * 2, flip8) * (1 - t) + SampleValue<k16>(pData, f2 * 2, flip8) * t;
            r = SampleValue<k16>(pData, f * 2 + 1, flip8) * (1 - t) + SampleValue<k16>(pData, f2 * 2 + 1, flip8) * t;
        }
        else
        {
            l = r = SampleValue<k16>(pData, f, flip8) * (1 - t) + SampleValue<k16>(pData, f2, flip8) * t;
        }
        if (wrapped)
        {
            wrapped = false;
            s->mSeam[0] = lastL - l;
            s->mSeam[1] = lastR - r;
            s->mSeamLeft = kSeamFrames;
        }
        if (s->mSeamLeft > 0)
        {
            const float left01 = static_cast<float>(s->mSeamLeft--) / kSeamFrames;
            const float share = left01 * left01 * (3.0f - 2.0f * left01);
            l += s->mSeam[0] * share;
            r += s->mSeam[1] * share;
        }
        out[i * 2] += l * gainL * fade;
        out[i * 2 + 1] += r * gainR * fade;
        pos += step;
    }
    s->mPos = pos;
    s->mGain[0] = gainL;
    s->mGain[1] = gainR;
    s->mFade = fadeLeft;
}

void MixSample(Sample* s, float* out, int frames)
{
    const u32 total = SampleFrames(s);
    if (!s->mData || !total)
    {
        s->mStatus = SMP_DONE;
        return;
    }
    const bool stereo = (s->mFormat & DIG_F_STEREO_MASK) != 0;
    const bool b16 = (s->mFormat & DIG_F_16BITS_MASK) != 0;
    const int frameBytes = (stereo ? 2 : 1) * (b16 ? 2 : 1);
    const u32 loopStart = SDL_min((u32)SDL_max(s->mLoopStart, 0) / frameBytes, total);
    const u32 loopEnd = s->mLoopEnd < 0 ? total : SDL_min((u32)s->mLoopEnd / frameBytes, total);
    const float vol = s->mVolume / 127.0f * sDriver->mMasterVolume / 127.0f;
    const float left = vol * SDL_min(1.0f, (127 - s->mPan) / 63.5f);
    const float right = vol * SDL_min(1.0f, s->mPan / 63.5f);
    void (*mix)(Sample*, float*, int, u32, u32, float, float);
    if (s->mFade < 0 && s->mGain[0] == left && s->mGain[1] == right)
    {
        mix = stereo ? (b16 ? MixSampleAs<true, true, true> : MixSampleAs<true, false, true>)
                     : (b16 ? MixSampleAs<false, true, true> : MixSampleAs<false, false, true>);
    }
    else
    {
        mix = stereo ? (b16 ? MixSampleAs<true, true, false> : MixSampleAs<true, false, false>)
                     : (b16 ? MixSampleAs<false, true, false> : MixSampleAs<false, false, false>);
    }
    mix(s, out, frames, loopStart, loopEnd, left, right);
}

#if defined(__EMSCRIPTEN__)
// Whether the stream can play: a pending track opens once the page has loaded it.
bool StreamReady(Stream* s)
{
    if (s->mPendingPath.empty())
    {
        return true;
    }
    if (OpenWav(s, s->mPendingPath.c_str()))
    {
        s->mPendingPath.clear();
        s->mPos = SDL_min(s->mPendingMs * s->mRate / 1000.0, (double)s->mTotalFrames);
        return true;
    }
    if (s->mFile)
    {
        fclose(s->mFile);
        s->mFile = NULL;
    }
    return false;
}
#else
bool StreamReady(Stream*)
{
    return true;
}
#endif

void MixStream(Stream* s, float* out, int frames)
{
    const double step = (double)(s->mPlayRate ? s->mPlayRate : s->mRate) / kOutRate;
    const float vol = s->mVolume / 127.0f * sDriver->mMasterVolume / 127.0f;
    for (int i = 0; i < frames; i++)
    {
        float fade;
        if (!FadeStep(&s->mFade, &fade))
        {
            s->mStatus = SMP_DONE;
            return;
        }
        s->mGain = Ramp(s->mGain, vol);
        u32 f = (u32)s->mPos;
        if (f >= s->mTotalFrames)
        {
            if (s->mLoopCount == 1)
            {
                s->mStatus = SMP_DONE;
                return;
            }
            if (s->mLoopCount > 1)
            {
                s->mLoopCount--;
            }
            s->mPos = 0;
            f = 0;
        }
        if (!StreamFrames(s, f))
        {
            s->mStatus = SMP_DONE;
            return;
        }
        const float t = (float)(s->mPos - f);
        const float gain = s->mGain * fade;
        out[i * 2] += (s->mCur[0] * (1 - t) + s->mNext[0] * t) * gain;
        out[i * 2 + 1] += (s->mCur[1] * (1 - t) + s->mNext[1] * t) * gain;
        s->mPos += step;
    }
}

// Sounds at full scale (the frontend's are) sum past it when they overlap. Rather than clipping, the
// mix is turned down for as long as needed, starting kLookahead frames ahead of the peak.
class Limiter
{
  public:
    void Process(float* pMix, int frames)
    {
        const float kCeiling = 0.99f;
        const float release = 1.0f - expf(-1.0f / (0.15f * kOutRate));
        for (int i = 0; i < frames; i++)
        {
            float* p = &pMix[i * 2];
            const float peak = SDL_max(fabsf(p[0]), fabsf(p[1]));
            const int in = mPos;
            mDelay[in * 2] = p[0];
            mDelay[in * 2 + 1] = p[1];
            mLoud -= mNeeded[in] < 1.0f;
            mNeeded[in] = peak > kCeiling ? kCeiling / peak : 1.0f;
            mLoud += mNeeded[in] < 1.0f;
            mPos = (mPos + 1) % kLookahead;
            // A linear ramp down to each gain needed in the lookahead, the oldest frame needing its own.
            float gain = mGain + (1.0f - mGain) * release;
            for (int k = 0; mLoud && k < kLookahead; k++)
            {
                const float needed = mNeeded[(mPos + k) % kLookahead];
                gain = SDL_min(gain, needed + (1.0f - needed) * k / kLookahead);
            }
            mGain = gain;
            p[0] = mDelay[mPos * 2] * gain;
            p[1] = mDelay[mPos * 2 + 1] * gain;
        }
    }

  private:
    static const int kLookahead = 64;
    float mDelay[kLookahead * 2] = {};
    float mNeeded[kLookahead] = {};
    int mPos = 0;
    int mLoud = kLookahead; // entries of mNeeded below 1: without any, the gain only rises
    float mGain = 1.0f;
};

Limiter sLimiter;

// port_MovieSoundOpen's stream, converted to the mix's format and rate.
SDL_AudioStream* sMovieSound;

void MixMovieSound(float* out, int frames)
{
    static std::vector<float> sBuf;
    sBuf.resize((size_t)frames * 2);
    const int got = SDL_GetAudioStreamData(sMovieSound, sBuf.data(), (int)(sBuf.size() * sizeof(float)));
    const float vol = sDriver->mMasterVolume / 127.0f;
    for (int i = 0; i < got / (int)sizeof(float); i++)
    {
        out[i] += sBuf[i] * vol;
    }
}

// The buffer being mixed covers the time since the previous one: a start or stop at that time's point in it.
struct MixWindow
{
    Uint64 mFrom;
    Uint64 mTo;
    int mFrames;

    int Offset(Uint64 ns) const
    {
        if (ns <= mFrom || mTo <= mFrom)
        {
            return 0;
        }
        return (int)SDL_min((ns - mFrom) * mFrames / (mTo - mFrom), (Uint64)mFrames - 1);
    }
};

void MixSampleTimed(Sample* s, float* out, const MixWindow& window)
{
    int start = 0;
    if (s->mStartNs)
    {
        start = window.Offset(s->mStartNs);
        if (sSoundLog.mOn)
        {
            sSoundLog.Played(s, s->mStartNs, window.mTo + (Uint64)start * 1000000000 / kOutRate);
        }
    }
    int stop = window.mFrames;
    if (s->mStopNs)
    {
        stop = window.Offset(s->mStopNs);
        if (stop <= start && s->mStartNs)
        {
            sSoundLog.mLost++;
            s->mStatus = SMP_DONE;
            return;
        }
        stop = SDL_max(stop, start);
    }
    s->mStartNs = 0;
    MixSample(s, out + start * 2, stop - start);
    if (s->mStopNs && s->mStatus == SMP_PLAYING)
    {
        s->mStopNs = 0;
        s->mFade = kRampFrames;
        MixSample(s, out + stop * 2, window.mFrames - stop);
    }
}

Uint64 sMixedUntil;

// reG2-3D (turn 763): the mix held silent and frozen while the loading picture is up (port/src/loading.cpp). The first
// game logic step opens the mission's vocal and the radio station while the world is still baking behind the loading
// picture, so the sound started before the load looked finished; the release ramps the output in over a few ms.
bool sAudioHeld;
float sHoldGain = 1.0f;
const int kHoldRampMs = 25;

// reG2-3D: the weather's own voices (port/src/weather.cpp): a looping WAV (rain) whose volume follows the weather
// and one-shot WAVs (thunder). They belong to this mixer, not to a Driver: the game closes and reopens the driver
// when 3D SOUND is toggled, and a storm must not be cut short by that.
struct WeatherVoice
{
    Stream* mStream = NULL;
    bool mLoop = false;
};
const int kWeatherShots = 4; // reG2-3D
WeatherVoice sWeatherVoices[kWeatherLoops + kWeatherShots]; // the rain's layers, then the thunder shots

void SDLCALL AudioCallback(void*, SDL_AudioStream* stream, int additional, int)
{
    const int frames = additional / (int)(2 * sizeof(float));
    if (frames <= 0)
    {
        return;
    }
    std::vector<float> mix((size_t)frames * 2, 0.0f);
    u32 voices = 0;
    const Uint64 began = SDL_GetTicksNS();
    Uint64 locked = began;
    {
        std::lock_guard<std::recursive_mutex> lock(Lock());
        locked = SDL_GetTicksNS();
        // reG2-3D (turn 763): a held mix leaves every source where it is (sAudioHeld, port_HoldAudio).
        // turn 1136: the first buffer of a hold still plays, down to nothing.
        if (sDriver && (!sAudioHeld || sHoldGain > 0.0f))
        {
            const Uint64 now = SDL_GetTicksNS();
            const MixWindow window = {sMixedUntil ? sMixedUntil : now, now, frames};
            sMixedUntil = now;
            for (Sample* s : sDriver->mSamples)
            {
                if (s->mStatus == SMP_PLAYING)
                {
                    voices++;
                    MixSampleTimed(s, mix.data(), window);
                }
            }
            for (Stream* s : sDriver->mStreams)
            {
                if (s->mStatus == SMP_PLAYING && StreamReady(s))
                {
                    MixStream(s, mix.data(), frames);
                }
            }
            // reG2-3D: the weather's voices (rain loop, thunder shots; port/src/weather.cpp).
            for (WeatherVoice& v : sWeatherVoices)
            {
                if (v.mStream && v.mStream->mStatus == SMP_PLAYING)
                {
                    MixStream(v.mStream, mix.data(), frames);
                }
                if (v.mStream && v.mStream->mStatus != SMP_PLAYING)
                {
                    if (v.mStream->mFile)
                    {
                        fclose(v.mStream->mFile);
                    }
                    delete v.mStream;
                    v.mStream = NULL;
                }
            }
            for (size_t i = 0; i < sDriver->mFadingSamples.size();)
            {
                Sample* s = sDriver->mFadingSamples[i];
                MixSampleTimed(s, mix.data(), window);
                if (s->mStatus == SMP_PLAYING)
                {
                    i++;
                    continue;
                }
                delete s;
                sDriver->mFadingSamples.erase(sDriver->mFadingSamples.begin() + i);
            }
            for (size_t i = 0; i < sDriver->mFadingStreams.size();)
            {
                Stream* s = sDriver->mFadingStreams[i];
                MixStream(s, mix.data(), frames);
                if (s->mStatus == SMP_PLAYING)
                {
                    i++;
                    continue;
                }
                if (s->mFile)
                {
                    fclose(s->mFile);
                }
                delete s;
                sDriver->mFadingStreams.erase(sDriver->mFadingStreams.begin() + i);
            }
            if (sMovieSound)
            {
                MixMovieSound(mix.data(), frames);
            }
            // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): MIXTAPE, the player's own music (port/src/mixtape.cpp): its
            // decoder fills the mix like the game's own streams do
            port_MixMixtape(mix.data(), frames);
        }
    }
    Miles3D_Render(mix.data(), frames);
    float peak = 0;
    for (float v : mix)
    {
        peak = SDL_max(peak, SDL_fabsf(v));
    }
    {
        std::lock_guard<std::recursive_mutex> lock(Lock());
        sMixerStats.callbacks++;
        sMixerStats.frames += (u32)frames;
        sMixerStats.voicesMax = SDL_max(sMixerStats.voicesMax, voices);
        sMixerStats.peak = SDL_max(sMixerStats.peak, peak);
        // reG2-3D (turn 763): the hold and its release ramp (sAudioHeld, port_HoldAudio).
        if (sAudioHeld)
        {
            const float from = sHoldGain;
            for (int i = 0; i < frames; i++)
            {
                const float gain = from * (1.0f - static_cast<float>(i + 1) / static_cast<float>(frames));
                mix[(size_t)i * 2] *= gain;
                mix[(size_t)i * 2 + 1] *= gain;
            }
            sHoldGain = 0.0f;
        }
        else if (sHoldGain < 1.0f)
        {
            const float step = 1.0f / (kOutRate * kHoldRampMs / 1000);
            for (int i = 0; i < frames; i++)
            {
                sHoldGain = SDL_min(1.0f, sHoldGain + step);
                mix[(size_t)i * 2] *= sHoldGain;
                mix[(size_t)i * 2 + 1] *= sHoldGain;
            }
        }
    }
    sLimiter.Process(mix.data(), frames);
    for (float& v : mix)
    {
        v = v > 1.0f ? 1.0f : (v < -1.0f ? -1.0f : v);
    }
    // GTA2_SOUND_MUTE=1: the real device and its timing, for a test nobody is to hear.
    static const bool sMute = SDL_getenv("GTA2_SOUND_MUTE") != NULL;
    if (sMute)
    {
        std::fill(mix.begin(), mix.end(), 0.0f);
    }
    if (sSoundLog.mBuffers)
    {
        sSoundLog.Buffer(began, locked, SDL_GetTicksNS(), frames);
    }
    SDL_PutAudioStreamData(stream, mix.data(), (int)(mix.size() * sizeof(float)));
}

Sample* S(HSAMPLE h)
{
    return reinterpret_cast<Sample*>(h);
}

// Stops the sample at once for the game, while a copy of it plays to the stop's point in the mix, then fades out.
void StopSample(Sample* s)
{
    if (sDriver && s->mStatus == SMP_PLAYING && s->mFade < 0)
    {
        Sample* pCopy = new Sample(*s);
        pCopy->mStopNs = SDL_GetTicksNS();
        sDriver->mFadingSamples.push_back(pCopy);
    }
    s->mStatus = SMP_DONE;
    s->mStartNs = 0;
}

void DropFading()
{
    if (!sDriver)
    {
        return;
    }
    for (Sample* s : sDriver->mFadingSamples)
    {
        delete s;
    }
    for (Stream* s : sDriver->mFadingStreams)
    {
        if (s->mFile)
        {
            fclose(s->mFile);
        }
        delete s;
    }
    sDriver->mFadingSamples.clear();
    sDriver->mFadingStreams.clear();
}

} // namespace

// reG2-3D (turn 1031): see port_platform.hpp
bool port_ApkAsset(const char* name, char* pPath, size_t size)
{
#if defined(__ANDROID__)
    const char* pStorage = SDL_GetAndroidInternalStoragePath();
    if (!pStorage)
    {
        return false;
    }
    std::string flat(name);
    for (char& c : flat)
    {
        c = c == '/' ? '_' : c;
    }
    snprintf(pPath, size, "%s/apk_%s", pStorage, flat.c_str());
    static std::recursive_mutex sMutex;
    static std::map<std::string, bool> sCopied;
    std::lock_guard<std::recursive_mutex> lock(sMutex);
    const auto it = sCopied.find(flat);
    if (it != sCopied.end())
    {
        return it->second;
    }
    size_t bytes = 0;
    void* pData = SDL_LoadFile((std::string("assets/") + name).c_str(), &bytes);
    const bool ok = pData && SDL_SaveFile(pPath, pData, bytes);
    SDL_free(pData);
    sCopied[flat] = ok;
    SDL_Log("APK asset %s: %s", name, ok ? "copied" : "not there");
    return ok;
#else
    (void)name;
    (void)pPath;
    (void)size;
    return false;
#endif
}

namespace
{
// reG2-3D: opens a weather sound by name: the runtime's assets/audio next to the binary first, then the working
// folder's own and its parents (a test profile's cwd is the game folder, not the runtime).
Stream* OpenWeatherWav(const char* name)
{
    if (!name || !*name)
    {
        return NULL;
    }
    char path[PATH_MAX];
    Stream* s = NULL;
    if (port_ApkAsset((std::string("audio/") + name).c_str(), path, sizeof(path)))
    {
        Stream* candidate = new Stream();
        if (OpenWav(candidate, path))
        {
            return candidate;
        }
        if (candidate->mFile)
        {
            fclose(candidate->mFile);
        }
        delete candidate;
    }
    // The asset pack beside the binary (port/3D/asset_pack.hpp): the stream reads its part of the pack.
    {
        long start = 0;
        long bytes = 0;
        if (FILE* pPacked = PortAssetPack::OpenStdio((std::string("audio/") + name).c_str(), &start, &bytes))
        {
            Stream* candidate = new Stream();
            candidate->mFile = pPacked;
            if (ReadWavHead(candidate, start + bytes))
            {
                return candidate;
            }
            fclose(pPacked);
            delete candidate;
        }
    }
    const char* pBase = SDL_GetBasePath();
    const char* prefixes[5] = {NULL, NULL, "assets/audio/", "../assets/audio/", "../../assets/audio/"};
    char basePrefix[PATH_MAX];
    if (pBase && *pBase)
    {
        snprintf(basePrefix, sizeof(basePrefix), "%sassets/audio/", pBase);
        prefixes[0] = basePrefix;
        static char parentPrefix[PATH_MAX];
        snprintf(parentPrefix, sizeof(parentPrefix), "%s../assets/audio/", pBase);
        prefixes[1] = parentPrefix;
    }
    for (int i = 0; i < 5; i++)
    {
        if (!prefixes[i])
        {
            continue;
        }
        snprintf(path, sizeof(path), "%s%s", prefixes[i], name);
        Stream* candidate = new Stream();
        if (OpenWav(candidate, path))
        {
            s = candidate;
            break;
        }
        if (candidate->mFile)
        {
            fclose(candidate->mFile);
        }
        delete candidate;
    }
    if (!s)
    {
        static char sLastMissing[64];
        if (strcmp(sLastMissing, name) != 0)
        {
            snprintf(sLastMissing, sizeof(sLastMissing), "%s", name);
            SDL_Log("weather audio: %s not found under assets/audio", name);
        }
    }
    return s;
}

Stream* St(HSTREAM h)
{
    return reinterpret_cast<Stream*>(h);
}
} // namespace

#define LOCK std::lock_guard<std::recursive_mutex> lock(Lock())

DXDEC void FAR* AILCALL AIL_mem_alloc_lock(U32 size)
{
    return calloc(1, size);
}

DXDEC void AILCALL AIL_mem_free_lock(void FAR* ptr)
{
    // The fading copies of samples may point into it.
    LOCK;
    DropFading();
    free(ptr);
}

DXDEC S32 AILCALL AIL_startup(void)
{
    return SDL_InitSubSystem(SDL_INIT_AUDIO) ? 1 : 0;
}

DXDEC S32 AILCALL AIL_get_preference(U32)
{
    return 0;
}

DXDEC void AILCALL AIL_shutdown(void)
{
}

DXDEC S32 AILCALL AIL_set_preference(U32, S32)
{
    return 0;
}

// Intervals of 1/60 s.
DXDEC void AILCALL AIL_delay(S32 intervals)
{
#if defined(__EMSCRIPTEN__)
    port_WebMarkIdle();
#else
    SDL_Delay((Uint32)(intervals * 1000 / 60));
#endif
}

// The game closes and reopens the driver to switch 3D sound on or off: the SDL device stays open
// (silent while no driver), since reopening it takes a noticeable time.
static SDL_AudioStream* sDevice;

// SDL calls its callback with its device and stream locks held, and the callback takes Lock(): SDL calls that lock a
// running device or its stream come outside Lock(), or the two threads can wait on each other for ever
DXDEC S32 AILCALL AIL_waveOutOpen(HDIGDRIVER FAR* drvr, LPHWAVEOUT FAR*, S32, LPWAVEFORMAT)
{
    std::unique_lock<std::recursive_mutex> lock(Lock());
    if (getenv("GTA2_NO_SOUND") || gPortNoAudio) // the game goes on without sound (a network server's: nobody hears it)
    {
        return -1;
    }
    if (!sDevice)
    {
        const SDL_AudioSpec spec = {SDL_AUDIO_F32, 2, kOutRate};
        sDevice = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, AudioCallback, NULL);
        if (!sDevice)
        {
            SDL_Log("Audio: %s", SDL_GetError());
            return -1;
        }
        SDL_Log("Audio: %s", SDL_GetCurrentAudioDriver());
    }
    else
    {
        SDL_Log("Audio: the driver opened again");
    }
    sDriver = new Driver();
    sDriver->mDevice = sDevice;
    *drvr = reinterpret_cast<HDIGDRIVER>(sDriver);
    lock.unlock();
    SDL_ResumeAudioStreamDevice(sDevice);
    return 0;
}

static bool ResumeDevice()
{
    if (SDL_AudioStreamDevicePaused(sDevice))
    {
        // What was stopped during the pause would fade out now, all at once: a crackle.
        LOCK;
        DropFading();
        sMixedUntil = 0;
    }
    return SDL_ResumeAudioStreamDevice(sDevice);
}

void port_PauseAudio(bool pause)
{
    if (sDevice)
    {
        pause ? SDL_PauseAudioStreamDevice(sDevice) : ResumeDevice();
    }
}

// reG2-3D (turn 763): holds the mix silent and frozen while the loading picture is up (port/src/loading.cpp) — see
// sAudioHeld — and lets it go on with the first game frame after it, the release ramping in.
void port_HoldAudio(bool hold)
{
    std::lock_guard<std::recursive_mutex> lock(Lock());
    if (sAudioHeld == hold)
    {
        return;
    }
    sAudioHeld = hold;
    SDL_Log("Audio: %s", hold ? "mix held for the loading screen" : "mix released with the first game frame");
    if (!hold)
    {
        // The next buffer is the one the sounds start in (the game's starts keep their place in it).
        sMixedUntil = 0;
        // turn 1136: what the game stopped behind the loading picture would fade out now, all at once: a crackle.
        DropFading();
        sHoldGain = 0.0f;
    }
}

// reG2-3D (turn 564): the device stream closed while the process still has its statics, from main() after WinMain.
// SDL_Quit alone left the audio thread calling AudioCallback (and Miles3D_Render's static buffer) as the process
// tore its statics down — a segfault in the audio thread at every other exit (core 3852625). Destroying the stream
// joins the device thread first. The 3D provider's own state stays; no callback can reach it any more.
void port_ShutdownAudio()
{
    SDL_AudioStream* device = NULL;
    {
        LOCK;
        DropFading();
        delete sDriver;
        sDriver = NULL;
        device = sDevice;
        sDevice = NULL;
    }
    if (device)
    {
        SDL_PauseAudioStreamDevice(device);
        SDL_DestroyAudioStream(device);
    }
}

void port_MixerStats(PortMixerStats* pOut)
{
    const bool paused = sDevice && SDL_AudioDevicePaused(SDL_GetAudioStreamDevice(sDevice));
    LOCK;
    sMixerStats.paused = paused;
    sMixerStats.streams = 0;
    for (const Stream* s : sDriver ? sDriver->mStreams : std::vector<Stream*>())
    {
        sMixerStats.streams += s->mStatus == SMP_PLAYING;
    }
    sMixerStats.open = sDevice && sDriver;
    sMixerStats.driver = SDL_GetCurrentAudioDriver();
    *pOut = sMixerStats;
    sMixerStats = PortMixerStats();
}

DXDEC void AILCALL AIL_waveOutClose(HDIGDRIVER)
{
    LOCK;
    SDL_Log("Audio: the driver closed");
    DropFading();
    delete sDriver;
    sDriver = NULL;
}

DXDEC S32 AILCALL AIL_digital_handle_release(HDIGDRIVER)
{
    if (sDriver)
    {
        SDL_PauseAudioStreamDevice(sDriver->mDevice);
    }
    return 1;
}

DXDEC S32 AILCALL AIL_digital_handle_reacquire(HDIGDRIVER)
{
    if (sDriver)
    {
        ResumeDevice();
    }
    return 1;
}

DXDEC HSAMPLE AILCALL AIL_allocate_sample_handle(HDIGDRIVER)
{
    LOCK;
    if (!sDriver)
    {
        return NULL;
    }
    Sample* s = new Sample();
    sDriver->mSamples.push_back(s);
    return reinterpret_cast<HSAMPLE>(s);
}

DXDEC void AILCALL AIL_release_sample_handle(HSAMPLE h)
{
    LOCK;
    if (sDriver && h)
    {
        StopSample(S(h));
        sDriver->mSamples.erase(std::find(sDriver->mSamples.begin(), sDriver->mSamples.end(), S(h)));
        delete S(h);
    }
}

DXDEC void AILCALL AIL_init_sample(HSAMPLE h)
{
    LOCK;
    StopSample(S(h));
    *S(h) = Sample();
}

DXDEC void AILCALL AIL_set_sample_address(HSAMPLE h, void FAR* start, U32 len)
{
    LOCK;
    StopSample(S(h));
    S(h)->mData = static_cast<const u8*>(start);
    S(h)->mLen = len;
    S(h)->mPos = 0;
}

DXDEC void AILCALL AIL_set_sample_type(HSAMPLE h, S32 format, U32 flags)
{
    LOCK;
    S(h)->mFormat = format;
    S(h)->mSigned8 = (flags & DIG_PCM_SIGN) != 0;
}

DXDEC void AILCALL AIL_start_sample(HSAMPLE h)
{
    LOCK;
    StopSample(S(h));
    const Uint64 now = SDL_GetTicksNS();
    if (sSoundLog.mOn)
    {
        sSoundLog.Started(S(h), now);
    }
    S(h)->mPos = 0;
    S(h)->mGain[0] = S(h)->mGain[1] = -1;
    S(h)->mStatus = SMP_PLAYING;
    S(h)->mStartNs = now;
    sMixerStats.starts++;
    sMixerStats.emptyStarts += !S(h)->mData || !S(h)->mLen;
    if (gPortSampleStartHook)
    {
        gPortSampleStartHook(h);
    }
}

DXDEC void AILCALL AIL_end_sample(HSAMPLE h)
{
    LOCK;
    StopSample(S(h));
}

DXDEC void AILCALL AIL_set_sample_playback_rate(HSAMPLE h, S32 playback_rate)
{
    LOCK;
    S(h)->mRate = playback_rate > 0 ? playback_rate : 1;
}

DXDEC void AILCALL AIL_set_sample_volume(HSAMPLE h, S32 volume)
{
    LOCK;
    S(h)->mVolume = SDL_clamp(volume, 0, 127);
}

DXDEC void AILCALL AIL_set_sample_pan(HSAMPLE h, S32 pan)
{
    LOCK;
    S(h)->mPan = SDL_clamp(pan, 0, 127);
}

DXDEC void AILCALL AIL_set_sample_loop_count(HSAMPLE h, S32 loop_count)
{
    LOCK;
    S(h)->mLoopCount = loop_count;
}

DXDEC void AILCALL AIL_set_sample_loop_block(HSAMPLE h, S32 loop_start_offset, S32 loop_end_offset)
{
    LOCK;
    S(h)->mLoopStart = loop_start_offset;
    S(h)->mLoopEnd = loop_end_offset;
}

DXDEC U32 AILCALL AIL_sample_status(HSAMPLE h)
{
    LOCK;
    return h ? S(h)->mStatus : SMP_DONE;
}

DXDEC void AILCALL AIL_set_digital_master_volume(HDIGDRIVER, S32 master_volume)
{
    LOCK;
    if (sDriver)
    {
        sDriver->mMasterVolume = SDL_clamp(master_volume, 0, 127);
    }
    Miles3D_SetMasterVolume(SDL_clamp(master_volume, 0, 127));
}

DXDEC HSTREAM AILCALL AIL_open_stream(HDIGDRIVER, char FAR* filename, S32)
{
    Stream* s = new Stream();
    if (!sDriver || !OpenWav(s, filename))
    {
        if (s->mFile)
        {
            fclose(s->mFile);
            s->mFile = NULL;
        }
#if defined(__EMSCRIPTEN__)
        char real[PATH_MAX];
        if (sDriver && port_WebLoadFile(port_resolve_path(filename, real)))
        {
            s->mPendingPath = filename;
            LOCK;
            sDriver->mStreams.push_back(s);
            return reinterpret_cast<HSTREAM>(s);
        }
#endif
        delete s;
        return NULL;
    }
    LOCK;
    sDriver->mStreams.push_back(s);
    return reinterpret_cast<HSTREAM>(s);
}

DXDEC void AILCALL AIL_close_stream(HSTREAM h)
{
    LOCK;
    if (sDriver && h)
    {
        sDriver->mStreams.erase(std::find(sDriver->mStreams.begin(), sDriver->mStreams.end(), St(h)));
        if (St(h)->mStatus == SMP_PLAYING && St(h)->mFile)
        {
            St(h)->mFade = kRampFrames;
            sDriver->mFadingStreams.push_back(St(h));
            return;
        }
        if (St(h)->mFile)
        {
            fclose(St(h)->mFile);
        }
        delete St(h);
    }
}

DXDEC void AILCALL AIL_start_stream(HSTREAM h)
{
    LOCK;
    St(h)->mPos = 0;
    St(h)->mGain = -1;
    St(h)->mCurFrame = UINT_MAX;
    St(h)->mStatus = SMP_PLAYING;
}

DXDEC void AILCALL AIL_set_stream_volume(HSTREAM h, S32 volume)
{
    LOCK;
    St(h)->mVolume = SDL_clamp(volume, 0, 127);
}

DXDEC S32 AILCALL AIL_stream_volume(HSTREAM h)
{
    LOCK;
    return St(h)->mVolume;
}

DXDEC void AILCALL AIL_set_stream_playback_rate(HSTREAM h, S32 rate)
{
    LOCK;
    St(h)->mPlayRate = rate;
}

DXDEC S32 AILCALL AIL_stream_playback_rate(HSTREAM h)
{
    LOCK;
    return St(h)->mPlayRate ? St(h)->mPlayRate : St(h)->mRate;
}

DXDEC void AILCALL AIL_set_stream_loop_count(HSTREAM h, S32 count)
{
    LOCK;
    St(h)->mLoopCount = count;
}

DXDEC S32 AILCALL AIL_stream_status(HSTREAM h)
{
    LOCK;
    return h ? (S32)St(h)->mStatus : SMP_DONE;
}

DXDEC void AILCALL AIL_set_stream_ms_position(HSTREAM h, S32 milliseconds)
{
    LOCK;
    Stream* s = St(h);
#if defined(__EMSCRIPTEN__)
    s->mPendingMs = milliseconds;
#endif
    s->mPos = SDL_min((double)milliseconds * s->mRate / 1000.0, (double)s->mTotalFrames);
    s->mCurFrame = UINT_MAX;
}

DXDEC void AILCALL AIL_stream_ms_position(HSTREAM h, S32 FAR* total_milliseconds, S32 FAR* current_milliseconds)
{
    LOCK;
    Stream* s = St(h);
    if (total_milliseconds)
    {
        *total_milliseconds = (S32)((long long)s->mTotalFrames * 1000 / s->mRate);
    }
    if (current_milliseconds)
    {
        *current_milliseconds = (S32)(s->mPos * 1000 / s->mRate);
    }
}

// reG2-3D: the weather's sounds (port/src/weather.cpp): looping WAVs whose volumes follow the rain, and one-shot
// WAVs for the thunder claps (the weather's own voices; they outlive the driver closing and reopening).
bool port_WeatherLoop(int layer, const char* name, int volume)
{
    if (layer < 0 || layer >= kWeatherLoops)
    {
        return false;
    }
    std::lock_guard<std::recursive_mutex> lock(Lock());
    WeatherVoice& v = sWeatherVoices[layer];
    if (volume <= 0)
    {
        if (v.mStream && v.mStream->mFade < 0)
        {
            v.mStream->mFade = kRampFrames; // fades out, then the callback frees it
        }
        return true;
    }
    if (!sDriver)
    {
        return false;
    }
    if (!v.mStream)
    {
        v.mStream = OpenWeatherWav(name);
        if (!v.mStream)
        {
            return false;
        }
        SDL_Log("weather audio: %s loop opened", name);
        v.mLoop = true;
        v.mStream->mLoopCount = 0; // for ever
        v.mStream->mStatus = SMP_PLAYING;
        v.mStream->mGain = -1;
        // Turn 1034: from somewhere inside the loop, so that no two showers begin the same way.
        v.mStream->mPos = v.mStream->mTotalFrames ? (double)(SDL_GetTicksNS() / 1000 % v.mStream->mTotalFrames) : 0;
        v.mStream->mCurFrame = UINT_MAX;
    }
    v.mStream->mFade = -1;
    v.mStream->mVolume = SDL_clamp(volume, 0, 127);
    return true;
}

bool port_WeatherPlay(const char* name, int volume)
{
    std::lock_guard<std::recursive_mutex> lock(Lock());
    if (!sDriver || volume <= 0)
    {
        return false;
    }
    Stream* s = OpenWeatherWav(name);
    if (!s)
    {
        return false;
    }
    SDL_Log("weather audio: %s at volume %d", name, volume);
    s->mLoopCount = 1;
    s->mVolume = SDL_clamp(volume, 0, 127);
    s->mStatus = SMP_PLAYING;
    s->mGain = -1;
    s->mPos = 0;
    s->mCurFrame = UINT_MAX;
    s->mFade = -1;
    int slot = kWeatherLoops;
    for (int i = kWeatherLoops; i < kWeatherLoops + kWeatherShots; i++)
    {
        if (!sWeatherVoices[i].mStream)
        {
            slot = i;
            break;
        }
    }
    WeatherVoice& v = sWeatherVoices[slot];
    if (v.mStream)
    {
        if (v.mStream->mFile)
        {
            fclose(v.mStream->mFile);
        }
        delete v.mStream;
    }
    v.mStream = s;
    v.mLoop = false;
    return true;
}

bool port_MovieSoundOpen(int rate, int channels)
{
    LOCK;
    port_MovieSoundClose();
    if (!sDriver)
    {
        return false;
    }
    const SDL_AudioSpec src = {SDL_AUDIO_S16, channels, rate};
    const SDL_AudioSpec dst = {SDL_AUDIO_F32, 2, kOutRate};
    sMovieSound = SDL_CreateAudioStream(&src, &dst);
    if (!sMovieSound)
    {
        SDL_Log("Movie sound: %s", SDL_GetError());
    }
    return sMovieSound != NULL;
}

void port_MovieSoundQueue(const void* pPcm, int bytes)
{
    LOCK;
    if (sMovieSound)
    {
        SDL_PutAudioStreamData(sMovieSound, pPcm, bytes);
    }
}

void port_MovieSoundClose()
{
    LOCK;
    SDL_DestroyAudioStream(sMovieSound);
    sMovieSound = NULL;
}
