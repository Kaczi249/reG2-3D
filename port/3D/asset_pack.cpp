#include "asset_pack.hpp"

#include <SDL3/SDL.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif !defined(__ANDROID__)
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace PortAssetPack
{
const char kRoot[] = "pak:";

namespace
{
struct Entry
{
    uint64_t mOffset;
    uint64_t mSize;
};

struct Pack
{
    std::string mPath;
    const unsigned char* mpData = nullptr;
    uint64_t mBytes = 0;
    std::map<std::string, Entry> mFiles;
    int mDamaged = 0;
    bool mUsable = false;
};

Pack sPack;
std::once_flag sOnce;

uint32_t Rd32(const unsigned char* p)
{
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

uint64_t Rd64(const unsigned char* p)
{
    return static_cast<uint64_t>(Rd32(p)) | (static_cast<uint64_t>(Rd32(p + 4)) << 32);
}

// zlib's CRC-32, eight bytes a step: the whole pack is summed at start-up, and a byte a step would take half a second.
uint32_t Crc32(const unsigned char* p, size_t n)
{
    static uint32_t sTable[8][256];
    static std::once_flag sTableOnce;
    std::call_once(sTableOnce, [] {
        for (uint32_t i = 0; i < 256; i++)
        {
            uint32_t c = i;
            for (int k = 0; k < 8; k++)
            {
                c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            }
            sTable[0][i] = c;
        }
        for (uint32_t i = 0; i < 256; i++)
        {
            for (int t = 1; t < 8; t++)
            {
                sTable[t][i] = (sTable[t - 1][i] >> 8) ^ sTable[0][sTable[t - 1][i] & 255];
            }
        }
    });
    uint32_t c = 0xFFFFFFFFu;
    while (n >= 8)
    {
        const uint32_t a = Rd32(p) ^ c;
        const uint32_t b = Rd32(p + 4);
        c = sTable[7][a & 255] ^ sTable[6][(a >> 8) & 255] ^ sTable[5][(a >> 16) & 255] ^ sTable[4][a >> 24] ^
            sTable[3][b & 255] ^ sTable[2][(b >> 8) & 255] ^ sTable[1][(b >> 16) & 255] ^ sTable[0][b >> 24];
        p += 8;
        n -= 8;
    }
    while (n--)
    {
        c = sTable[0][(c ^ *p++) & 255] ^ (c >> 8);
    }
    return c ^ 0xFFFFFFFFu;
}

#if defined(_WIN32)
std::wstring Wide(const std::string& utf8)
{
    std::wstring wide(static_cast<size_t>(MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, NULL, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, &wide[0], static_cast<int>(wide.size()));
    return wide;
}
#endif

// The file read-only in memory; it stays there for the run.
const unsigned char* MapFile(const std::string& path, uint64_t* pBytes)
{
#if defined(_WIN32)
    const HANDLE file = CreateFileW(Wide(path).c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                                    FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE)
    {
        return nullptr;
    }
    LARGE_INTEGER size;
    const HANDLE mapping = GetFileSizeEx(file, &size) && size.QuadPart > 0 ? CreateFileMappingW(file, NULL, PAGE_READONLY, 0, 0, NULL)
                                                                         : NULL;
    const void* pView = mapping ? MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0) : NULL;
    if (mapping)
    {
        CloseHandle(mapping);
    }
    CloseHandle(file);
    *pBytes = pView ? static_cast<uint64_t>(size.QuadPart) : 0;
    return static_cast<const unsigned char*>(pView);
#elif defined(__ANDROID__)
    // The APK is the archive there, and the system checks it at install.
    (void)path;
    (void)pBytes;
    return nullptr;
#else
    const int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0)
    {
        return nullptr;
    }
    struct stat info;
    void* pView = MAP_FAILED;
    if (fstat(fd, &info) == 0 && info.st_size > 0)
    {
        pView = mmap(NULL, static_cast<size_t>(info.st_size), PROT_READ, MAP_PRIVATE, fd, 0);
    }
    close(fd);
    if (pView == MAP_FAILED)
    {
        return nullptr;
    }
    *pBytes = static_cast<uint64_t>(info.st_size);
    return static_cast<const unsigned char*>(pView);
#endif
}

std::string Key(const char* name)
{
    if (!name)
    {
        return std::string();
    }
    if (strncmp(name, kRoot, sizeof(kRoot) - 1) == 0)
    {
        name += sizeof(kRoot) - 1;
    }
    std::string key;
    for (const char* p = name; *p; p++)
    {
        const char c = *p == '\\' ? '/' : *p;
        if (c == '/' && (key.empty() || key[key.size() - 1] == '/'))
        {
            continue;
        }
        key += c;
    }
    // "./x" and "a/./x": the callers glue folders together.
    for (size_t at = key.find("./"); at != std::string::npos; at = key.find("./", at))
    {
        if (at == 0 || key[at - 1] == '/')
        {
            key.erase(at, 2);
        }
        else
        {
            at += 2;
        }
    }
    return key;
}

void Open()
{
    const char* pLoose = getenv("REG2_3D_LOOSE");
    if (pLoose && *pLoose && strcmp(pLoose, "0") != 0)
    {
        fprintf(stderr, "[pack] REG2_3D_LOOSE: the pack is not read\n");
        return;
    }
    const char* pEnv = getenv("REG2_3D_PACK");
    if (pEnv && *pEnv)
    {
        sPack.mPath = pEnv;
    }
    else if (const char* pBase = SDL_GetBasePath())
    {
        sPack.mPath = std::string(pBase) + "assets.pak";
    }
    else
    {
        return;
    }
    const Uint64 start = SDL_GetTicksNS();
    sPack.mpData = MapFile(sPack.mPath, &sPack.mBytes);
    if (!sPack.mpData)
    {
        sPack.mPath.clear();
        return;
    }
    const unsigned char* p = sPack.mpData;
    const uint64_t bytes = sPack.mBytes;
    sPack.mDamaged = -1;
    if (bytes < 32 || memcmp(p, "RG2PAK1", 8) != 0)
    {
        fprintf(stderr, "[pack] %s is not an asset pack\n", sPack.mPath.c_str());
        return;
    }
    const uint32_t count = Rd32(p + 8);
    const uint32_t tableBytes = Rd32(p + 12);
    if (Rd64(p + 24) != bytes || tableBytes > bytes - 32)
    {
        fprintf(stderr, "[pack] %s is cut short or grown: %llu bytes, %llu written in it\n", sPack.mPath.c_str(),
                static_cast<unsigned long long>(bytes), static_cast<unsigned long long>(Rd64(p + 24)));
        return;
    }
    if (Crc32(p + 32, tableBytes) != Rd32(p + 16))
    {
        fprintf(stderr, "[pack] %s: the table of files fails its checksum\n", sPack.mPath.c_str());
        return;
    }
    const unsigned char* pRow = p + 32;
    const unsigned char* pEnd = pRow + tableBytes;
    int damaged = 0;
    for (uint32_t i = 0; i < count; i++)
    {
        if (pEnd - pRow < 22)
        {
            fprintf(stderr, "[pack] %s: the table of files ends early\n", sPack.mPath.c_str());
            sPack.mFiles.clear();
            return;
        }
        const uint64_t offset = Rd64(pRow);
        const uint64_t size = Rd64(pRow + 8);
        const uint32_t crc = Rd32(pRow + 16);
        const size_t nameBytes = static_cast<size_t>(pRow[20]) | (static_cast<size_t>(pRow[21]) << 8);
        if (static_cast<size_t>(pEnd - pRow) < 22 + nameBytes || offset > bytes || size > bytes - offset)
        {
            fprintf(stderr, "[pack] %s: the table of files points outside the pack\n", sPack.mPath.c_str());
            sPack.mFiles.clear();
            return;
        }
        const std::string name(reinterpret_cast<const char*>(pRow + 22), nameBytes);
        pRow += 22 + nameBytes;
        if (Crc32(p + offset, static_cast<size_t>(size)) != crc)
        {
            fprintf(stderr, "[pack] %s fails its checksum: left out\n", name.c_str());
            damaged++;
            continue;
        }
        const Entry entry = {offset, size};
        sPack.mFiles[name] = entry;
    }
    sPack.mDamaged = damaged;
    sPack.mUsable = true;
    fprintf(stderr, "[pack] %s: %d files, %.1f MB, %d damaged, checked in %.0f ms\n", sPack.mPath.c_str(),
            static_cast<int>(sPack.mFiles.size()), bytes / 1048576.0, damaged, (SDL_GetTicksNS() - start) / 1e6);
}

void Ensure()
{
    std::call_once(sOnce, Open);
}
} // namespace

bool Available()
{
    Ensure();
    return sPack.mUsable;
}

int Damaged()
{
    Ensure();
    return sPack.mDamaged;
}

const char* Path()
{
    Ensure();
    return sPack.mPath.c_str();
}

bool IsPackPath(const char* path)
{
    return path && strncmp(path, kRoot, sizeof(kRoot) - 1) == 0;
}

bool Find(const char* name, const unsigned char** ppData, size_t* pSize)
{
    Ensure();
    if (!sPack.mUsable)
    {
        return false;
    }
    const std::map<std::string, Entry>::const_iterator it = sPack.mFiles.find(Key(name));
    if (it == sPack.mFiles.end())
    {
        return false;
    }
    *ppData = sPack.mpData + it->second.mOffset;
    *pSize = static_cast<size_t>(it->second.mSize);
    return true;
}

SDL_IOStream* OpenIO(const char* path)
{
    if (!IsPackPath(path))
    {
        return SDL_IOFromFile(path, "rb");
    }
    const unsigned char* pData = nullptr;
    size_t size = 0;
    if (!Find(path, &pData, &size) || size == 0)
    {
        return nullptr;
    }
    return SDL_IOFromConstMem(pData, size);
}

FILE* OpenStdio(const char* name, long* pStart, long* pSize)
{
    Ensure();
    if (!sPack.mUsable)
    {
        return NULL;
    }
    const std::map<std::string, Entry>::const_iterator it = sPack.mFiles.find(Key(name));
    if (it == sPack.mFiles.end() || it->second.mOffset + it->second.mSize > 0x7FFFFFFFull)
    {
        return NULL;
    }
#if defined(_WIN32)
    FILE* pFile = _wfopen(Wide(sPack.mPath).c_str(), L"rb");
#else
    FILE* pFile = fopen(sPack.mPath.c_str(), "rb");
#endif
    if (!pFile)
    {
        return NULL;
    }
    *pStart = static_cast<long>(it->second.mOffset);
    *pSize = static_cast<long>(it->second.mSize);
    fseek(pFile, *pStart, SEEK_SET);
    return pFile;
}

void List(const char* folder, std::vector<std::string>* pOut)
{
    Ensure();
    std::string prefix = Key(folder);
    if (!prefix.empty() && prefix[prefix.size() - 1] != '/')
    {
        prefix += '/';
    }
    for (std::map<std::string, Entry>::const_iterator it = sPack.mFiles.lower_bound(prefix);
         it != sPack.mFiles.end() && it->first.compare(0, prefix.size(), prefix) == 0; ++it)
    {
        pOut->push_back(it->first.substr(prefix.size()));
    }
}
} // namespace PortAssetPack
