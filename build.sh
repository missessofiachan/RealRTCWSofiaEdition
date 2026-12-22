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
USE_CLANG="${REALRTCW_CLANG:-0}"
RUN_TESTS=0
RUN_SANITIZERS=0
CLEAN_BUILD=0
GEN_COMPILE_DB=0
RUN_TIDY=0
CHECK_FORMAT=0
NO_STAGE=0
USE_PGO="${REALRTCW_PGO:-1}"
PGO_EXPLICIT=0
PGO_PHASE=""
PGO_DURATION="${REALRTCW_PGO_DURATION:-20}"
PGO_MAP="${REALRTCW_PGO_MAP:-escape1}"
PGO_DIR="${SCRIPT_DIR}/.deps/pgo-data"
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

Build Options:
  --clang         Compile with clang/clang++ and ThinLTO (-flto=thin) instead of GCC
  --portable      Build with -march=x86-64-v3 instead of -march=native
  --clean         Run 'make clean' before compiling
  --no-stage      Skip Steam staging, library bundling, and host ldd checks
  --pgo           Build with 2-pass PGO (default: enabled; loads first level for 20s to collect profile, then recompiles)
  --no-pgo        Disable 2-pass PGO for faster incremental builds

Testing & Clang Tooling:
  --test          Compile & run standalone tests/test_sofia_*.c unit tests
  --sanitizers    Run unit tests with ASan + UBSan (implies --test)
  --compile-db    Generate compile_commands.json via bear (implies clean compile)
  --tidy          Run clang-tidy static analysis on code/sofia/*/*.c
  --format-check  Verify code/sofia/ & tests/ against .clang-format
  -h, --help      Show this help message

Environment Variables:
  REALRTCW_INSTALL_DIR    Target Steam staging directory
  REALRTCW_DISTROBOX      Distrobox container name (default: fedora)
  REALRTCW_PORTABLE       Set to 1 for portable x86-64-v3 builds
  REALRTCW_CLANG          Set to 1 to build with clang/clang++
  REALRTCW_STEAM_API_SRC  Fallback path to libsteam_api.so
  REALRTCW_PGO            Set to 0 to disable 2-pass PGO build (default: 1)
  REALRTCW_PGO_DURATION   Seconds to run the PGO training map (default: 20)
  REALRTCW_PGO_MAP        Map to load for PGO training (default: escape1)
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
    --clang)
      USE_CLANG=1
      FORWARD_ARGS+=("--clang")
      ;;
    --test)
      RUN_TESTS=1
      FORWARD_ARGS+=("--test")
      ;;
    --sanitizers|--asan)
      RUN_TESTS=1
      RUN_SANITIZERS=1
      FORWARD_ARGS+=("--sanitizers")
      ;;
    --clean)
      CLEAN_BUILD=1
      FORWARD_ARGS+=("--clean")
      ;;
    --compile-db|--bear)
      GEN_COMPILE_DB=1
      FORWARD_ARGS+=("--compile-db")
      ;;
    --tidy)
      RUN_TIDY=1
      FORWARD_ARGS+=("--tidy")
      ;;
    --format-check)
      CHECK_FORMAT=1
      FORWARD_ARGS+=("--format-check")
      ;;
    --no-stage)
      NO_STAGE=1
      FORWARD_ARGS+=("--no-stage")
      ;;
    --pgo)
      USE_PGO=1
      PGO_EXPLICIT=1
      ;;
    --no-pgo)
      USE_PGO=0
      ;;
    --pgo-gen)
      PGO_PHASE="gen"
      ;;
    --pgo-use)
      PGO_PHASE="use"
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

if [[ "${NO_STAGE}" -eq 1 && "${PGO_EXPLICIT}" -eq 0 ]]; then
  USE_PGO=0
fi

if [[ "${USE_PGO}" -eq 1 && "${NO_STAGE}" -eq 1 ]]; then
  log_err "--pgo cannot be combined with --no-stage (PGO needs staged binaries for the training run)"
  exit 2
fi

in_container() {
  [[ "${INSIDE_CONTAINER}" -eq 1 || -f /run/.containerenv || -n "${CONTAINER_ID:-}" ]]
}

# ==============================================================================
# HOST-SIDE ENTRYPOINT: Dispatch into Distrobox, then verify ldd on host
# ==============================================================================
if ! in_container; then
  HOST_START=${SECONDS}
  BUILD_MODE=$([[ "${PORTABLE}" -eq 1 ]] && echo "Portable (x86-64-v3)" || echo "Native (-march=native)")
  TOOLCHAIN=$([[ "${USE_CLANG}" -eq 1 ]] && echo "Clang + ThinLTO + mold" || echo "GCC + LTO + mold")

  TOOLS_SUMMARY=()
  [[ "${RUN_TESTS}" -eq 1 ]]      && TOOLS_SUMMARY+=("tests$([[ "${RUN_SANITIZERS}" -eq 1 ]] && echo "+asan/ubsan" || true)")
  [[ "${GEN_COMPILE_DB}" -eq 1 ]] && TOOLS_SUMMARY+=("bear")
  [[ "${RUN_TIDY}" -eq 1 ]]       && TOOLS_SUMMARY+=("clang-tidy")
  [[ "${CHECK_FORMAT}" -eq 1 ]]   && TOOLS_SUMMARY+=("clang-format")

  print_banner "Host Dispatcher"
  print_kv "Container:"   "${DISTROBOX_NAME}"
  print_kv "Toolchain:"   "${TOOLCHAIN}"
  print_kv "Build mode:"  "${BUILD_MODE}"
  print_kv "Install dir:" "$([[ "${NO_STAGE}" -eq 1 ]] && echo "Skipped (--no-stage)" || echo "${INSTALL_DIR}")"
  [[ "${USE_PGO}" -eq 1 ]] && print_kv "PGO:" "2-pass (map=${PGO_MAP}, duration=${PGO_DURATION}s)"
  print_kv "Tooling:"     "$([[ ${#TOOLS_SUMMARY[@]} -gt 0 ]] && echo "${TOOLS_SUMMARY[*]}" || echo "Standard build")"

  if [[ "${USE_PGO}" -eq 1 ]]; then
    rm -rf "${PGO_DIR}"
    mkdir -p "${PGO_DIR}"

    step_header "PGO Pass 1/2: Instrumented Build (--pgo-gen)"
    distrobox enter "${DISTROBOX_NAME}" -- \
      env \
        REALRTCW_INSTALL_DIR="${INSTALL_DIR}" \
        REALRTCW_PORTABLE="${PORTABLE}" \
        REALRTCW_CLANG="${USE_CLANG}" \
        REALRTCW_STEAM_API_SRC="${STEAM_API_SRC}" \
        NO_COLOR="${NO_COLOR:-}" \
      bash -lc 'cd "$1" && shift && exec ./build.sh --inside-container --pgo-gen --clean "$@"' \
      -- "${SCRIPT_DIR}" ${FORWARD_ARGS[@]+"${FORWARD_ARGS[@]}"}

    step_header "PGO Training Run (${PGO_MAP} for ${PGO_DURATION}s)"
    mkdir -p "${PGO_DIR}/home"
    log_info "Launching ${INSTALL_DIR}/RealRTCW.x86_64 (+map ${PGO_MAP})..."
    (
      cd "${INSTALL_DIR}"
      LLVM_PROFILE_FILE="${PGO_DIR}/default_%p_%m.profraw" \
        ./RealRTCW.x86_64 \
          +set fs_homepath "${PGO_DIR}/home" \
          +set cl_skipBriefing 1 \
          +set sv_pure 0 \
          +set r_fullscreen 0 \
          +set r_mode 4 \
          +set in_nograb 1 \
          +set s_muteWhenUnfocused 1 \
          +set cl_yawspeed 60 \
          +map "${PGO_MAP}" \
          +wait 200 \
          +right \
          >/dev/null 2>&1
    ) &
    GAME_PID=$!

    for ((sec = 0; sec < PGO_DURATION; sec++)); do
      if ! kill -0 "${GAME_PID}" 2>/dev/null; then
        log_err "RealRTCW.x86_64 exited unexpectedly during PGO training run (after ${sec}s)"
        exit 1
      fi
      sleep 1
    done

    log_info "Stopping training run (SIGTERM) to flush profile data..."
    kill -TERM "${GAME_PID}" 2>/dev/null || true
    wait "${GAME_PID}" 2>/dev/null || true

    PGO_FILES=()
    if [[ "${USE_CLANG}" -eq 1 ]]; then
      PGO_FILES=("${PGO_DIR}"/*.profraw)
    else
      while IFS= read -r -d '' f; do
        PGO_FILES+=("$f")
      done < <(find "${PGO_DIR}" -name '*.gcda' -print0 2>/dev/null || true)
    fi
    if [[ ${#PGO_FILES[@]} -eq 0 ]]; then
      log_err "No PGO profile data generated in ${PGO_DIR}"
      exit 1
    fi
    log_ok "Collected ${#PGO_FILES[@]} PGO profile file(s)"

    step_header "PGO Pass 2/2: Profile-Guided Rebuild (--pgo-use)"
    distrobox enter "${DISTROBOX_NAME}" -- \
      env \
        REALRTCW_INSTALL_DIR="${INSTALL_DIR}" \
        REALRTCW_PORTABLE="${PORTABLE}" \
        REALRTCW_CLANG="${USE_CLANG}" \
        REALRTCW_STEAM_API_SRC="${STEAM_API_SRC}" \
        NO_COLOR="${NO_COLOR:-}" \
      bash -lc 'cd "$1" && shift && exec ./build.sh --inside-container --pgo-use --clean "$@"' \
      -- "${SCRIPT_DIR}" ${FORWARD_ARGS[@]+"${FORWARD_ARGS[@]}"}
  else
    step_header "Entering Distrobox (${DISTROBOX_NAME})"
    distrobox enter "${DISTROBOX_NAME}" -- \
      env \
        REALRTCW_INSTALL_DIR="${INSTALL_DIR}" \
        REALRTCW_PORTABLE="${PORTABLE}" \
        REALRTCW_CLANG="${USE_CLANG}" \
        REALRTCW_STEAM_API_SRC="${STEAM_API_SRC}" \
        NO_COLOR="${NO_COLOR:-}" \
      bash -lc 'cd "$1" && shift && exec ./build.sh --inside-container "$@"' \
      -- "${SCRIPT_DIR}" ${FORWARD_ARGS[@]+"${FORWARD_ARGS[@]}"}
  fi

  if [[ "${NO_STAGE}" -eq 1 ]]; then
    ELAPSED="$(fmt_time $((SECONDS - HOST_START)))"
    printf "\n%s╭─ BUILD & TOOLING PASSED (%s) ───────────────────────────────────────╮%s\n" "${C_GREEN}" "${ELAPSED}" "${C_RESET}"
    printf "%s│%s  Staging & host ldd check skipped (--no-stage)\n" "${C_GREEN}" "${C_RESET}"
    [[ "${GEN_COMPILE_DB}" -eq 1 ]] && printf "%s│%s  %scompile_commands.json:%s  %s/compile_commands.json\n" "${C_GREEN}" "${C_RESET}" "${C_BOLD}" "${C_RESET}" "${SCRIPT_DIR}"
    printf "%s╰──────────────────────────────────────────────────────────────────────╯%s\n\n" "${C_GREEN}" "${C_RESET}"
    exit 0
  fi

  step_header "Host-Side Portability Check (ldd)"
  CHECK_BINS=(
    "${INSTALL_DIR}/launcher"
    "${INSTALL_DIR}/RealRTCW.x86_64"
    "${INSTALL_DIR}/renderer_sp_opengl1_x86_64.so"
    "${INSTALL_DIR}/renderer_sp_opengl2_x86_64.so"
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
# INSIDE DISTROBOX: Build, Tooling, Test, Stage, Bundle & Patch RPATHs
# ==============================================================================
cd "${SCRIPT_DIR}"
CONTAINER_START=${SECONDS}

# If --tidy is requested without an existing compilation database, generate one
if [[ "${RUN_TIDY}" -eq 1 && ! -s "${SCRIPT_DIR}/compile_commands.json" ]]; then
  GEN_COMPILE_DB=1
fi

if [[ "${PORTABLE}" -eq 1 ]]; then
  CPU_FLAGS=(-march=x86-64-v3)
  ARCH_SUFFIX="-portable"
else
  CPU_FLAGS=(-march=native -mtune=native)
  ARCH_SUFFIX=""
fi

if [[ "${USE_CLANG}" -eq 1 ]]; then
  BASE_CC="clang"
  BASE_CXX="clang++"
  LTO_FLAG="-flto=thin"
  MIMALLOC_BUILD_SUBDIR="build-clang${ARCH_SUFFIX}"
  CMAKE_COMPILER_ARGS=(-DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++)
else
  BASE_CC="gcc"
  BASE_CXX="g++"
  LTO_FLAG="-flto=auto"
  MIMALLOC_BUILD_SUBDIR="build${ARCH_SUFFIX}"
  CMAKE_COMPILER_ARGS=()
fi

# ------------------------------------------------------------------------------
# 1. Build & Tooling Dependencies
# ------------------------------------------------------------------------------
step_header "1. Checking Container Build Dependencies"
REQUIRED_PKGS=(
  sdl3 libavcodec libavformat libavutil libswscale libswresample
  openal zlib ogg vorbisfile vorbis opus opusfile freetype2
)
REQUIRED_TOOLS=(patchelf mold cmake ninja gcc g++ make git)
EXTRA_DNF_PKGS=()

if [[ "${USE_CLANG}" -eq 1 ]]; then
  REQUIRED_TOOLS+=(clang clang++)
  [[ "${PGO_PHASE}" == "use" ]] && REQUIRED_TOOLS+=(llvm-profdata)
  EXTRA_DNF_PKGS+=(clang llvm)
fi
if [[ "${GEN_COMPILE_DB}" -eq 1 ]]; then
  REQUIRED_TOOLS+=(bear)
  EXTRA_DNF_PKGS+=(bear)
fi
if [[ "${RUN_TIDY}" -eq 1 ]]; then
  REQUIRED_TOOLS+=(clang-tidy)
  EXTRA_DNF_PKGS+=(clang-tools-extra)
fi
if [[ "${CHECK_FORMAT}" -eq 1 ]]; then
  REQUIRED_TOOLS+=(clang-format)
  EXTRA_DNF_PKGS+=(clang-tools-extra)
fi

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
if [[ "${RUN_SANITIZERS}" -eq 1 ]]; then
  if [[ "${USE_CLANG}" -eq 1 ]]; then
    if ! rpm -q compiler-rt >/dev/null 2>&1; then
      NEED_INSTALL=1
      EXTRA_DNF_PKGS+=(compiler-rt)
    fi
  else
    if ! rpm -q libasan libubsan >/dev/null 2>&1; then
      NEED_INSTALL=1
      EXTRA_DNF_PKGS+=(libasan libubsan)
    fi
  fi
fi

if [[ "${NEED_INSTALL}" -eq 1 ]]; then
  log_info "Installing missing Fedora / RPM Fusion dependencies..."
  if ! rpm -q rpmfusion-free-release >/dev/null 2>&1; then
    sudo dnf install -y \
      "https://mirrors.rpmfusion.org/free/fedora/rpmfusion-free-release-$(rpm -E %fedora).noarch.rpm"
  fi
  sudo dnf install -y --allowerasing \
    SDL3-devel ffmpeg-devel openal-soft-devel zlib-devel \
    libogg-devel libvorbis-devel opus-devel opusfile-devel freetype-devel \
    patchelf mold cmake ninja-build gcc gcc-c++ make git \
    ${EXTRA_DNF_PKGS[@]+"${EXTRA_DNF_PKGS[@]}"}
  log_ok "Dependencies installed"
else
  log_ok "All pkg-config libraries and build tools present"
fi

# Compiler cache setup (bypassed during --compile-db so bear intercepts clean commands)
CC_CMD=("${BASE_CC}")
CXX_CMD=("${BASE_CXX}")
if [[ -n "${PGO_PHASE}" ]]; then
  log_info "Compiler cache: bypassed during PGO (${PGO_PHASE})"
elif [[ "${GEN_COMPILE_DB}" -eq 1 ]]; then
  log_info "Compiler cache: bypassed during --compile-db for clean bear capture"
elif command -v sccache >/dev/null 2>&1; then
  CC_CMD=(sccache "${BASE_CC}")
  CXX_CMD=(sccache "${BASE_CXX}")
  log_ok "Compiler cache: sccache (${BASE_CC}/${BASE_CXX})"
elif command -v ccache >/dev/null 2>&1; then
  CC_CMD=(ccache "${BASE_CC}")
  CXX_CMD=(ccache "${BASE_CXX}")
  log_ok "Compiler cache: ccache (${BASE_CC}/${BASE_CXX})"
else
  log_info "Compiler cache: none (using plain ${BASE_CC}/${BASE_CXX})"
fi

# ------------------------------------------------------------------------------
# Optional Pre-Check: clang-format Verification (--format-check)
# ------------------------------------------------------------------------------
if [[ "${CHECK_FORMAT}" -eq 1 ]]; then
  step_header "Clang-Format Check (code/sofia/ & tests/)"
  SOFIA_FMT_FILES=(
    "${SCRIPT_DIR}/code/sofia"/*/*.c
    "${SCRIPT_DIR}/code/sofia"/*/*.h
    "${SCRIPT_DIR}/tests"/test_sofia_*.c
  )
  if [[ ${#SOFIA_FMT_FILES[@]} -eq 0 ]]; then
    log_warn "No Sofia source/test files found to check"
  elif clang-format --dry-run --Werror "${SOFIA_FMT_FILES[@]}"; then
    log_ok "All ${#SOFIA_FMT_FILES[@]} Sofia files match .clang-format"
  else
    log_err "Formatting drift detected (fix with: clang-format -i code/sofia/*/*.{h,c} tests/test_sofia_*.c)"
    exit 1
  fi
