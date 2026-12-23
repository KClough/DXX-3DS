#!/usr/bin/env bash
# Build every 3DS library the game links against into $DXX_DEPS (default 3ds/ci/prefix),
# from pinned, checksum-verified sources, with devkitARM r55:
#
#   libctru 2.0.1 + citro3d 1.6.2  the r55-era sources kept in REGTA-3DSPort-Complete
#                                  (common/), pinned to one commit
#   SDL 1.2.15                     + devkitPro's 3DS patch + patches/sdl-n3ds-stereo.patch
#   SDL_mixer 1.2.12               WAV, MP3 (libmad) and built-in MIDI only
#   libmad 0.15.1b
#   physfs-3ds                     pinned commit, int-sized enums (the game uses -fno-short-enums)
#   NovaGL                         pinned commit + ../novagl-fan-nearclip.patch, compiled
#                                  directly (its CMake build needs a newer citro3d)
#
# This is the same recipe as the builds tested on the console. Needs: devkitARM r55
# with devkitPro's tools (picasso, bin2s), git, curl, cmake, autoconf, automake, make.
#
#   3ds/ci/build-deps.sh
set -euo pipefail

CI="$(cd "$(dirname "$0")" && pwd)"
# shellcheck source=env.sh
source "$CI/env.sh"
P="$DXX_DEPS"
SRC="$CI/work"
JOBS="$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)"

REGTA_REPO=https://github.com/Epic0522/REGTA-3DSPort-Complete.git
REGTA_REV=06fc914994f6632e5d0c33c2d65d5b379aa17e53
PHYSFS_REPO=https://github.com/RossMeikleham/physfs-3ds.git
PHYSFS_REV=26f15d18064c88d4ffc3f84504b7d380b9b3d850
NOVAGL_REPO=https://github.com/efimandreev0/NovaGL.git
NOVAGL_REV=9cabf853fb57a1037bea55dbec81eea073b5ee6c

"$DEVKITARM/bin/arm-none-eabi-gcc" --version | head -1 | grep -q "devkitARM release 55" || {
	echo "needs devkitARM r55 in $DEVKITARM" >&2; exit 1; }

rm -rf "$SRC" "$P"
mkdir -p "$SRC" "$P/include" "$P/lib" "$NOVAGL_PREFIX/include" "$NOVAGL_PREFIX/lib"
# libmad 0.15.1b's config.sub predates arm64 Macs; any build triplet it knows will do
host="$( [ "$(uname)" = Darwin ] && echo x86_64-apple-darwin || echo "$(uname -m)-pc-linux-gnu")"
BUILD=(--build="$host" --host=arm-none-eabi --prefix="$P" --disable-shared --enable-static)

