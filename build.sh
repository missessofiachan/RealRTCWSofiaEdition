#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
INSTALL_DIR="${REALRTCW_INSTALL_DIR:-/var/mnt/nvme-game-1/SteamLibrary/steamapps/common/RealRTCW}"
DISTROBOX_NAME="${REALRTCW_DISTROBOX:-fedora}"

in_container() {
  [[ -f /run/.containerenv || -n "${CONTAINER_ID:-}" ]]
}

# Host-side entrypoint: dispatch build into Distrobox, then verify ldd on host
if ! in_container; then
  echo "==> Running on host; dispatching build into Distrobox (${DISTROBOX_NAME})..."
  distrobox enter "${DISTROBOX_NAME}" -- bash -lc "cd '${SCRIPT_DIR}' && REALRTCW_INSTALL_DIR='${INSTALL_DIR}' ./build.sh --inside-container"

  echo ""
  echo "==> Host-side ldd portability check..."
  FAILED=0
  for bin in \
    "${INSTALL_DIR}/launcher" \
    "${INSTALL_DIR}/RealRTCW.x86_64" \
    "${INSTALL_DIR}/renderer_sp_opengl1_x86_64.so" \
    "${INSTALL_DIR}/main/"*.sp.x86_64.so; do
    echo "Checking: ${bin}"
    if ldd "${bin}" | grep -q "not found"; then
      echo "ERROR: Missing libraries in ${bin}:"
      ldd "${bin}" | grep "not found"
      FAILED=1
    fi
  done

  if [[ "${FAILED}" -ne 0 ]]; then
    exit 1
  fi

  echo ""
  echo "==> Build & host-side ldd check PASSED!"
  echo "Launch command (or set Steam Launch Options to: ./launcher # %command%):"
  echo "  cd \"${INSTALL_DIR}\" && ./launcher"
  exit 0
fi

# --- Inside Distrobox ---
cd "${SCRIPT_DIR}"

echo "==> Ensuring build dependencies in Distrobox..."
if ! pkg-config --exists sdl3 libavcodec libavformat libavutil libswscale libswresample openal zlib ogg vorbisfile vorbis opus opusfile freetype2 2>/dev/null || ! command -v patchelf >/dev/null 2>&1; then
  if ! rpm -q rpmfusion-free-release >/dev/null 2>&1; then
    sudo dnf install -y "https://mirrors.rpmfusion.org/free/fedora/rpmfusion-free-release-$(rpm -E %fedora).noarch.rpm"
  fi
  sudo dnf install -y --allowerasing SDL3-devel ffmpeg-devel openal-soft-devel zlib-devel libogg-devel libvorbis-devel opus-devel opusfile-devel freetype-devel patchelf cmake ninja-build gcc gcc-c++ make git
fi

# Compiler cache setup
CC_BIN="gcc"
CXX_BIN="g++"
if command -v sccache >/dev/null 2>&1; then
  CC_BIN="sccache gcc"
  CXX_BIN="sccache g++"
  echo "==> Using sccache"
elif command -v ccache >/dev/null 2>&1; then
  CC_BIN="ccache gcc"
  CXX_BIN="ccache g++"
  echo "==> Using ccache"
fi

# Build static libmimalloc.a if not already built
MIMALLOC_DIR="${SCRIPT_DIR}/.deps/mimalloc"
MIMALLOC_LIB="${MIMALLOC_DIR}/build/libmimalloc.a"
if [[ ! -f "${MIMALLOC_LIB}" ]]; then
  echo "==> Building static libmimalloc.a..."
  mkdir -p "${SCRIPT_DIR}/.deps"
  if [[ ! -d "${MIMALLOC_DIR}/.git" ]]; then
    git clone --depth 1 --branch v3.7.2 https://github.com/microsoft/mimalloc.git "${MIMALLOC_DIR}"
  fi
  cmake -S "${MIMALLOC_DIR}" -B "${MIMALLOC_DIR}/build" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_FLAGS="-O3 -march=native -mtune=native" \
    -DMI_BUILD_STATIC=ON \
    -DMI_BUILD_SHARED=OFF \
    -DMI_BUILD_OBJECT=OFF \
    -DMI_BUILD_TESTS=OFF \
    -DMI_OVERRIDE=ON
  cmake --build "${MIMALLOC_DIR}/build" -j"$(nproc)"
fi

echo "==> Building RealRTCW (mold + mimalloc + native CPU + LTO + STEAM=1)..."
make -j"$(nproc)" \
  STEAM=1 \
  USE_INTERNAL_LIBS=1 \
  USE_INTERNAL_ZLIB=0 \
  USE_INTERNAL_OGG=0 \
  USE_INTERNAL_VORBIS=0 \
  USE_INTERNAL_OPUS=0 \
  USE_INTERNAL_FREETYPE=0 \
  CC="${CC_BIN}" \
  CXX="${CXX_BIN}" \
  OPTIMIZE="-O3 -march=native -mtune=native -flto=auto -ffast-math" \
  OPTIMIZEVM="-O3 -march=native -mtune=native -flto=auto" \
  LDFLAGS="-fuse-ld=mold -flto=auto -Wl,-rpath,'\$ORIGIN/lib'" \
  CLIENT_LDFLAGS="-Wl,--whole-archive ${MIMALLOC_LIB} -Wl,--no-whole-archive"

