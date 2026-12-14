#!/usr/bin/env bash
# ==============================================================================
# RealRTCW — Sofia Edition | Native Linux Build & Steam Staging Pipeline
# ==============================================================================
set -euo pipefail
shopt -s nullglob

# ------------------------------------------------------------------------------
# Configuration & Defaults
# ------------------------------------------------------------------------------
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
INSTALL_DIR="${REALRTCW_INSTALL_DIR:-/var/mnt/nvme-game-1/SteamLibrary/steamapps/common/RealRTCW}"
DISTROBOX_NAME="${REALRTCW_DISTROBOX:-fedora}"
STEAM_API_SRC="${REALRTCW_STEAM_API_SRC:-/var/mnt/nvme-game-1/SteamLibrary/steamapps/common/DayZServer/libsteam_api.so}"
MIMALLOC_VERSION="v3.7.2"

INSIDE_CONTAINER=0
PORTABLE="${REALRTCW_PORTABLE:-0}"
RUN_TESTS=0
CLEAN_BUILD=0
FORWARD_ARGS=()

# ------------------------------------------------------------------------------
# Terminal Styling (TTY & NO_COLOR aware)
# ------------------------------------------------------------------------------
if [[ -t 1 && -z "${NO_COLOR:-}" ]]; then
  C_RESET=$'\033[0m'
  C_BOLD=$'\033[1m'
  C_DIM=$'\033[2m'
  C_RED=$'\033[31m'
  C_GREEN=$'\033[32m'
  C_YELLOW=$'\033[33m'
  C_BLUE=$'\033[34m'
  C_CYAN=$'\033[36m'
  C_WHITE=$'\033[97m'
else
  C_RESET="" C_BOLD="" C_DIM="" C_RED="" C_GREEN=""
  C_YELLOW="" C_BLUE="" C_CYAN="" C_WHITE=""
fi

fmt_time() {
  local s="$1"
  if (( s >= 60 )); then
    printf "%dm %02ds" $((s / 60)) $((s % 60))
  else
    printf "%ds" "${s}"
  fi
}

print_banner() {
  local subtitle="$1"
  printf "\n%s╭──────────────────────────────────────────────────────────────────────╮%s\n" "${C_CYAN}" "${C_RESET}"
  printf "%s│%s  %s%sRealRTCW — Sofia Edition%s  %s%s%s\n" \
    "${C_CYAN}" "${C_RESET}" "${C_BOLD}" "${C_WHITE}" "${C_RESET}" "${C_DIM}" "${subtitle}" "${C_RESET}"
  printf "%s╰──────────────────────────────────────────────────────────────────────╯%s\n" "${C_CYAN}" "${C_RESET}"
}

print_kv() {
  printf "  %s%-16s%s %s\n" "${C_DIM}" "$1" "${C_RESET}" "$2"
}

step_header() {
  local title="$1"
  printf "\n%s%s▸ %s%s\n" "${C_BOLD}" "${C_BLUE}" "${title}" "${C_RESET}"
  printf "%s────────────────────────────────────────────────────────────────────────%s\n" "${C_DIM}" "${C_RESET}"
}

log_info() { printf "  %s•%s %s\n" "${C_CYAN}" "${C_RESET}" "$1"; }
log_ok()   { printf "  %s✓%s %s\n" "${C_GREEN}" "${C_RESET}" "$1"; }
log_warn() { printf "  %s⚠%s %s%s%s\n" "${C_YELLOW}" "${C_RESET}" "${C_YELLOW}" "$1" "${C_RESET}"; }
log_err()  { printf "  %s✗%s %s%s%s\n" "${C_RED}" "${C_RESET}" "${C_RED}" "$1" "${C_RESET}" >&2; }

on_error() {
  local code="$1"
  local line="$2"
  local cmd="$3"
  printf "\n%s╭─ BUILD FAILED ───────────────────────────────────────────────────────╮%s\n" "${C_RED}" "${C_RESET}" >&2
  printf "%s│%s  Exit code : %s (line %s)\n" "${C_RED}" "${C_RESET}" "${code}" "${line}" >&2
  printf "%s│%s  Command   : %s\n" "${C_RED}" "${C_RESET}" "${cmd}" >&2
  printf "%s╰──────────────────────────────────────────────────────────────────────╯%s\n" "${C_RED}" "${C_RESET}" >&2
}
trap 'on_error $? $LINENO "$BASH_COMMAND"' ERR