fi

# ------------------------------------------------------------------------------
# 2. Static libmimalloc.a
# ------------------------------------------------------------------------------
step_header "2. Static Allocator (mimalloc ${MIMALLOC_VERSION})"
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
  log_info "Building libmimalloc.a (${BASE_CC}, ${CPU_FLAGS[*]})..."
  cmake -S "${MIMALLOC_DIR}" -B "${MIMALLOC_BUILD}" -G Ninja \
    ${CMAKE_COMPILER_ARGS[@]+"${CMAKE_COMPILER_ARGS[@]}"} \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_FLAGS="-O3 ${CPU_FLAGS[*]} -fno-semantic-interposition -fno-plt" \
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
# 3. Compile RealRTCW (+ Optional Bear compile_commands.json)
# ------------------------------------------------------------------------------
step_header "3. Compiling RealRTCW (${BASE_CC} + mold + mimalloc + ${LTO_FLAG} + STEAM=1)"
t0=${SECONDS}

if [[ "${GEN_COMPILE_DB}" -eq 1 && "${CLEAN_BUILD}" -eq 0 ]]; then
  log_info "Forcing 'make clean' so bear records every translation unit..."
  CLEAN_BUILD=1
fi

if [[ "${CLEAN_BUILD}" -eq 1 ]]; then
  log_info "Cleaning previous build artifacts..."
  make STEAM=1 clean >/dev/null
