# Audio decoders for MIXTAPE (`port/src/mixtape.cpp`)

Single-file decoders, vendored unmodified, for the player's own music (MP3, FLAC, WAV, Ogg Vorbis):

| file | version | source | licence |
| --- | --- | --- | --- |
| `dr_mp3.h` | dr_mp3 v0.7.5 | <https://github.com/mackron/dr_libs> commit `dfbebc36e7a1` (2026-11-26) | public domain or MIT-0 |
| `dr_flac.h` | dr_flac | same commit | public domain or MIT-0 |
| `dr_wav.h` | dr_wav | same commit | public domain or MIT-0 |
| `stb_vorbis.c` | v1.25 | <https://github.com/nothings/stb> commit `21866938dc82` (2026-12-11) | public domain or MIT |

Their licence statements are at the end of each file. The implementations are compiled in `port/src/mixtape.cpp`
(`DR_MP3_IMPLEMENTATION`, `DR_FLAC_IMPLEMENTATION`, `DR_WAV_IMPLEMENTATION`, `STB_VORBIS_HEADER_ONLY` +
`STB_VORBIS_IMPLEMENTATION`); nothing else includes them.
