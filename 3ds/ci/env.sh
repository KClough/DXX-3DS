# Cross-compile environment for the 3DS builds (devkitARM r55); source it.
#   DEVKITPRO  devkitPro root with devkitARM r55 (default /opt/devkitpro)
#   DXX_DEPS   where 3ds/ci/build-deps.sh installs the libraries (default 3ds/ci/prefix)
export DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}"
export DEVKITARM="$DEVKITPRO/devkitARM"
DXX_CI="$(cd "$(dirname "${BASH_SOURCE[0]:-$0}")" && pwd)"
export DXX_DEPS="${DXX_DEPS:-$DXX_CI/prefix}"
export NOVAGL_PREFIX="$DXX_DEPS/novagl"
export CTRULIB="$DXX_DEPS"
export PATH="$DEVKITARM/bin:$DEVKITPRO/tools/bin:$PATH"
export CC=arm-none-eabi-gcc CXX=arm-none-eabi-g++ AR=arm-none-eabi-ar RANLIB=arm-none-eabi-ranlib
export ARCHFLAGS="-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft"
export CFLAGS="$ARCHFLAGS -O2 -mword-relocations -ffunction-sections -fdata-sections"
export CXXFLAGS="$CFLAGS"
export CPPFLAGS="-D_3DS -D__3DS__ -I$DXX_DEPS/include"
export LDFLAGS="$ARCHFLAGS -L$DXX_DEPS/lib -specs=3dsx.specs"
export LIBS="-lctru"
export PKG_CONFIG_LIBDIR="$DXX_DEPS/lib/pkgconfig"
