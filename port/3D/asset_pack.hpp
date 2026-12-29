#pragma once

// The runtime's assets as one file: <the binary's folder>/assets.pak, written at every build by
// tools/repo/pack_assets.py from the files port/stage_assets.cmake lists. One file cannot lose a model on the way to
// the player, and each file inside carries a checksum that is compared at the first use of the pack, at start-up.
//
//   0   char[8]  "RG2PAK1\0"
//   8   u32      number of files
//   12  u32      bytes of the table
//   16  u32      CRC-32 of the table
//   20  u32      0
//   24  u64      bytes of the whole pack
//   32  the table, per file: u64 place in the pack, u64 bytes, u32 CRC-32, u16 length of the name, the name
//       ("models/cars/car_000.glb", as under assets/), sorted by name
//   ..  the files, each at a multiple of 16
// All numbers little-endian. The CRC is zlib's.
//
// A path that starts with "pak:" names a file of the pack ("pak:/atlases/details.rgba"); every other path is a file
// on disk (or in the APK, through SDL). REG2_3D_PACK=<file> reads another pack, REG2_3D_LOOSE=1 none, so the loose
// assets/ folder is used as before the pack existed; it is also what a tree without a pack falls back to.

#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>

struct SDL_IOStream;

namespace PortAssetPack
{
extern const char kRoot[]; // "pak:"

// The pack is there and its table is sound. The first call opens and checks it.
bool Available();

// The files that failed their checksum (they read as missing), or -1 for a pack that is there but cannot be used at
// all (cut short, a table that fails its checksum, not a pack). 0 without a pack.
int Damaged();

// The pack's file, for messages; "" without one.
const char* Path();

bool IsPackPath(const char* path);

// `name` is the path under assets/, a leading "pak:" and slashes are dropped. The bytes stay valid for the run.
bool Find(const char* name, const unsigned char** ppData, size_t* pSize);

// A stream on a file of the pack ("pak:...") or on a plain file, for code that reads through SDL.
SDL_IOStream* OpenIO(const char* path);

// The pack opened with stdio and placed on the start of `name`, for code that reads with fread: the file lies
// between *pStart and *pStart + *pSize of the stream. NULL if the pack has no such file.
FILE* OpenStdio(const char* name, long* pStart, long* pSize);

// The names under a folder of the pack ("models"), relative to it, sorted.
void List(const char* folder, std::vector<std::string>* pOut);
} // namespace PortAssetPack
