# Pinned sources of the packaged builds: name, URL and SHA-256 per line, read by fetch.sh.
SOURCES="
# reG2-3D (t522): SDL3 3.4.18 -> 3.4.22
SDL3-3.4.22.tar.gz https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz 60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
openal-soft-1.25.2.tar.gz https://github.com/kcat/openal-soft/archive/refs/tags/1.25.2.tar.gz fb27e5839aa11f0e5b9d33756965291fad5d6909ab928ea1f796f4a1a6877894
unshield-1.6.2.tar.gz https://github.com/twogood/unshield/archive/refs/tags/1.6.2.tar.gz a937ef596ad94d16e7ed2c8553ad7be305798dcdcfd65ae60210b1e54ab51a2f
# reG2-3D (t771): libarchive 3.8.11 -> 3.8.12
libarchive-3.8.12.tar.xz https://github.com/libarchive/libarchive/releases/download/v3.8.12/libarchive-3.8.12.tar.xz eee4c0cd98fd69ca77fa1d8aaca8fc5ecbb93551f3f577ab4fa81cee86faa950
# reG2-3D (t522): zlib 1.3.2 -> 1.4
zlib-1.4.tar.gz https://github.com/madler/zlib/releases/download/v1.4/zlib-1.4.tar.gz 02dd159783677a749c04adbdd02b55b8a2bcc7e054f51b76b549199a916ad584
# reG2-3D (t522): xz 5.8.4 -> 5.8.5
xz-5.8.5.tar.gz https://github.com/tukaani-project/xz/releases/download/v5.8.5/xz-5.8.5.tar.gz 7393bd41ebac79c9817547f27b599a55db5574978f5902453f5a9e6665fec789
# reG2-3D (t522): llvm-mingw 20261020 -> 20261215
llvm-mingw-20261215-ucrt-ubuntu-22.04-x86_64.tar.xz https://github.com/mstorsjo/llvm-mingw/releases/download/20261215/llvm-mingw-20261215-ucrt-ubuntu-22.04-x86_64.tar.xz 7f4e94c4c3a22644d55d161c15c3c0cb4aae2373a83af87e460bb8c0af7058be
# reG2-3D: the same llvm-mingw release for a Windows host (the tar.xz above is the Linux-host archive)
llvm-mingw-20261215-ucrt-x86_64.zip https://github.com/mstorsjo/llvm-mingw/releases/download/20261215/llvm-mingw-20261215-ucrt-x86_64.zip 3a8a99a53ba23f48e8f9c41214e3170a97aeb1b0b7d9dd2eb4e2c514669a2797
# reG2-3D (t522): ANGLE 2026-11-29 -> 2026-12-20
angle-x64-2026-12-20.zip https://github.com/mmozeiko/build-angle/releases/download/2026-12-20/angle-x64-2026-12-20.zip a67ec3abdb4bdc9d08c137d1422db0b7432556814c52667cdd7fbeea3e17698a
appimage-runtime-x86_64 https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64 2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d
"
