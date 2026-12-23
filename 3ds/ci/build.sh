#!/usr/bin/env bash
# Build d1x-3ds.3dsx and d2x-3ds.3dsx (GPU renderer, stereoscopic 3D) into an output
# folder, against the libraries from 3ds/ci/build-deps.sh, with devkitARM r55.
#
#   3ds/ci/build.sh [outdir]          default: out
#   TRAP=1 3ds/ci/build.sh out-trap   test build: null and misaligned accesses in the
#                                     game code stop with an undefined instruction
#
# The Makefiles are written for devkitPro's portlibs; for this build they get -fcommon
# (GCC 10 defaults to -fno-common) and the library list of the deps above. The edit is
# undone afterwards.
set -euo pipefail

CI="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$CI/../.." && pwd)"
OUT="$(mkdir -p "${1:-out}" && cd "${1:-out}" && pwd)"
# shellcheck source=env.sh
source "$CI/env.sh"
# The game Makefiles bring their own flags; don't leak the deps' cross-compile env.
unset CFLAGS CXXFLAGS CPPFLAGS LDFLAGS LIBS CC CXX AR RANLIB
JOBS="$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)"

extra=""
if [ "${TRAP:-0}" = 1 ]; then
	extra=" -fsanitize=null,alignment -fsanitize-undefined-trap-on-error"
fi

restore=()
cleanup() { for m in "${restore[@]}"; do mv -f "$m.ci-orig" "$m"; done; }
trap cleanup EXIT

for g in d1 d2; do
	n="${g#d}"
	name="d${n}x-3ds"
	dir="$ROOT/$g"
	m="$dir/Makefile"
	cp "$m" "$m.ci-orig"; restore+=("$m")
	EXTRA="$extra" perl -0pi -e 's/-fno-short-enums\n/-fno-short-enums -fcommon$ENV{EXTRA}\n/; s/^LIBS\t:= -lphysfs[^\n]*/LIBS\t:= -lphysfs -lSDL_mixer -lSDL -lmad -lcitro3d -lctru -lm/m' "$m"
	grep -q -- "-fcommon" "$m" && grep -q "^LIBS.*-lSDL_mixer -lSDL -lmad -lcitro3d" "$m" || { echo "Makefile edit failed for $g" >&2; exit 1; }

	if [ "$g" = d1 ]; then desc="Descent: GPU rendering + stereoscopic 3D"; else desc="Descent II: GPU rendering + stereoscopic 3D"; fi

	echo "== $g"
	make -C "$dir" clean >/dev/null
	# made after the Makefile edit, so make keeps it
	smdhtool --create "D${n}X 3DS" "$desc" "DXX-3DS" "$dir/3ds_data/icon.png" "$dir/$name.smdh" >/dev/null
	make -C "$dir" -j"$JOBS" NOVAGL_PREFIX="$NOVAGL_PREFIX" LIBDIRS="$NOVAGL_PREFIX $DXX_DEPS" > "$OUT/$g-build.log" 2>&1 \
		|| { tail -n 40 "$OUT/$g-build.log"; exit 1; }
	3dsxtool "$dir/$name.elf" "$OUT/$name.3dsx" --smdh="$dir/$name.smdh"
	cp "$dir/$name.elf" "$OUT/"
	rm -f "$dir/$name.3dsx" "$dir/$name.smdh"
	ls -l "$OUT/$name.3dsx"
done