fi

PGO_FLAGS=""
if [[ "${PGO_PHASE}" == "gen" ]]; then
  PGO_FLAGS="-fprofile-generate=${PGO_DIR}"
  log_info "PGO phase: generate (${PGO_DIR})"
elif [[ "${PGO_PHASE}" == "use" ]]; then
  if [[ "${USE_CLANG}" -eq 1 ]]; then
    llvm-profdata merge -output="${PGO_DIR}/default.profdata" "${PGO_DIR}"/*.profraw
    PGO_FLAGS="-fprofile-use=${PGO_DIR}/default.profdata"
  else
    PGO_FLAGS="-fprofile-use=${PGO_DIR} -fprofile-correction"
  fi
  log_info "PGO phase: use (${PGO_FLAGS})"
fi

# Note: -fno-math-errno -fno-trapping-math replaces -ffast-math so isfinite()
# NaN/Inf guards and IEEE-754 audio/BSP denormals stay intact.
MAKE_CMD=(
  make -j"$(nproc)"
  STEAM=1
  USE_INTERNAL_LIBS=1
  USE_INTERNAL_ZLIB=0
  USE_INTERNAL_OGG=0
  USE_INTERNAL_VORBIS=0
  USE_INTERNAL_OPUS=0
  USE_INTERNAL_FREETYPE=0
  CC="${CC_CMD[*]}"
  CXX="${CXX_CMD[*]}"
  OPTIMIZE="-O3 ${CPU_FLAGS[*]} ${LTO_FLAG} ${PGO_FLAGS} -fno-semantic-interposition -fno-plt -fno-math-errno -fno-trapping-math"
  OPTIMIZEVM="-O3 ${CPU_FLAGS[*]} ${LTO_FLAG} ${PGO_FLAGS} -fno-semantic-interposition -fno-plt"
  LDFLAGS="-fuse-ld=mold ${LTO_FLAG} ${PGO_FLAGS} -Wl,--disable-new-dtags -Wl,-rpath,'\$ORIGIN/lib'"
  CLIENT_LDFLAGS="-Wl,--whole-archive ${MIMALLOC_LIB} -Wl,--no-whole-archive"
)

if [[ "${GEN_COMPILE_DB}" -eq 1 ]]; then
  log_info "Capturing compile_commands.json via bear..."
  bear --output "${SCRIPT_DIR}/compile_commands.json" -- "${MAKE_CMD[@]}"
else
  "${MAKE_CMD[@]}"
fi

BUILD_OUT="${SCRIPT_DIR}/build/release-linux-x86_64-steam"
if [[ ! -f "${BUILD_OUT}/RealRTCW.x86_64" ]]; then
  log_err "Expected binary not found at ${BUILD_OUT}/RealRTCW.x86_64"
  exit 1
fi
log_ok "Engine & game modules compiled in $(fmt_time $((SECONDS - t0)))"

# Sanitize GCC-only flags from compile_commands.json so clangd/clang-tidy stay clean
if [[ "${GEN_COMPILE_DB}" -eq 1 && -s "${SCRIPT_DIR}/compile_commands.json" ]]; then
  if [[ "${USE_CLANG}" -eq 0 ]] && command -v python3 >/dev/null 2>&1; then
    python3 - "${SCRIPT_DIR}/compile_commands.json" <<'PYEOF'
import json, shlex, sys
path = sys.argv[1]
drop = {"-flto=auto", "-fuse-ld=mold"}
with open(path, "r", encoding="utf-8") as f:
    db = json.load(f)
for entry in db:
    if "arguments" in entry:
        entry["arguments"] = [a for a in entry["arguments"] if a not in drop]
    elif "command" in entry:
        args = [a for a in shlex.split(entry["command"]) if a not in drop]
        entry["command"] = shlex.join(args)
with open(path, "w", encoding="utf-8") as f:
    json.dump(db, f, indent=2)
PYEOF
  fi
  DB_COUNT="$(grep -c '"file":' "${SCRIPT_DIR}/compile_commands.json" || true)"
  log_ok "Generated compile_commands.json (${DB_COUNT} translation units)"
fi

# ------------------------------------------------------------------------------
# Optional Static Analysis: clang-tidy on code/sofia/ (--tidy)
# ------------------------------------------------------------------------------
if [[ "${RUN_TIDY}" -eq 1 ]]; then
  step_header "Static Analysis (clang-tidy on code/sofia/)"
  SOFIA_C_FILES=("${SCRIPT_DIR}/code/sofia"/*/*.c)
  TIDY_CHECKS="-*,clang-analyzer-*,bugprone-*,performance-*,portability-*,-bugprone-easily-swappable-parameters,-bugprone-narrowing-conversions,-bugprone-branch-clone"
  TIDY_FAILED=0

  for src in "${SOFIA_C_FILES[@]}"; do
    rel_src="${src#"${SCRIPT_DIR}/"}"
    tidy_out="$(clang-tidy -p "${SCRIPT_DIR}" --checks="${TIDY_CHECKS}" --quiet "${src}" 2>&1 || true)"
    if grep -Eq "warning:|error:" <<< "${tidy_out}"; then
      printf "  %s⚠ WARN%s  %s\n" "${C_YELLOW}" "${C_RESET}" "${rel_src}"
      printf "%s\n" "${tidy_out}" | sed 's/^/          /'
      if grep -q "error:" <<< "${tidy_out}"; then
        TIDY_FAILED=1
      fi
    else
      printf "  %s✓ PASS%s  %s\n" "${C_GREEN}" "${C_RESET}" "${rel_src}"
    fi
  done

  if [[ "${TIDY_FAILED}" -ne 0 ]]; then
    log_err "clang-tidy reported errors in code/sofia/"
    exit 1
  fi
  log_ok "clang-tidy finished across ${#SOFIA_C_FILES[@]} Sofia source files"