sha256() { if command -v sha256sum >/dev/null; then sha256sum "$@"; else shasum -a 256 "$@"; fi; }
fetch() { # file sha256 url...
	local file="$1" sum="$2"; shift 2
	for url in "$@"; do
		curl -fsSL --retry 3 -o "$SRC/$file" "$url" && break || true
	done
	echo "$sum  $SRC/$file" | sha256 -c - >/dev/null
}
git_at() { # repo rev dir [sparse paths...]
	local repo="$1" rev="$2" dir="$3"; shift 3
	git init -q "$dir"
	git -C "$dir" remote add origin "$repo"
	if [ $# -gt 0 ]; then git -C "$dir" sparse-checkout set --no-cone "$@"; fi
	git -C "$dir" fetch -q --depth 1 --filter=blob:none origin "$rev"
	git -C "$dir" checkout -q FETCH_HEAD
}
sedi() { sed -i.orig "$@"; for f in "${@: -2}"; do rm -f "$f.orig"; done; }

fetch SDL-1.2.15.tar.gz d6d316a793e5e348155f0dd93b979798933fb98aa1edebcc108829d6474aad00 \
	https://libsdl.org/release/SDL-1.2.15.tar.gz \
	https://www.libsdl.org/release/SDL-1.2.15.tar.gz
fetch SDL_mixer-1.2.12.tar.gz 1644308279a975799049e4826af2cfc787cad2abb11aa14562e402521f86992a \
	https://libsdl.org/projects/SDL_mixer/release/SDL_mixer-1.2.12.tar.gz \
	https://www.libsdl.org/projects/SDL_mixer/release/SDL_mixer-1.2.12.tar.gz
fetch libmad-0.15.1b.tar.gz bbfac3ed6bfbc2823d3775ebb931087371e142bb0e9bb1bee51a76a6e0078690 \
	https://downloads.sourceforge.net/project/mad/libmad/0.15.1b/libmad-0.15.1b.tar.gz \
	https://sourceforge.net/projects/mad/files/libmad/0.15.1b/libmad-0.15.1b.tar.gz/download
# devkitPro's 3DS patch (pacman-packages 3ds/SDL/SDL-1.2.15.patch), kept in patches/
echo "83941419c8fc87a280b1d45db595b720fe190959a0094c727a566d2b9de20804  $CI/patches/SDL-1.2.15-devkitpro.patch" | sha256 -c - >/dev/null

# libctru + citro3d
git_at "$REGTA_REPO" "$REGTA_REV" "$SRC/regta" common/libctru common/citro3d
( unset CC CXX AR RANLIB CFLAGS CXXFLAGS CPPFLAGS LDFLAGS LIBS
  make -C "$SRC/regta/common/libctru" -j"$JOBS" lib/libctru.a >/dev/null
  make -C "$SRC/regta/common/citro3d" -j"$JOBS" CTRULIB="$SRC/regta/common/libctru" lib/libcitro3d.a >/dev/null )
cp -R "$SRC/regta/common/libctru/include/." "$SRC/regta/common/citro3d/include/." "$P/include/"
cp "$SRC/regta/common/libctru/lib/libctru.a" "$SRC/regta/common/citro3d/lib/libcitro3d.a" "$P/lib/"

# libmad
tar xzf "$SRC/libmad-0.15.1b.tar.gz" -C "$SRC"
( cd "$SRC/libmad-0.15.1b"
  sedi 's,optimize="$optimize -fforce-mem",#optimize="$optimize -fforce-mem",' configure
  ./configure "${BUILD[@]}" >/dev/null && make -j"$JOBS" >/dev/null && make install >/dev/null )

# SDL 1.2
tar xzf "$SRC/SDL-1.2.15.tar.gz" -C "$SRC"
( cd "$SRC/SDL-1.2.15"
  patch -p1 -s -i "$CI/patches/SDL-1.2.15-devkitpro.patch"
  patch -p1 -s -i "$CI/patches/sdl-n3ds-stereo.patch"
  ./autogen.sh >/dev/null 2>&1
  ./configure "${BUILD[@]}" --enable-n3ds >/dev/null && make -j"$JOBS" >/dev/null && make install >/dev/null 2>&1 )
sedi 's| -I/opt/devkitpro/libctru/include||g; s| -L/opt/devkitpro/libctru/lib||g' "$P/bin/sdl-config" "$P/lib/pkgconfig/sdl.pc"

# SDL_mixer
tar xzf "$SRC/SDL_mixer-1.2.12.tar.gz" -C "$SRC"
( cd "$SRC/SDL_mixer-1.2.12"
  sedi 's,\$(objects)/playwave\$(EXE) \$(objects)/playmus\$(EXE),,g' Makefile.in
  ./configure "${BUILD[@]}" --with-sdl-prefix="$P" --disable-sdltest --disable-music-cmd \
	--disable-music-mod --disable-music-ogg --disable-music-flac --disable-music-mp3 \
	--enable-music-mp3-mad-gpl --enable-music-midi --enable-music-timidity-midi \
	--disable-music-native-midi --disable-music-fluidsynth-midi >/dev/null
  make -j"$JOBS" >/dev/null && make install >/dev/null 2>&1 )

# physfs
git_at "$PHYSFS_REPO" "$PHYSFS_REV" "$SRC/physfs-3ds"
( cd "$SRC/physfs-3ds" && mkdir build && cd build
  cmake .. -DCMAKE_TOOLCHAIN_FILE="$CI/3ds-toolchain.cmake" -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
	-DCMAKE_C_FLAGS="-D__3DS__ -D_3DS -I$P/include $CFLAGS -fno-short-enums" -DCMAKE_BUILD_TYPE=Release \
	-DCMAKE_INSTALL_PREFIX="$P" -DPHYSFS_BUILD_SHARED=OFF -DPHYSFS_BUILD_TEST=OFF >/dev/null
  make -j"$JOBS" >/dev/null && make install >/dev/null )

# NovaGL: shaders through picasso + bin2s, every src/*.c with the flags the console builds used
git_at "$NOVAGL_REPO" "$NOVAGL_REV" "$SRC/NovaGL"
N="$SRC/NovaGL"; O="$SRC/novagl-obj"
git -C "$N" apply "$CI/../novagl-fan-nearclip.patch"
mkdir -p "$O/gen" "$O/obj"
for s in "$N"/shaders/*.pica; do
	b="$(basename "$s" .pica)"
	picasso -o "$O/gen/$b.shbin" "$s"
	( cd "$O/gen" && bin2s -H "${b}_shbin.h" "$b.shbin" > "${b}_shbin.s" )
	arm-none-eabi-gcc -c -x assembler-with-cpp "$O/gen/${b}_shbin.s" -o "$O/obj/${b}_shbin.o"
done
for f in "$N"/src/*.c; do
	arm-none-eabi-gcc $ARCHFLAGS -O2 -D__3DS__ -DGPU_DOT3_RGBA=7 \
		-DNOVAGL_NO_SPLASHSCREEN=1 -DNOVA_DIAG_DRAW_LIMIT=0 -std=gnu11 \
		-I"$N/include" -I"$N/src" -I"$O/gen" -I"$P/include" -c "$f" -o "$O/obj/$(basename "$f" .c).o"
done
arm-none-eabi-ar rcs "$NOVAGL_PREFIX/lib/libNovaGL.a" "$O"/obj/*.o
cp -R "$N/include/." "$NOVAGL_PREFIX/include/"

ls "$P/lib" "$NOVAGL_PREFIX/lib"