usage() {
  cat <<EOF
Usage: ./build.sh [OPTIONS]

Options:
  --portable     Build with -march=x86-64-v3 instead of -march=native
  --test         Compile & run standalone tests/test_sofia_*.c unit tests
  --clean        Run 'make clean' before compiling
  -h, --help     Show this help message

Environment Variables:
  REALRTCW_INSTALL_DIR    Target Steam staging directory
  REALRTCW_DISTROBOX      Distrobox container name (default: fedora)
  REALRTCW_PORTABLE       Set to 1 for portable x86-64-v3 builds
  REALRTCW_STEAM_API_SRC  Fallback path to libsteam_api.so
  NO_COLOR                Disable ANSI terminal colors
EOF
}

# ------------------------------------------------------------------------------
# Argument Parsing
# ------------------------------------------------------------------------------
while [[ $# -gt 0 ]]; do
  case "$1" in
    --inside-container)
      INSIDE_CONTAINER=1
      ;;
    --portable)
      PORTABLE=1
      FORWARD_ARGS+=("--portable")
      ;;
    --test)
      RUN_TESTS=1
      FORWARD_ARGS+=("--test")
      ;;
    --clean)
      CLEAN_BUILD=1
      FORWARD_ARGS+=("--clean")
      ;;
    -h|--help)
      usage
      exit 0
      ;;
    *)
      log_err "Unknown option: $1"
      usage
      exit 2
      ;;
  esac
  shift
done

in_container() {
  [[ "${INSIDE_CONTAINER}" -eq 1 || -f /run/.containerenv || -n "${CONTAINER_ID:-}" ]]
}

# ==============================================================================
# HOST-SIDE ENTRYPOINT: Dispatch into Distrobox, then verify ldd on host
# ==============================================================================
if ! in_container; then
  HOST_START=${SECONDS}
  BUILD_MODE=$([[ "${PORTABLE}" -eq 1 ]] && echo "Portable (x86-64-v3)" || echo "Native (-march=native)")

  print_banner "Host Dispatcher"
  print_kv "Container:"   "${DISTROBOX_NAME}"
  print_kv "Build mode:"  "${BUILD_MODE}"
  print_kv "Install dir:" "${INSTALL_DIR}"
  print_kv "Unit tests:"  "$([[ "${RUN_TESTS}" -eq 1 ]] && echo "Enabled" || echo "Skipped (pass --test)")"

  step_header "Entering Distrobox (${DISTROBOX_NAME})"
  distrobox enter "${DISTROBOX_NAME}" -- \
    env \
      REALRTCW_INSTALL_DIR="${INSTALL_DIR}" \
      REALRTCW_PORTABLE="${PORTABLE}" \
      REALRTCW_STEAM_API_SRC="${STEAM_API_SRC}" \
      NO_COLOR="${NO_COLOR:-}" \
    bash -lc 'cd "$1" && shift && exec ./build.sh --inside-container "$@"' \
    -- "${SCRIPT_DIR}" ${FORWARD_ARGS[@]+"${FORWARD_ARGS[@]}"}

  step_header "Host-Side Portability Check (ldd)"
  CHECK_BINS=(
    "${INSTALL_DIR}/launcher"
    "${INSTALL_DIR}/RealRTCW.x86_64"
    "${INSTALL_DIR}/renderer_sp_opengl1_x86_64.so"
    "${INSTALL_DIR}/main/"*.sp.x86_64.so
  )
  [[ -f "${INSTALL_DIR}/lib/libopenal.so.1" ]] && CHECK_BINS+=("${INSTALL_DIR}/lib/libopenal.so.1")
  [[ -f "${INSTALL_DIR}/lib/libsteam_api.so" ]] && CHECK_BINS+=("${INSTALL_DIR}/lib/libsteam_api.so")

  FAILED=0
  for bin in "${CHECK_BINS[@]}"; do
    rel_name="${bin#"${INSTALL_DIR}/"}"
    ldd_out="$(ldd "${bin}" 2>&1 || true)"
    if grep -Eq "not found|not a dynamic executable" <<< "${ldd_out}"; then
      printf "  %s✗ FAIL%s  %-42s\n" "${C_RED}" "${C_RESET}" "${rel_name}"
      while IFS= read -r err_line; do
        printf "          %s%s%s\n" "${C_RED}" "${err_line}" "${C_RESET}"
      done < <(grep -E "not found|not a dynamic executable" <<< "${ldd_out}")
      FAILED=1
    else
      printf "  %s✓ PASS%s  %-42s\n" "${C_GREEN}" "${C_RESET}" "${rel_name}"
    fi
  done

  if [[ "${FAILED}" -ne 0 ]]; then
    log_err "Host-side ldd portability check failed."
    exit 1
  fi

  ELAPSED="$(fmt_time $((SECONDS - HOST_START)))"
  printf "\n%s╭─ BUILD & VERIFICATION PASSED (%s) ──────────────────────────────────╮%s\n" "${C_GREEN}" "${ELAPSED}" "${C_RESET}"
  printf "%s│%s  %sSteam Launch Options:%s  ./launcher # %%command%%\n" "${C_GREEN}" "${C_RESET}" "${C_BOLD}" "${C_RESET}"
  printf "%s│%s  %sDirect Launch:%s         cd \"%s\" && ./launcher\n" "${C_GREEN}" "${C_RESET}" "${C_BOLD}" "${C_RESET}" "${INSTALL_DIR}"
  printf "%s╰──────────────────────────────────────────────────────────────────────╯%s\n\n" "${C_GREEN}" "${C_RESET}"
  exit 0
