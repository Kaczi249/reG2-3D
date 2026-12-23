// MIXTAPE: the player's own music as a radio station (mixtape.hpp).
#include "mixtape.hpp"

#if defined(GTA2_PORT)

#include "Car.hpp"
#include "Game.hpp"
#include "enums.hpp"
#include "Ped.hpp"
#include "Player.hpp"
#include "registry.hpp"
#include "root_sound.hpp"
#include "sound_obj.hpp"
#include <SDL3/SDL.h>
#include <math.h>
#include <mutex>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include <algorithm>

typedef unsigned long long MixU64;

// The decoders' implementations, in this one translation unit (port/include/3rdParty/media/README.md).
#define DR_MP3_IMPLEMENTATION
#include "3rdParty/media/dr_mp3.h"
#define DR_FLAC_IMPLEMENTATION
#include "3rdParty/media/dr_flac.h"
#define DR_WAV_IMPLEMENTATION
#include "3rdParty/media/dr_wav.h"
// stb_vorbis.c is compiled as C of its own (port/CMakeLists.txt): only its declarations here.
#define STB_VORBIS_HEADER_ONLY
#include "3rdParty/media/stb_vorbis.c"

namespace PortMixtape
{
namespace
{
const f32 kOutRate = 44100.0f; // the mixer's rate (compat/src/miles3d.hpp Miles3D_kRate)
const u32 kTickMs = 33;        // the virtual play head: this much of game time per logic tick
const s32 kUnknownMs = 180000; // a track whose length could not be read counts as three minutes
const s32 kMaxAlbums = 64;

// REG2_3D_MIXTAPEDBG=1: the library, the playlist and the station's changes.
const bool sDbg = getenv("REG2_3D_MIXTAPEDBG") != NULL;

enum Kind
{
    kNone,
    kMp3,
    kFlac,
    kWav,
    kOgg,
};

Kind KindOf(const std::string& path)
{
    const size_t dot = path.find_last_of('.');
    if (dot == std::string::npos)
    {
        return kNone;
    }
    std::string e = path.substr(dot + 1);
    for (char& c : e)
    {
        c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    }
    if (e == "mp3")
    {
        return kMp3;
    }
    if (e == "flac")
    {
        return kFlac;
    }
    if (e == "wav")
    {
        return kWav;
    }
    return e == "ogg" || e == "oga" ? kOgg : kNone;
}

std::string BaseName(const std::string& path)
{
    const size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

std::string Stem(const std::string& name)
{
    const size_t dot = name.find_last_of('.');
    return dot == std::string::npos ? name : name.substr(0, dot);
}

// UTF-8 (a file's name) to wchar_t (2 bytes in this build): outside the BMP a '?'.
void ToWide(const std::string& in, wchar_t* pOut, size_t max)
{
    size_t o = 0;
    for (size_t i = 0; i < in.size() && o + 1 < max;)
    {
        const unsigned char c = static_cast<unsigned char>(in[i]);
        u32 cp;
        size_t len;
        if (c < 0x80)
        {
            cp = c, len = 1;
        }
        else if ((c & 0xE0) == 0xC0)
        {
            cp = c & 0x1F, len = 2;
        }
        else if ((c & 0xF0) == 0xE0)
        {
            cp = c & 0x0F, len = 3;
        }
        else if ((c & 0xF8) == 0xF0)
        {
            cp = 0xFFFD, len = 4;
        }
        else
        {
            cp = 0xFFFD, len = 1;
        }
        if (len > 1)
        {
            if (i + len > in.size())
            {
                cp = 0xFFFD, len = 1;
            }
            else
            {
                for (size_t k = 1; k < len && cp != 0xFFFD; k++)
                {
                    cp = (cp << 6) | (static_cast<unsigned char>(in[i + k]) & 0x3F);
                }
            }
        }
        pOut[o++] = static_cast<wchar_t>(cp);
        i += len;
    }
    pOut[o] = 0;
}

// For the debug log: the label's bytes (the build's wchar_t is 2 bytes, C's %ls wants 4).
const char* Narrow(const wchar_t* pText)
{
    static char sOut[256];
    size_t o = 0;
    for (; pText && *pText && o + 2 < sizeof(sOut); pText++)
    {
        const u32 cp = static_cast<u32>(*pText);
        if (cp < 0x80)
        {
            sOut[o++] = static_cast<char>(cp);
        }
        else if (cp < 0x800)
        {
            sOut[o++] = static_cast<char>(0xC0 | (cp >> 6));
            sOut[o++] = static_cast<char>(0x80 | (cp & 0x3F));
        }
        else
        {
            sOut[o++] = static_cast<char>(0xE0 | (cp >> 12));
            sOut[o++] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            sOut[o++] = static_cast<char>(0x80 | (cp & 0x3F));
        }
    }
    sOut[o] = 0;
    return sOut;
}

// ---- the library --------------------------------------------------------------------------------------------------
struct Track
{
    std::string mPath;
    std::string mName; // the file's name without its extension
};

struct Album
{
    std::string mRel; // its place under media/
    std::string mName;
    std::vector<Track> mTracks;
};

std::vector<Album> sAlbums;
bool sScanned;

SDL_EnumerationResult SDLCALL EnumEntry(void* pUser, const char* pDir, const char* pName)
{
    static_cast<std::vector<std::string>*>(pUser)->push_back(pName);
    return SDL_ENUM_CONTINUE;
}

std::vector<std::string> ListDir(const std::string& dir)
{
    std::vector<std::string> names;
    SDL_EnumerateDirectory(dir.c_str(), EnumEntry, &names);
    std::sort(names.begin(), names.end());
    return names;
}

bool IsDir(const std::string& path)
{
    SDL_PathInfo info;
    return SDL_GetPathInfo(path.c_str(), &info) && info.type == SDL_PATHTYPE_DIRECTORY;
}

// A .m3u in an album's folder: its lines, comments and blanks skipped, each made a path under that folder.
std::vector<std::string> PlaylistEntries(const std::string& folder, const std::string& name)
{
    std::vector<std::string> out;
    const std::string path = folder + "/" + name;
    FILE* f = fopen(path.c_str(), "rb");
    if (!f)
    {
        return out;
    }
    char line[1024];
    while (fgets(line, sizeof(line), f))
    {
        char* p = line;
        while (*p == ' ' || *p == '\t')
        {
            p++;
        }
        size_t len = strlen(p);
        while (len && (p[len - 1] == '\n' || p[len - 1] == '\r' || p[len - 1] == ' ' || p[len - 1] == '\t'))
        {
            p[--len] = 0;
        }
        if (!len || p[0] == '#')
        {
            continue;
        }
        std::string rel = p;
        for (char& c : rel)
        {
            if (c == '\\')
            {
                c = '/';
            }
        }
        out.push_back(folder + "/" + rel);
    }
    fclose(f);
    return out;
}

bool FileExists(const std::string& path)
{
    SDL_PathInfo info;
    return SDL_GetPathInfo(path.c_str(), &info) && info.type == SDL_PATHTYPE_FILE;
}

void ScanDir(const std::string& folder, const std::string& rel, s32 depth)
{
    const std::vector<std::string> names = ListDir(folder);
    std::vector<std::string> audio;
    std::vector<std::string> playlists;
    for (const std::string& n : names)
    {
        if (n.empty() || n[0] == '.')
        {
            continue;
        }
        const std::string lower = [&] {
            std::string s = n;
            for (char& c : s)
            {
                c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
            }
            return s;
        }();
        const bool m3u = lower.size() > 4 && (lower.compare(lower.size() - 4, 4, ".m3u") == 0);
        const bool m3u8 = lower.size() > 5 && (lower.compare(lower.size() - 5, 5, ".m3u8") == 0);
        if (m3u || m3u8)
        {
            playlists.push_back(n);
        }
        else if (KindOf(n) != kNone)
        {
            audio.push_back(n);
        }
    }
    if (!audio.empty() || !playlists.empty())
    {
        Album album;
        album.mRel = rel;
        album.mName = BaseName(rel);
        if (album.mName.empty())
        {
            album.mName = "MIXTAPE";
        }
        std::vector<std::string> taken;
        for (const std::string& pl : playlists)
        {
            for (const std::string& path : PlaylistEntries(folder, pl))
            {
                const std::string name = BaseName(path);
                if (KindOf(path) == kNone || !FileExists(path) || std::find(taken.begin(), taken.end(), name) != taken.end())
                {
                    continue;
                }
                taken.push_back(name);
                album.mTracks.push_back({path, Stem(name)});
            }
        }
        for (const std::string& n : audio) // sorted by ListDir
        {
            if (std::find(taken.begin(), taken.end(), n) != taken.end())
            {
                continue;
            }
            album.mTracks.push_back({folder + "/" + n, Stem(n)});
        }
        if (!album.mTracks.empty() && static_cast<s32>(sAlbums.size()) < kMaxAlbums)
        {
            sAlbums.push_back(album);
        }
    }
    if (depth >= 4)
    {
        return;
    }
    for (const std::string& n : names)
    {
        if (n.empty() || n[0] == '.')
        {
            continue;
        }
        const std::string path = folder + "/" + n;
        if (IsDir(path))
        {
            ScanDir(path, rel.empty() ? n : rel + "/" + n, depth + 1);
        }
    }
}

void Scan()
{
    if (sScanned)
    {
        return;
    }
    sScanned = true;
    sAlbums.clear();
    std::string root = "media";
    if (!IsDir(root))
    {
        const char* pBase = SDL_GetBasePath();
        if (pBase && *pBase)
        {
            root = std::string(pBase) + "media";
        }
    }
    if (IsDir(root))
    {
        ScanDir(root, "", 0);
    }
    if (sDbg)
    {
        fprintf(stderr, "[mixtape] %d album(s) under %s\n", static_cast<s32>(sAlbums.size()), root.c_str());
        for (const Album& a : sAlbums)
        {
            fprintf(stderr, "[mixtape]   %s: %d track(s)\n", a.mRel.c_str(), static_cast<s32>(a.mTracks.size()));
        }
    }
}

// ---- decoders -----------------------------------------------------------------------------------------------------
struct Decoder
{
    Kind mKind = kNone;
    drmp3 mMp3;
    drflac* pFlac = NULL;
    drwav mWav;
    stb_vorbis* pOgg = NULL;
    s32 mRate = 44100;
    s32 mChannels = 2;
};

void CloseDecoder(Decoder* d);

Decoder* OpenDecoder(const std::string& path)
{
    const Kind kind = KindOf(path);
    if (kind == kNone)
    {
        return NULL;
    }
    Decoder* d = new Decoder();
    d->mKind = kind;
    bool ok = false;
    switch (kind)
    {
        case kMp3:
            ok = drmp3_init_file(&d->mMp3, path.c_str(), NULL);
            if (ok)
            {
                d->mRate = static_cast<s32>(d->mMp3.sampleRate);
                d->mChannels = d->mMp3.channels;
            }
            break;
        case kFlac:
            d->pFlac = drflac_open_file(path.c_str(), NULL);
            ok = d->pFlac != NULL;
            if (ok)
            {
                d->mRate = static_cast<s32>(d->pFlac->sampleRate);
                d->mChannels = d->pFlac->channels;
            }
            break;
        case kWav:
            ok = drwav_init_file(&d->mWav, path.c_str(), NULL);
            if (ok)
            {
                d->mRate = static_cast<s32>(d->mWav.sampleRate);
                d->mChannels = d->mWav.channels;
            }
            break;
        case kOgg:
        {
            int err = 0;
            d->pOgg = stb_vorbis_open_filename(path.c_str(), &err, NULL);
            ok = d->pOgg != NULL;
            if (ok)
            {
                const stb_vorbis_info info = stb_vorbis_get_info(d->pOgg);
                d->mRate = static_cast<s32>(info.sample_rate);
                d->mChannels = std::min(info.channels, 2); // the library mixes a surround song down to these
            }
            break;
        }
        default:
            break;
    }
    if (!ok) // the failed open has closed the file itself
    {
        delete d;
        return NULL;
    }
    if (d->mRate <= 0 || d->mChannels <= 0)
    {
        CloseDecoder(d);
        return NULL;
    }
    return d;
}

void CloseDecoder(Decoder* d)
{
    if (!d)
    {
        return;
    }
    switch (d->mKind)
    {
        case kMp3:
            drmp3_uninit(&d->mMp3);
            break;
        case kFlac:
            drflac_close(d->pFlac);
            break;
        case kWav:
            drwav_uninit(&d->mWav);
            break;
        case kOgg:
            stb_vorbis_close(d->pOgg);
            break;
        default:
            break;
    }
    delete d;
}

MixU64 LengthFrames(Decoder* d)
{
    switch (d->mKind)
    {
        case kMp3:
            return drmp3_get_pcm_frame_count(&d->mMp3);
        case kFlac:
            return d->pFlac->totalPCMFrameCount;
        case kWav:
        {
            drwav_uint64 length = 0;
            return drwav_get_length_in_pcm_frames(&d->mWav, &length) == DRWAV_SUCCESS ? static_cast<MixU64>(length) : 0;
        }
        case kOgg:
            return static_cast<MixU64>(stb_vorbis_stream_length_in_samples(d->pOgg));
        default:
            return 0;
    }
}

s32 ReadS16(Decoder* d, s16* pOut, s32 frames)
{
    switch (d->mKind)
    {
        case kMp3:
            return static_cast<s32>(drmp3_read_pcm_frames_s16(&d->mMp3, static_cast<drmp3_uint64>(frames), pOut));
        case kFlac:
            return static_cast<s32>(drflac_read_pcm_frames_s16(d->pFlac, static_cast<drflac_uint64>(frames), pOut));
        case kWav:
            return static_cast<s32>(drwav_read_pcm_frames_s16(&d->mWav, static_cast<drwav_uint64>(frames), pOut));
        case kOgg:
        {
            const int got = stb_vorbis_get_samples_short_interleaved(d->pOgg, d->mChannels, pOut, frames * d->mChannels);
            return got > 0 ? static_cast<s32>(got) : 0;
        }
        default:
            return 0;
    }
}

void SeekMs(Decoder* d, MixU64 ms, MixU64 lengthMs)
{
    const MixU64 frame = ms * static_cast<MixU64>(d->mRate) / 1000u;
    switch (d->mKind)
    {
        case kMp3:
        {
            // To the same part of the file, near enough: an exact seek decodes the whole song up to there, 2 s for an
            // hour of music. The decoder gets going within 16 frames, which must follow.
            const MixU64 at = std::min(ms, lengthMs > 1000u ? lengthMs - 1000u : 0u);
            const MixU64 start = d->mMp3.streamStartOffset;
            drmp3_seek_point point = {start + (d->mMp3.streamLength - start) * at / lengthMs, frame, 16, 0};
            drmp3_bind_seek_table(&d->mMp3, 1, &point);
            drmp3_seek_to_pcm_frame(&d->mMp3, frame);
            drmp3_bind_seek_table(&d->mMp3, 0, NULL);
            break;
        }
        case kFlac:
            drflac_seek_to_pcm_frame(d->pFlac, frame);
            break;
        case kWav:
            drwav_seek_to_pcm_frame(&d->mWav, frame);
            break;
        case kOgg:
            stb_vorbis_seek(d->pOgg, static_cast<unsigned int>(frame));
            break;
        default:
            break;
    }
}

// A track's length in ms, from the file's own headers (0 when it cannot be read).
s32 ProbeMs(const std::string& path)
{
    Decoder* d = OpenDecoder(path);
    if (!d)
    {
        return 0;
    }
    const MixU64 frames = LengthFrames(d);
    const s32 ms = d->mRate > 0 ? static_cast<s32>(frames * 1000u / static_cast<MixU64>(d->mRate)) : 0;
    CloseDecoder(d);
    return ms;
}

// ---- the playlist -------------------------------------------------------------------------------------------------
struct Entry
{
    s32 mAlbum;
    s32 mTrack;
};

std::vector<Entry> sList;
std::vector<s32> sLenMs; // 0 = not probed yet
s32 sPos;
s32 sSource = -1; // -1 all albums
bool sShuffle;
// RADIO OFF (port_radio_off): a station of its own after MIXTAPE — the radio's off position at the bottom of the dial
bool sOffAllowed;
u32 sRng = 0x9E3779B9u;

u32 NextRand()
{
    sRng = sRng * 1664525u + 1013904223u;
    return sRng >> 8;
}

const std::string& PathOf(s32 listIndex)
{
    const Entry& e = sList[listIndex];
    return sAlbums[e.mAlbum].mTracks[e.mTrack].mPath;
}

s32 SongLenMs(s32 listIndex)
{
    if (listIndex < 0 || listIndex >= static_cast<s32>(sList.size()))
    {
        return kUnknownMs;
    }
    if (!sLenMs[listIndex])
    {
        const s32 ms = ProbeMs(PathOf(listIndex));
        sLenMs[listIndex] = ms > 0 ? ms : kUnknownMs;
    }
    return sLenMs[listIndex];
}

void BuildList()
{
    sList.clear();
    sLenMs.clear();
    sPos = 0;
    if (sAlbums.empty())
    {
        return;
    }
    for (s32 a = 0; a < static_cast<s32>(sAlbums.size()); a++)
    {
        if (sSource >= 0 && a != sSource)
        {
            continue;
        }
        for (s32 t = 0; t < static_cast<s32>(sAlbums[a].mTracks.size()); t++)
        {
            sList.push_back({a, t});
        }
    }
    if (sShuffle && sList.size() > 1)
    {
        sRng = static_cast<u32>(SDL_GetTicksNS()) | 1u;
        for (size_t i = sList.size() - 1; i > 0; i--)
        {
            const size_t j = NextRand() % (i + 1);
            std::swap(sList[i], sList[j]);
        }
    }
    sLenMs.assign(sList.size(), 0);
    if (sDbg)
    {
        fprintf(stderr, "[mixtape] playlist: %d track(s), source %d, shuffle %d\n", static_cast<s32>(sList.size()), sSource,
                sShuffle ? 1 : 0);
    }
}

void ReadOptions()
{
    sSource = gRegistry.Get_Screen_Setting("port_mixtape_source", -1);
    if (sSource >= static_cast<s32>(sAlbums.size()))
    {
        sSource = -1;
    }
    sShuffle = gRegistry.Get_Screen_Setting("port_mixtape_shuffle", 0) != 0;
    sOffAllowed = gRegistry.Get_Screen_Setting("port_radio_off", 1) != 0;
}

// ---- the play head and the player ---------------------------------------------------------------------------------
std::mutex sLock;       // the audio thread's Mix against the logic thread
bool sTestForce;        // REG2_3D_MIXTAPETEST: the harness's pretend radio car
s32 sTick;               // logic ticks since Start: the station's game time
u32 sPosMs;              // the head: song sPos, sPosMs into it, when the tick was sAtTick
s32 sAtTick;
bool sMixOn;             // MIXTAPE is the tuned station (the game's own station is muted)
bool sOff;               // RADIO OFF: the game's station muted, no music (only one of the two is ever set)
bool sKeyRequest;        // the change the game holds was asked for by the player (not its automatic seek)
// Audible state (the logic thread owns it, Mix reads what sLock lets it):
bool sListening;
bool sEnded;
Decoder* sDec;
float sVolume;    // target gain (CDVol / 127, 0 while paused)
float sGain;      // the gain being ramped (no clicks on a change)
// What the audio thread reads: the decoded frames queued and the head's place in them.
std::vector<s16> sQueue;
double sQueuePos;
MixU64 sDecFrames; // out-rate frames played of the open song (its position at the stop)

void AdvanceHead()
{
    if (sList.empty())
    {
        return;
    }
    MixU64 ms = sPosMs + static_cast<MixU64>(sTick - sAtTick) * kTickMs;
    for (s32 guard = 0; guard < 10000 && ms >= static_cast<MixU64>(SongLenMs(sPos)); guard++)
    {
        ms -= static_cast<MixU64>(SongLenMs(sPos));
        sPos = (sPos + 1) % static_cast<s32>(sList.size());
    }
    sPosMs = static_cast<u32>(ms);
    sAtTick = sTick;
}

// Opens the decoder for the current entry at the head's position. Called with sLock held.
bool OpenAtHead()
{
    sDec = NULL;
    sEnded = false;
    sQueue.clear();
    sQueuePos = 0.0;
    sDecFrames = 0;
    for (s32 tries = 0; tries < static_cast<s32>(sList.size()); tries++)
    {
        Decoder* d = OpenDecoder(PathOf(sPos));
        if (d)
        {
            if (sPosMs)
            {
                SeekMs(d, sPosMs, static_cast<MixU64>(SongLenMs(sPos)));
            }
            sDec = d;
            return true;
        }
        sPos = (sPos + 1) % static_cast<s32>(sList.size());
        sPosMs = 0;
    }
    return false;
}

// Leaves the song and opens the next one. Called with sLock held.
void NextSong(bool audible)
{
    if (sList.empty())
    {
        return;
    }
    sPos = (sPos + 1) % static_cast<s32>(sList.size());
    sPosMs = 0;
    sAtTick = sTick;
    CloseDecoder(sDec);
    sDec = NULL;
    if (audible)
    {
        if (!OpenAtHead())
        {
            sListening = false;
        }
    }
}

// Starts or stops playing on the audio thread's side. Called with sLock held.
void ListenLocked(bool on)
{
    if (on == sListening)
    {
        return;
    }
    if (on)
    {
        AdvanceHead();
        if (!sList.empty() && OpenAtHead())
        {
            sListening = true;
            sGain = 0.0f;
        }
    }
    else
    {
        if (sDec)
        {
            sPosMs += static_cast<u32>(sDecFrames * 1000u / static_cast<MixU64>(kOutRate));
            sAtTick = sTick;
        }
        CloseDecoder(sDec);
        sDec = NULL;
        sQueue.clear();
        sListening = false;
    }
}

// The audio thread's read: decodes more frames into the queue, dropping the ones played.
bool FillQueue()
{
    if (!sDec)
    {
        return false;
    }
    const s32 ch = sDec->mChannels;
    const s32 drop = static_cast<s32>(sQueuePos);
    if (drop > 0)
    {
        const size_t have = sQueue.size() / static_cast<size_t>(ch);
        const size_t n = static_cast<size_t>(drop) < have ? static_cast<size_t>(drop) : have;
        sQueue.erase(sQueue.begin(), sQueue.begin() + static_cast<ptrdiff_t>(n * static_cast<size_t>(ch)));
        sQueuePos -= static_cast<double>(n);
    }
    s16 tmp[2048 * 2];
    const s32 want = static_cast<s32>(sizeof(tmp) / sizeof(tmp[0])) / ch; // a surround song gives all its channels
    const s32 got = ReadS16(sDec, tmp, want);
    if (got <= 0)
    {
        return false;
    }
    sQueue.insert(sQueue.end(), tmp, tmp + static_cast<size_t>(got * ch));
    return true;
}
} // namespace

void OnStationKey()
{
    sKeyRequest = true;
}

bool StationChange(sound_obj* p)
{
    if (!p)
    {
        return false;
    }
    const bool have = Available();
    const bool offOk = sOffAllowed;
    if (!have && !offOk)
    {
        return false;
    }
    const bool key = sKeyRequest;
    sKeyRequest = false;
    const bool next = p->MixtapeMode() == 1; // 1: the next station, 2: the previous one
    if (sOff)
    {
        if (!key)
        {
            return false; // the game's automatic seek: it re-tunes its muted station, the radio stays off
        }
        // The key was pressed with the radio off: back on, MIXTAPE before it when going backwards, else the first
        // station in that direction (the game's own cycle).
        const u8 old = p->MixtapeSlot();
        sOff = false;
        if (!next && have)
        {
            p->MixtapeSlot() = old < 5 ? old : 0;
            p->MixtapeMode() = 0;
            sMixOn = true;
            if (sDbg)
            {
                fprintf(stderr, "[mixtape] on: before RADIO OFF\n");
            }
            return true;
        }
        p->MixtapeSlot() = next ? 4 : 0;
        p->SelectBestRadioEmitter();
        if (p->MixtapeSlot() == (next ? 4 : 0)) // nothing receivable: stay off, the slot as it was
        {
            p->MixtapeSlot() = old;
            sOff = true;
        }
        if (sDbg)
        {
            fprintf(stderr, "[mixtape] off: back on at station slot %d (%s)\n", static_cast<s32>(p->MixtapeSlot()),
                    next ? "next" : "previous");
        }
        return true;
    }
    if (sMixOn)
    {
        if (!key)
        {
            return false; // the game's automatic seek: it re-tunes its muted station, MIXTAPE stays on
        }
        if (next && offOk)
        {
            // The next station after MIXTAPE: RADIO OFF (port_radio_off)
            sMixOn = false;
            sOff = true;
            p->MixtapeMode() = 0;
            if (sDbg)
            {
                fprintf(stderr, "[mixtape] RADIO OFF after MIXTAPE\n");
            }
            return true;
        }
        // The key was pressed while on MIXTAPE: leave it, the first station in the asked direction.
        sMixOn = false;
        p->MixtapeSlot() = next ? 4 : 0;
        p->SelectBestRadioEmitter();
        if (sDbg)
        {
            fprintf(stderr, "[mixtape] off: station slot %d\n", static_cast<s32>(p->MixtapeSlot()));
        }
        return true;
    }
    if (!key || p->MixtapeSlot() >= 5)
    {
        return false;
    }
    const u8 old = p->MixtapeSlot();
    p->SelectBestRadioEmitter();
    const u8 now = p->MixtapeSlot();
    // Stepped past the last station (next) or before the first (previous): MIXTAPE's place in the cycle (RADIO OFF's
    // when there is no music, or before the first station, where the dial's cycle puts it). The station skipped over
    // stays the muted one, as it was.
    const bool wrapped = now >= 5 || (next ? now <= old : now >= old);
    if (wrapped)
    {
        p->MixtapeSlot() = old;
        p->MixtapeMode() = 0;
        if ((next && have) || (!next && !offOk && have))
        {
            sMixOn = true;
            if (sDbg)
            {
                fprintf(stderr, "[mixtape] on: after station slot %d (%s)\n", static_cast<s32>(old), next ? "next" : "previous");
            }
        }
        else
        {
            sOff = true;
            if (sDbg)
            {
                fprintf(stderr, "[mixtape] RADIO OFF (%s station slot %d)\n", next ? "after" : "before",
                        static_cast<s32>(old));
            }
        }
    }
    return true;
}

// REG2_3D_MIXTAPETEST / REG2_3D_RADIOTEST: the headless tests' pretend radio car.
void PretendRadioCar(bool on)
{
    sTestForce = on;
}

void Tick(bool inRadioCar, s32 slot, bool paused, u8 cdVol)
{
    sTick++;
    if (sTestForce)
    {
        inRadioCar = true;
        if (slot >= 5)
        {
            slot = 0;
        }
    }
    if (sOff && !sOffAllowed) // TURN RADIO OFF switched off: the station plays again
    {
        sOff = false;
    }
    if (!sMixOn && !sListening)
    {
        if (!inRadioCar)
        {
            sKeyRequest = false;
        }
        return;
    }
    if (!inRadioCar)
    {
        sMixOn = false;
    }
    const bool tuned = sMixOn && inRadioCar && slot < 5;
    std::lock_guard<std::mutex> lock(sLock);
    if (!tuned)
    {
        ListenLocked(false);
        sKeyRequest = false;
        return;
    }
    if (sListening && sEnded)
    {
        NextSong(true);
    }
    sVolume = paused ? 0.0f : static_cast<float>(cdVol) / 127.0f;
    if (!sListening)
    {
        ListenLocked(true);
    }
    sKeyRequest = false;
}

void EnterCar(void* pCar)
{
    Car* pC = static_cast<Car*>(pCar);
    sMixOn = pC && pC->mEmitterStatus == kCarStation && Available();
    sOff = pC && pC->mEmitterStatus == kCarOff && sOffAllowed;
    if (sDbg && sMixOn)
    {
        fprintf(stderr, "[mixtape] the car remembers MIXTAPE\n");
    }
    if (sDbg && sOff)
    {
        fprintf(stderr, "[mixtape] the car remembers RADIO OFF\n");
    }
}

void Start()
{
    {
        std::lock_guard<std::mutex> lock(sLock);
        ListenLocked(false);
    }
    sMixOn = false;
    sOff = false;
    sKeyRequest = false;
    sTick = 0;
    sPosMs = 0;
    sAtTick = 0;
    Scan();
    ReadOptions();
    BuildList();
}

void Reset()
{
    {
        std::lock_guard<std::mutex> lock(sLock);
        ListenLocked(false);
    }
    sMixOn = false;
    sOff = false;
    sKeyRequest = false;
    sTick = 0;
    sPosMs = 0;
    sAtTick = 0;
    sTestForce = false;
    sAlbums.clear();
    sScanned = false;
    sList.clear();
    sLenMs.clear();
}

bool On()
{
    return sMixOn;
}

bool Off()
{
    return sOff;
}

bool OffAllowed()
{
    ReadOptions();
    return sOffAllowed;
}

void SetOff(bool on)
{
    sOff = on && sOffAllowed;
    if (sOff)
    {
        sMixOn = false;
    }
}

bool SetOffAllowed(bool on)
{
    sOffAllowed = on;
    if (!on)
    {
        sOff = false;
    }
    return sOffAllowed;
}

bool Available()
{
    Scan();
    return !sAlbums.empty();
}

void Mix(float* pOut, s32 frames)
{
    std::lock_guard<std::mutex> lock(sLock);
    if (!sListening || !sDec || frames <= 0)
    {
        return;
    }
    const s32 ch = sDec->mChannels;
    const double step = static_cast<double>(sDec->mRate) / static_cast<double>(kOutRate);
    for (s32 i = 0; i < frames; i++)
    {
        s32 have = static_cast<s32>(sQueue.size() / static_cast<size_t>(ch));
        while (sQueuePos + 1.0 >= static_cast<double>(have))
        {
            if (!FillQueue())
            {
                sEnded = true;
                return;
            }
            have = static_cast<s32>(sQueue.size() / static_cast<size_t>(ch));
        }
        const s32 a = static_cast<s32>(sQueuePos);
        const double frac = sQueuePos - static_cast<double>(a);
        const s32 b = a + 1 < have ? a + 1 : have - 1;
        // The mix is stereo: the first two channels
        const s16* pA = &sQueue[static_cast<size_t>(a) * static_cast<size_t>(ch)];
        const s16* pB = &sQueue[static_cast<size_t>(b) * static_cast<size_t>(ch)];
        const f32 l0 = static_cast<f32>(pA[0]) / 32768.0f, l1 = static_cast<f32>(pB[0]) / 32768.0f;
        const f32 r0 = static_cast<f32>(pA[ch > 1 ? 1 : 0]) / 32768.0f, r1 = static_cast<f32>(pB[ch > 1 ? 1 : 0]) / 32768.0f;
        const f32 l = l0 + static_cast<f32>(l1 - l0) * static_cast<f32>(frac);
        const f32 r = r0 + static_cast<f32>(r1 - r0) * static_cast<f32>(frac);
        sGain += (sVolume - sGain) * 0.0008f;
        pOut[i * 2] += l * sGain;
        pOut[i * 2 + 1] += r * sGain;
        sQueuePos += step;
        sDecFrames++;
    }
    if (sDbg)
    {
        static s32 sDbgFrames;
        sDbgFrames += frames;
        if (sDbgFrames >= 44100)
        {
            sDbgFrames = 0;
            fprintf(stderr, "[mixtape] playing %d %s at %.1f s, volume %.2f, %d Hz %d ch\n", sPos, PathOf(sPos).c_str(),
                    static_cast<double>(sPosMs) / 1000.0 + static_cast<double>(sDecFrames) / 44100.0,
                    static_cast<double>(sGain), sDec->mRate, ch);
        }
    }
}

const wchar_t* Label()
{
    static wchar_t sLabel[128];
    if (sList.empty() || sPos < 0 || sPos >= static_cast<s32>(sList.size()))
    {
        ToWide("MIXTAPE", sLabel, sizeof(sLabel) / sizeof(sLabel[0]));
        return sLabel;
    }
    const Entry& e = sList[sPos];
    const std::string& name = sAlbums[e.mAlbum].mTracks[e.mTrack].mName;
    ToWide(name.empty() ? std::string("MIXTAPE") : name, sLabel, sizeof(sLabel) / sizeof(sLabel[0]));
    return sLabel;
}

s32 AlbumCount()
{
    Scan();
    return static_cast<s32>(sAlbums.size());
}

const wchar_t* AlbumName(s32 index)
{
    static wchar_t sName[kMaxAlbums][96];
    Scan();
    if (index < 0 || index >= static_cast<s32>(sAlbums.size()))
    {
        return L"";
    }
    ToWide(sAlbums[index].mName, sName[index % kMaxAlbums], sizeof(sName[0]) / sizeof(sName[0][0]));
    return sName[index % kMaxAlbums];
}

s32 Source()
{
    return sSource;
}

void SetSource(s32 source)
{
    gRegistry.Set_Screen_Setting("port_mixtape_source", source);
    Reload();
}

bool Shuffle()
{
    return sShuffle;
}

void SetShuffle(bool on)
{
    gRegistry.Set_Screen_Setting("port_mixtape_shuffle", on ? 1 : 0);
    Reload();
}

// REG2_3D_MIXTAPETEST=<step>:on|off|next|prev|label — the headless test. A hidden run never boards a car, so the
// harness pretends the player is in a radio car (sTestForce: Tick takes it as inRadioCar, slot 0) and acts every 60
// steps from <step> on: `on`/`off` tune MIXTAPE (the head keeps running while off), `next`/`prev` press the radio's
// station key through sound_obj::CycleRadioStation's path, `label` logs what the RADIO line would show.
void TestStep()
{
    static const char* pSpec = getenv("REG2_3D_MIXTAPETEST");
    if (!pSpec || !*pSpec)
    {
        return;
    }
    static bool sForce = true;
    sTestForce = sForce;
    static s32 sSteps;
    const s32 step = sSteps++;
    int on = -1;
    char what[24] = "";
    if (sscanf(pSpec, "%d:%23s", &on, what) < 1 || step < on || (step - on) % 60 != 0)
    {
        return;
    }
    static s32 sSlot;
    if (strcmp(what, "on") == 0)
    {
        sMixOn = true;
        fprintf(stderr, "[mixtape] test on at step %d: head %d, label \"%s\"\n", step, sPos, Narrow(Label()));
    }
    else if (strcmp(what, "off") == 0)
    {
        sMixOn = false;
        fprintf(stderr, "[mixtape] test off at step %d: head %d at %.1f s\n", step, sPos,
                static_cast<double>(sPosMs + static_cast<MixU64>(sTick - sAtTick) * kTickMs) / 1000.0);
    }
    else if (strcmp(what, "next") == 0 || strcmp(what, "prev") == 0)
    {
        const bool next = strcmp(what, "next") == 0;
        gSound_obj.MixtapeSlot() = static_cast<u8>(sSlot);
        gSound_obj.MixtapeMode() = next ? 1 : 2;
        OnStationKey();
        const bool took = StationChange(&gSound_obj);
        sSlot = gSound_obj.MixtapeSlot();
        fprintf(stderr, "[mixtape] test %s at step %d: took %d, slot now %d, MIXTAPE %d\n", what, step, took ? 1 : 0,
                sSlot, sMixOn ? 1 : 0);
    }
    else if (strcmp(what, "label") == 0)
    {
        fprintf(stderr, "[mixtape] test label at step %d: MIXTAPE %d, \"%s\"\n", step, sMixOn ? 1 : 0, Narrow(Label()));
    }
    else if (strcmp(what, "tracks") == 0)
    {
        fprintf(stderr, "[mixtape] test tracks at step %d: %d album(s), %d source, %d shuffle, %d track(s)\n", step,
                AlbumCount(), sSource, sShuffle ? 1 : 0, static_cast<s32>(sList.size()));
        for (s32 i = 0; i < static_cast<s32>(sList.size()); i++)
        {
            fprintf(stderr, "[mixtape]   %d: %s (%d ms)\n", i, PathOf(i).c_str(), SongLenMs(i));
        }
    }
}

void Reload()
{
    {
        std::lock_guard<std::mutex> lock(sLock);
        ListenLocked(false);
    }
    Scan();
    ReadOptions();
    BuildList();
    sPosMs = 0;
    sAtTick = sTick;
}
} // namespace PortMixtape

// compat/src/miles.cpp: the mixer's share (AudioCallback, under its own lock).
void port_MixMixtape(float* pOut, int frames)
{
    PortMixtape::Mix(pOut, static_cast<s32>(frames));
}

#endif // GTA2_PORT