fi

# ------------------------------------------------------------------------------
# 4. Optional Standalone Sofia Unit Tests (--test / --sanitizers)
# ------------------------------------------------------------------------------
step_header "4. Standalone Sofia Unit Tests"
if [[ "${RUN_TESTS}" -eq 1 ]]; then
  TEST_FILES=("${SCRIPT_DIR}/tests"/test_sofia_*.c)
  if [[ ${#TEST_FILES[@]} -eq 0 ]]; then
    log_warn "No tests matching tests/test_sofia_*.c found"
  else
    TEST_TMP="$(mktemp -d)"
    TEST_FAILED=0
    if [[ "${RUN_SANITIZERS}" -eq 1 ]]; then
      TEST_CFLAGS=(-O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer)
      log_info "Sanitizers enabled: AddressSanitizer + UndefinedBehaviorSanitizer (${BASE_CC})"
    else
      TEST_CFLAGS=(-O2 -Wall -Wextra -Werror)
    fi

    for test_src in "${TEST_FILES[@]}"; do
      test_name="$(basename "${test_src}" .c)"
      test_bin="${TEST_TMP}/${test_name}"
      if "${BASE_CC}" "${TEST_CFLAGS[@]}" "${test_src}" -o "${test_bin}" -lm && \
         ASAN_OPTIONS="${ASAN_OPTIONS:-detect_leaks=0:halt_on_error=1}" \
         UBSAN_OPTIONS="${UBSAN_OPTIONS:-print_stacktrace=1:halt_on_error=1}" \
         "${test_bin}" >/dev/null; then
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
  log_info "Skipped (run with --test or --sanitizers to execute tests/test_sofia_*.c)"
fi

if [[ "${NO_STAGE}" -eq 1 ]]; then
  log_ok "Container build & tooling finished in $(fmt_time $((SECONDS - CONTAINER_START))) (--no-stage)"
  exit 0
fi

# ------------------------------------------------------------------------------
# 5. Stage Binaries & Build Steamshim Launcher
# ------------------------------------------------------------------------------
step_header "5. Staging Binaries & Steamshim Launcher"
mkdir -p "${INSTALL_DIR}/main" "${INSTALL_DIR}/lib"

cp -f "${BUILD_OUT}/RealRTCW.x86_64"                  "${INSTALL_DIR}/RealRTCW.x86_64"
cp -f "${BUILD_OUT}/renderer_sp_opengl1_x86_64.so"    "${INSTALL_DIR}/renderer_sp_opengl1_x86_64.so"
cp -f "${BUILD_OUT}/renderer_sp_opengl2_x86_64.so"    "${INSTALL_DIR}/renderer_sp_opengl2_x86_64.so"
cp -f "${BUILD_OUT}/main/cgame.sp.x86_64.so"          "${INSTALL_DIR}/main/cgame.sp.x86_64.so"
cp -f "${BUILD_OUT}/main/qagame.sp.x86_64.so"         "${INSTALL_DIR}/main/qagame.sp.x86_64.so"
cp -f "${BUILD_OUT}/main/ui.sp.x86_64.so"             "${INSTALL_DIR}/main/ui.sp.x86_64.so"
chmod +x "${INSTALL_DIR}/RealRTCW.x86_64"
log_ok "Staged RealRTCW.x86_64, renderer, cgame, qagame, ui"

LAUNCHER_CMD=(
  "${CC_CMD[@]}" -O3 "${CPU_FLAGS[@]}" -fno-semantic-interposition -fno-plt -fuse-ld=mold
  -Wl,--disable-new-dtags -Wl,-rpath,'$ORIGIN/lib'
  "${SCRIPT_DIR}/code/steamshim/launcher/steamshim_parent_linux.c"
  -o "${INSTALL_DIR}/launcher" -ldl
)
if [[ "${GEN_COMPILE_DB}" -eq 1 ]]; then
  bear --append --output "${SCRIPT_DIR}/compile_commands.json" -- "${LAUNCHER_CMD[@]}"
else
  "${LAUNCHER_CMD[@]}"
fi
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
step_header "6. Bundling Shared Libraries & Patching RPATHs"

# Prune stale bundled .so files (preserving libsteam_api.so)
PRUNED=0
for old_so in "${INSTALL_DIR}/lib/"*.so*; do
  if [[ "$(basename "${old_so}")" != "libsteam_api.so" ]]; then
    rm -f "${old_so}"
    PRUNED=$((PRUNED + 1))
  fi
done
if (( PRUNED > 0 )); then
  log_info "Pruned ${PRUNED} stale libraries from lib/"
fi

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
  "${INSTALL_DIR}/renderer_sp_opengl2_x86_64.so"
  "${INSTALL_DIR}/main/cgame.sp.x86_64.so"
  "${INSTALL_DIR}/main/qagame.sp.x86_64.so"
  "${INSTALL_DIR}/main/ui.sp.x86_64.so"
)

# Explicitly bundle libopenal.so.1 (loaded via dlopen under USE_OPENAL_DLOPEN)
OPENAL_SRC="$(ldconfig -p 2>/dev/null | awk '/^[[:space:]]*libopenal\.so\.1[[:space:]].*x86-64/ && !found {print $NF; found=1}' || true)"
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
patchelf --force-rpath --set-rpath '$ORIGIN/lib' "${INSTALL_DIR}/renderer_sp_opengl2_x86_64.so"
for so in "${INSTALL_DIR}/main/"*.sp.x86_64.so; do
  patchelf --force-rpath --set-rpath '$ORIGIN/../lib' "${so}"
done
for so in "${INSTALL_DIR}/lib/"*.so*; do
  [[ -f "${so}" ]] && patchelf --force-rpath --set-rpath '$ORIGIN' "${so}" || true
done
log_ok "Patched DT_RPATH across binaries and bundled libraries"

log_ok "Container build & staging finished in $(fmt_time $((SECONDS - CONTAINER_START)))"