fi

# ==============================================================================
# INSIDE DISTROBOX: Build, Test, Stage, Bundle & Patch RPATHs
# ==============================================================================
cd "${SCRIPT_DIR}"
CONTAINER_START=${SECONDS}

if [[ "${PORTABLE}" -eq 1 ]]; then
  CPU_FLAGS="-march=x86-64-v3"
  MIMALLOC_BUILD_SUBDIR="build-portable"
else
  CPU_FLAGS="-march=native -mtune=native"
  MIMALLOC_BUILD_SUBDIR="build"
fi

# ------------------------------------------------------------------------------
# 1. Build Dependencies
# ------------------------------------------------------------------------------
step_header "1/6  Checking Container Build Dependencies"
REQUIRED_PKGS=(
  sdl3 libavcodec libavformat libavutil libswscale libswresample
  openal zlib ogg vorbisfile vorbis opus opusfile freetype2
)
REQUIRED_TOOLS=(patchelf mold cmake ninja gcc g++ make git)

NEED_INSTALL=0
if ! pkg-config --exists "${REQUIRED_PKGS[@]}" 2>/dev/null; then
  NEED_INSTALL=1
fi
for tool in "${REQUIRED_TOOLS[@]}"; do
  if ! command -v "${tool}" >/dev/null 2>&1; then
    NEED_INSTALL=1
    break
  fi
done

if [[ "${NEED_INSTALL}" -eq 1 ]]; then
  log_info "Installing missing Fedora / RPM Fusion dependencies..."
  if ! rpm -q rpmfusion-free-release >/dev/null 2>&1; then
    sudo dnf install -y \
      "https://mirrors.rpmfusion.org/free/fedora/rpmfusion-free-release-$(rpm -E %fedora).noarch.rpm"
  fi
  sudo dnf install -y --allowerasing \
    SDL3-devel ffmpeg-devel openal-soft-devel zlib-devel \
    libogg-devel libvorbis-devel opus-devel opusfile-devel freetype-devel \
    patchelf mold cmake ninja-build gcc gcc-c++ make git
  log_ok "Dependencies installed"
else
  log_ok "All pkg-config libraries and build tools present"
fi

# Compiler cache setup
CC_CMD=(gcc)
CXX_CMD=(g++)
if command -v sccache >/dev/null 2>&1; then
  CC_CMD=(sccache gcc)
  CXX_CMD=(sccache g++)
  log_ok "Compiler cache: sccache"
elif command -v ccache >/dev/null 2>&1; then
  CC_CMD=(ccache gcc)
  CXX_CMD=(ccache g++)
  log_ok "Compiler cache: ccache"