BUILD_OUT="${SCRIPT_DIR}/build/release-linux-x86_64-steam"
if [[ ! -f "${BUILD_OUT}/RealRTCW.x86_64" ]]; then
  echo "ERROR: Expected binary not found at ${BUILD_OUT}/RealRTCW.x86_64"
  exit 1
fi

echo "==> Staging binaries into ${INSTALL_DIR}..."
mkdir -p "${INSTALL_DIR}/main" "${INSTALL_DIR}/lib"
cp -f "${BUILD_OUT}/RealRTCW.x86_64" "${INSTALL_DIR}/RealRTCW.x86_64"
cp -f "${BUILD_OUT}/renderer_sp_opengl1_x86_64.so" "${INSTALL_DIR}/renderer_sp_opengl1_x86_64.so"
cp -f "${BUILD_OUT}/main/cgame.sp.x86_64.so" "${INSTALL_DIR}/main/cgame.sp.x86_64.so"
cp -f "${BUILD_OUT}/main/qagame.sp.x86_64.so" "${INSTALL_DIR}/main/qagame.sp.x86_64.so"
cp -f "${BUILD_OUT}/main/ui.sp.x86_64.so" "${INSTALL_DIR}/main/ui.sp.x86_64.so"
chmod +x "${INSTALL_DIR}/RealRTCW.x86_64"

echo "==> Building native Steamshim launcher..."
${CC_BIN} -O3 -march=native -mtune=native -fuse-ld=mold -Wl,-rpath,'$ORIGIN/lib' \
  "${SCRIPT_DIR}/code/steamshim/launcher/steamshim_parent_linux.c" \
  -o "${INSTALL_DIR}/launcher" -ldl
chmod +x "${INSTALL_DIR}/launcher"

if [[ ! -f "${INSTALL_DIR}/lib/libsteam_api.so" ]]; then
  STEAM_API_SRC="/var/mnt/nvme-game-1/SteamLibrary/steamapps/common/DayZServer/libsteam_api.so"
  if [[ -f "${STEAM_API_SRC}" ]]; then
    cp -Lf "${STEAM_API_SRC}" "${INSTALL_DIR}/lib/libsteam_api.so"
    chmod +x "${INSTALL_DIR}/lib/libsteam_api.so"
  fi
fi

echo "==> Bundling non-system .so dependencies into ${INSTALL_DIR}/lib/..."
is_excluded_lib() {
  local name="$1"
  case "${name}" in
    libc.so*|libm.so*|libdl.so*|libpthread.so*|librt.so*|libresolv.so*|libutil.so*|ld-linux*|linux-vdso*) return 0 ;;
    libstdc++.so*|libgcc_s.so*|libgomp.so*) return 0 ;;
    libvulkan.so*|libGL*.so*|libEGL*.so*|libGLX*.so*|libGLdispatch*.so*|libgbm*.so*|libdrm*.so*) return 0 ;;
    libwayland*.so*|libX11*.so*|libxcb*.so*|libXext*.so*|libXau*.so*|libXdmcp*.so*|libXfixes*.so*|libXrandr*.so*|libXrender*.so*|libXcursor*.so*|libXi*.so*|libXinerama*.so*|libXss*.so*) return 0 ;;
    libasound*.so*|libpipewire*.so*|libpulse*.so*|libdbus*.so*) return 0 ;;
    *) return 1 ;;
  esac
}

declare -A SEEN_LIBS
QUEUE=(
  "${INSTALL_DIR}/RealRTCW.x86_64"
  "${INSTALL_DIR}/renderer_sp_opengl1_x86_64.so"
  "${INSTALL_DIR}/main/cgame.sp.x86_64.so"
  "${INSTALL_DIR}/main/qagame.sp.x86_64.so"
  "${INSTALL_DIR}/main/ui.sp.x86_64.so"
)

idx=0
while [[ ${idx} -lt ${#QUEUE[@]} ]]; do
  target="${QUEUE[${idx}]}"
  idx=$((idx + 1))
  while IFS= read -r line; do
    if [[ "${line}" =~ ^[[:space:]]*([^[:space:]]+)[[:space:]]*=\>[[:space:]]*([^[:space:]]+) ]]; then
      libname="${BASH_REMATCH[1]}"
      libpath="${BASH_REMATCH[2]}"
      if [[ -f "${libpath}" ]] && ! is_excluded_lib "${libname}"; then
        if [[ -z "${SEEN_LIBS[${libname}]:-}" ]]; then
          SEEN_LIBS["${libname}"]=1
          dest="${INSTALL_DIR}/lib/${libname}"
          cp -Lf "${libpath}" "${dest}"
          chmod +x "${dest}"
          QUEUE+=("${dest}")
        fi
      fi
    fi
  done < <(ldd "${target}" 2>/dev/null || true)
done

echo "==> Patching RPATHs with patchelf..."
patchelf --set-rpath '$ORIGIN/lib' "${INSTALL_DIR}/RealRTCW.x86_64"
patchelf --set-rpath '$ORIGIN/lib' "${INSTALL_DIR}/renderer_sp_opengl1_x86_64.so"
for so in "${INSTALL_DIR}/main/"*.sp.x86_64.so; do
  patchelf --set-rpath '$ORIGIN/../lib' "${so}"
done
for so in "${INSTALL_DIR}/lib/"*.so*; do
  [[ -f "${so}" ]] && patchelf --set-rpath '$ORIGIN' "${so}" || true
done

echo "==> Container build & staging complete."