else
  log_info "Compiler cache: none (using plain gcc/g++)"
fi

# ------------------------------------------------------------------------------
# 2. Static libmimalloc.a
# ------------------------------------------------------------------------------
step_header "2/6  Static Allocator (mimalloc ${MIMALLOC_VERSION})"
MIMALLOC_DIR="${SCRIPT_DIR}/.deps/mimalloc"
MIMALLOC_BUILD="${MIMALLOC_DIR}/${MIMALLOC_BUILD_SUBDIR}"
MIMALLOC_LIB="${MIMALLOC_BUILD}/libmimalloc.a"

if [[ ! -f "${MIMALLOC_LIB}" ]]; then
  t0=${SECONDS}
  mkdir -p "${SCRIPT_DIR}/.deps"
  if [[ ! -d "${MIMALLOC_DIR}/.git" ]]; then
    log_info "Cloning mimalloc ${MIMALLOC_VERSION}..."
    git clone --depth 1 --branch "${MIMALLOC_VERSION}" \
      https://github.com/microsoft/mimalloc.git "${MIMALLOC_DIR}"
  fi
  log_info "Building libmimalloc.a (${CPU_FLAGS})..."
  cmake -S "${MIMALLOC_DIR}" -B "${MIMALLOC_BUILD}" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_FLAGS="-O3 ${CPU_FLAGS}" \
    -DMI_BUILD_STATIC=ON \
    -DMI_BUILD_SHARED=OFF \
    -DMI_BUILD_OBJECT=OFF \
    -DMI_BUILD_TESTS=OFF \
    -DMI_OVERRIDE=ON
  cmake --build "${MIMALLOC_BUILD}" -j"$(nproc)"
  log_ok "Built libmimalloc.a in $(fmt_time $((SECONDS - t0)))"
else
  log_ok "Using cached ${MIMALLOC_LIB#"${SCRIPT_DIR}/"}"
fi

# ------------------------------------------------------------------------------
# 3. Compile RealRTCW & Native Steamshim Launcher
# ------------------------------------------------------------------------------
step_header "3/6  Compiling RealRTCW (mold + mimalloc + LTO + STEAM=1)"
t0=${SECONDS}

if [[ "${CLEAN_BUILD}" -eq 1 ]]; then
  log_info "Cleaning previous build artifacts..."
  make clean >/dev/null
fi

# Note: -fno-math-errno -fno-trapping-math replaces -ffast-math so isfinite()
# NaN/Inf guards and IEEE-754 audio/BSP denormals stay intact.
make -j"$(nproc)" \
  STEAM=1 \
  USE_INTERNAL_LIBS=1 \
  USE_INTERNAL_ZLIB=0 \
  USE_INTERNAL_OGG=0 \
  USE_INTERNAL_VORBIS=0 \
  USE_INTERNAL_OPUS=0 \
  USE_INTERNAL_FREETYPE=0 \
  CC="${CC_CMD[*]}" \
  CXX="${CXX_CMD[*]}" \
  OPTIMIZE="-O3 ${CPU_FLAGS} -flto=auto -fno-math-errno -fno-trapping-math" \
  OPTIMIZEVM="-O3 ${CPU_FLAGS} -flto=auto" \
  LDFLAGS="-fuse-ld=mold -flto=auto -Wl,--disable-new-dtags -Wl,-rpath,'\$ORIGIN/lib'" \
  CLIENT_LDFLAGS="-Wl,--whole-archive ${MIMALLOC_LIB} -Wl,--no-whole-archive"

BUILD_OUT="${SCRIPT_DIR}/build/release-linux-x86_64-steam"
if [[ ! -f "${BUILD_OUT}/RealRTCW.x86_64" ]]; then
  log_err "Expected binary not found at ${BUILD_OUT}/RealRTCW.x86_64"
  exit 1
fi
log_ok "Engine & game modules compiled in $(fmt_time $((SECONDS - t0)))"

# ------------------------------------------------------------------------------
# 4. Optional Standalone Sofia Unit Tests (--test)
# ------------------------------------------------------------------------------
step_header "4/6  Standalone Sofia Unit Tests"
if [[ "${RUN_TESTS}" -eq 1 ]]; then
  TEST_FILES=("${SCRIPT_DIR}/tests"/test_sofia_*.c)
  if [[ ${#TEST_FILES[@]} -eq 0 ]]; then
    log_warn "No tests matching tests/test_sofia_*.c found"
  else
    TEST_TMP="$(mktemp -d)"
    TEST_FAILED=0
    for test_src in "${TEST_FILES[@]}"; do
      test_name="$(basename "${test_src}" .c)"
      test_bin="${TEST_TMP}/${test_name}"
      if gcc -O2 -Wall -Wextra -Werror "${test_src}" -o "${test_bin}" -lm && "${test_bin}" >/dev/null; then
        printf "  %s✓ PASS%s  %s\n" "${C_GREEN}" "${C_RESET}" "${test_name}"
      else
        printf "  %s✗ FAIL%s  %s\n" "${C_RED}" "${C_RESET}" "${test_name}"
        TEST_FAILED=1
      fi
    done
    rm -rf "${TEST_TMP}"
    if [[ "${TEST_FAILED}" -ne 0 ]]; then
      log_err "One or more Sofia unit tests failed"
      exit 1
    fi
    log_ok "All ${#TEST_FILES[@]} unit test suites passed"
  fi
else
  log_info "Skipped (run with --test to execute tests/test_sofia_*.c)"
fi

# ------------------------------------------------------------------------------
# 5. Stage Binaries & Build Steamshim Launcher
# ------------------------------------------------------------------------------
step_header "5/6  Staging Binaries & Steamshim Launcher"
mkdir -p "${INSTALL_DIR}/main" "${INSTALL_DIR}/lib"

cp -f "${BUILD_OUT}/RealRTCW.x86_64"                  "${INSTALL_DIR}/RealRTCW.x86_64"
cp -f "${BUILD_OUT}/renderer_sp_opengl1_x86_64.so"    "${INSTALL_DIR}/renderer_sp_opengl1_x86_64.so"
cp -f "${BUILD_OUT}/main/cgame.sp.x86_64.so"          "${INSTALL_DIR}/main/cgame.sp.x86_64.so"
cp -f "${BUILD_OUT}/main/qagame.sp.x86_64.so"         "${INSTALL_DIR}/main/qagame.sp.x86_64.so"
cp -f "${BUILD_OUT}/main/ui.sp.x86_64.so"             "${INSTALL_DIR}/main/ui.sp.x86_64.so"
chmod +x "${INSTALL_DIR}/RealRTCW.x86_64"
log_ok "Staged RealRTCW.x86_64, renderer, cgame, qagame, ui"

"${CC_CMD[@]}" -O3 ${CPU_FLAGS} -fuse-ld=mold \
  -Wl,--disable-new-dtags -Wl,-rpath,'$ORIGIN/lib' \
  "${SCRIPT_DIR}/code/steamshim/launcher/steamshim_parent_linux.c" \
  -o "${INSTALL_DIR}/launcher" -ldl
chmod +x "${INSTALL_DIR}/launcher"
log_ok "Built native Steamshim launcher"

if [[ ! -f "${INSTALL_DIR}/lib/libsteam_api.so" ]]; then
  if [[ -f "${STEAM_API_SRC}" ]]; then
    cp -Lf "${STEAM_API_SRC}" "${INSTALL_DIR}/lib/libsteam_api.so"
    chmod +x "${INSTALL_DIR}/lib/libsteam_api.so"
    log_ok "Copied libsteam_api.so from fallback source"
  else
    log_warn "libsteam_api.so missing (launcher will fall back to offline mode)"
  fi
else
  log_ok "Preserved existing lib/libsteam_api.so"
fi

# ------------------------------------------------------------------------------
# 6. Bundle Non-System Shared Libraries & Patch DT_RPATH
# ------------------------------------------------------------------------------
step_header "6/6  Bundling Shared Libraries & Patching RPATHs"

# Prune stale bundled .so files (preserving libsteam_api.so)
PRUNED=0
for old_so in "${INSTALL_DIR}/lib/"*.so*; do
  if [[ "$(basename "${old_so}")" != "libsteam_api.so" ]]; then
    rm -f "${old_so}"
    PRUNED=$((PRUNED + 1))
  fi
done
(( PRUNED > 0 )) && log_info "Pruned ${PRUNED} stale libraries from lib/"

is_excluded_lib() {
  case "$1" in
    libc.so*|libm.so*|libdl.so*|libpthread.so*|librt.so*|libresolv.so*|libutil.so*|ld-linux*|linux-vdso*) return 0 ;;
    libstdc++.so*|libgcc_s.so*|libgomp.so*) return 0 ;;
    libvulkan.so*|libGL*.so*|libEGL*.so*|libGLX*.so*|libGLdispatch*.so*|libgbm*.so*|libdrm*.so*) return 0 ;;
    libwayland*.so*|libX11*.so*|libxcb*.so*|libXext*.so*|libXau*.so*|libXdmcp*.so*|libXfixes*.so*|libXrandr*.so*|libXrender*.so*|libXcursor*.so*|libXi*.so*|libXinerama*.so*|libXss*.so*) return 0 ;;
    libasound*.so*|libpipewire*.so*|libpulse*.so*|libdbus*.so*) return 0 ;;
    *) return 1 ;;
  esac
}

declare -A SEEN_LIBS
SEEN_LIBS["libsteam_api.so"]=1

QUEUE=(
  "${INSTALL_DIR}/launcher"
  "${INSTALL_DIR}/RealRTCW.x86_64"
  "${INSTALL_DIR}/renderer_sp_opengl1_x86_64.so"
  "${INSTALL_DIR}/main/cgame.sp.x86_64.so"
  "${INSTALL_DIR}/main/qagame.sp.x86_64.so"
  "${INSTALL_DIR}/main/ui.sp.x86_64.so"
)

# Explicitly bundle libopenal.so.1 (loaded via dlopen under USE_OPENAL_DLOPEN)
OPENAL_SRC="$(ldconfig -p 2>/dev/null | awk '/^[[:space:]]*libopenal\.so\.1[[:space:]].*x86-64/{print $NF; exit}')"
if [[ -z "${OPENAL_SRC}" && -f /usr/lib64/libopenal.so.1 ]]; then
  OPENAL_SRC="/usr/lib64/libopenal.so.1"
fi

BUNDLED_COUNT=0
if [[ -n "${OPENAL_SRC}" && -f "${OPENAL_SRC}" ]]; then
  cp -Lf "${OPENAL_SRC}" "${INSTALL_DIR}/lib/libopenal.so.1"
  chmod +x "${INSTALL_DIR}/lib/libopenal.so.1"
  SEEN_LIBS["libopenal.so.1"]=1
  QUEUE+=("${INSTALL_DIR}/lib/libopenal.so.1")
  BUNDLED_COUNT=$((BUNDLED_COUNT + 1))
  log_ok "Explicitly bundled dlopen library: libopenal.so.1"
else
  log_warn "Could not locate libopenal.so.1 inside container"
fi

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
          BUNDLED_COUNT=$((BUNDLED_COUNT + 1))
        fi
      fi
    fi
  done < <(ldd "${target}" 2>/dev/null || true)
done
log_ok "Bundled ${BUNDLED_COUNT} shared libraries into lib/"

# Force DT_RPATH (--force-rpath) so $ORIGIN/lib takes priority over Steam's LD_LIBRARY_PATH
patchelf --force-rpath --set-rpath '$ORIGIN/lib' "${INSTALL_DIR}/launcher"
patchelf --force-rpath --set-rpath '$ORIGIN/lib' "${INSTALL_DIR}/RealRTCW.x86_64"
patchelf --force-rpath --set-rpath '$ORIGIN/lib' "${INSTALL_DIR}/renderer_sp_opengl1_x86_64.so"
for so in "${INSTALL_DIR}/main/"*.sp.x86_64.so; do
  patchelf --force-rpath --set-rpath '$ORIGIN/../lib' "${so}"
done
for so in "${INSTALL_DIR}/lib/"*.so*; do
  [[ -f "${so}" ]] && patchelf --force-rpath --set-rpath '$ORIGIN' "${so}" || true
done
log_ok "Patched DT_RPATH across binaries and bundled libraries"

log_ok "Container build & staging finished in $(fmt_time $((SECONDS - CONTAINER_START)))"
