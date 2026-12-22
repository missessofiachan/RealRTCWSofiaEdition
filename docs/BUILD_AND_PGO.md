# Build Pipeline & Profile-Guided Optimization (`build.sh`)

`build.sh` is a self-contained Linux build, optimization, and Steam staging pipeline for **RealRTCW — Sofia Edition**. It is designed for immutable Linux hosts (such as Bazzite / Fedora Silverblue) using **Distrobox** for compilation, **mold** + **LTO** + **mimalloc** for performance, and **2-pass Profile-Guided Optimization (PGO)** by default.

---

## 1. Architecture: Host Dispatcher vs. Container Worker

`build.sh` runs in two modes depending on where it is invoked:

1. **Host Dispatcher** (`! in_container`):
   - Runs on your host OS.
   - Orchestrates the 2-pass PGO workflow (because the PGO training run needs your host GPU/display/Steam installation).
   - Enters the `fedora` Distrobox container (`REALRTCW_DISTROBOX`) to perform compilation, testing, and library bundling.
   - After staging finishes, runs a **Host-Side Portability Check (`ldd`)** against every staged binary and `.so` to guarantee zero missing shared libraries on the host.
2. **Container Worker** (`--inside-container`):
   - Runs inside Distrobox.
   - Installs any missing Fedora / RPM Fusion dependencies (`SDL3-devel`, `ffmpeg-devel`, `openal-soft-devel`, `mold`, `patchelf`, etc.).
   - Builds `libmimalloc.a`, compiles the engine and game modules, runs optional unit tests/linting, stages binaries to Steam, bundles non-system `.so` dependencies, and patches `DT_RPATH`.

---

## 2. 2-Pass Profile-Guided Optimization (Default)

By default (`USE_PGO=1`), `./build.sh` performs a full 2-pass PGO build:

> **Warning:** The default PGO workflow deletes `.deps/pgo-data` before building. Back up any files there that you need to keep before running it.

1. **Pass 1 — Instrumented Build (`--pgo-gen`)**
   - Forces `make STEAM=1 clean` and compiles with `-fprofile-generate=.deps/pgo-data`.
   - Bypasses `sccache`/`ccache` so every translation unit emits fresh instrumentation.
   - Stages the instrumented binaries to `INSTALL_DIR`.
   - On Linux, the OpenGL 2 renderer is linked with `-z defs` so unresolved renderer symbols fail at build time instead of during loading.

2. **Host Training Run (`escape1` for `20s`)**
   - Launches `RealRTCW.x86_64` on the host with:
     - `+set fs_homepath .deps/pgo-data/home` — isolates the training run's PID file and temporary `wolfconfig.cfg` from your real home directory so the **"Abnormal Exit / safe video settings"** dialog never triggers on future launches.
     - `+set cl_skipBriefing 1` — skips the level-load `UIMENU_BRIEFING` ("Press Enter") screen in `code/client/cl_cgame.c` so the engine immediately renders the level.
     - `+set sv_pure 0 +set r_fullscreen 0 +set r_mode 4 +set in_nograb 1 +set s_muteWhenUnfocused 1 +set cl_yawspeed 60 +map escape1 +wait 200 +right` — runs a small windowed session without grabbing your mouse or playing audio in the background, and continuously sweeps the camera 360° so BSP PVS, frustum culling, shaders, and lighting are actively profiled.
   - Waits `PGO_DURATION` seconds (default `20`), then sends `SIGTERM` so `Sys_SigHandler` runs `CL_Shutdown` / `SV_Shutdown` / `Sys_Exit` and flushes `.gcda` (GCC) or `.profraw` (Clang) profile data to `.deps/pgo-data/`.
   - Passes `+set sofia_profiler 0` during the training launch so profiler timing/logging overhead does not pollute PGO counters or `sofia_perf.log`.

3. **Pass 2 — Profile-Guided Rebuild (`--pgo-use`)**
   - Forces `make STEAM=1 clean` and recompiles with the collected profile:
     - **GCC:** `-fprofile-use=.deps/pgo-data -fprofile-correction`
     - **Clang:** merges `*.profraw` via `llvm-profdata merge` into `default.profdata` and compiles with `-fprofile-use=.deps/pgo-data/default.profdata`
   - Stages the final optimized binaries, bundles libraries, patches `DT_RPATH`, and runs the host `ldd` check.

> **Why PGO helps:** The compiler sees real branch probabilities, hot loops, and call frequencies across the renderer, `cgame`, `qagame`, `ui`, and audio mixer, allowing better inlining, block layout, and register allocation on top of `-O3` + LTO.

---

## 3. Stage-by-Stage Breakdown

| Stage | What `build.sh` Does |
| :--- | :--- |
| **1. Dependencies & Cache** | Verifies `pkg-config` libraries and tools (`patchelf`, `mold`, `cmake`, `ninja`, `gcc`/`clang`, etc.); installs missing RPMs via `dnf` if needed. Uses `sccache` or `ccache` for normal builds (bypassed during PGO and `--compile-db`). |
| **2. Static `mimalloc`** | Clones and builds `mimalloc` (`v3.7.2`) as a static library (`.deps/mimalloc/build/libmimalloc.a`) and links it into `RealRTCW.x86_64` with `-Wl,--whole-archive` to override `malloc`/`free`. |
| **3. Engine & Game Build** | Compiles `RealRTCW.x86_64`, `renderer_sp_opengl1_x86_64.so`, `renderer_sp_opengl2_x86_64.so`, and `main/{cgame,qagame,ui}.sp.x86_64.so` with `STEAM=1`, `-O3`, `-march=native` (or `x86-64-v3` with `--portable`), `-flto=auto` (or `-flto=thin` with `--clang`), `mold`, `-fno-semantic-interposition` (enables cross-function inlining inside `.so` modules), `-fno-plt` (eliminates PLT indirect-branch stubs on OpenGL/SDL3 calls), and `-fno-math-errno -fno-trapping-math`. |
| **4. Unit Tests (Optional)** | With `--test` or `--sanitizers`, compiles and runs `tests/test_sofia_*.c` (with ASan + UBSan when `--sanitizers` is passed). |
| **5. Staging & Launcher** | Copies binaries to `INSTALL_DIR`, compiles the native Steamshim `launcher` (`code/steamshim/launcher/steamshim_parent_linux.c`), and preserves `lib/libsteam_api.so`. |
| **6. Bundling & `DT_RPATH`** | Prunes stale `.so` files in `lib/`, explicitly bundles `libopenal.so.1` (loaded via `dlopen`), recursively copies non-system `.so` dependencies via `ldd`, and runs `patchelf --force-rpath` (`$ORIGIN/lib`, `$ORIGIN/../lib`, `$ORIGIN`) so bundled libs take priority over Steam's `LD_LIBRARY_PATH`. |
| **7. Host `ldd` Check** | Verifies on the host that every staged binary and bundled `.so` resolves all dynamic symbols cleanly. |

---

## 4. CLI Flags & Environment Variables

### CLI Flags

| Flag | Description |
| :--- | :--- |
| `--pgo` | Enable 2-pass PGO (default). |
| `--no-pgo` | Disable 2-pass PGO for fast incremental builds. |
| `--clang` | Build with `clang`/`clang++` and `-flto=thin` instead of GCC (`-flto=auto`). |
| `--portable` | Target `-march=x86-64-v3` instead of `-march=native`. |
| `--clean` | Run `make STEAM=1 clean` before compiling. |
| `--no-stage` | Skip Steam staging, library bundling, and host `ldd` checks (auto-disables PGO unless `--pgo` is explicit). |
| `--test` | Compile and run `tests/test_sofia_*.c` unit tests. |
| `--sanitizers` | Run unit tests with ASan + UBSan (implies `--test`). |
| `--compile-db` | Generate `compile_commands.json` via `bear`. |
| `--tidy` | Run `clang-tidy` on `code/sofia/*/*.c`. |
| `--format-check` | Verify `code/sofia/` and `tests/` against `.clang-format`. |

### Environment Variables

| Variable | Default | Description |
| :--- | :--- | :--- |
| `REALRTCW_PGO` | `1` | Set to `0` to disable 2-pass PGO by default. |
| `REALRTCW_PGO_DURATION` | `20` | Seconds to run the PGO training map. |
| `REALRTCW_PGO_MAP` | `escape1` | Map to load during the PGO training run. |
| `REALRTCW_INSTALL_DIR` | `/var/mnt/nvme-game-1/SteamLibrary/steamapps/common/RealRTCW` | Target Steam staging directory. |
| `REALRTCW_DISTROBOX` | `fedora` | Distrobox container name. |
| `REALRTCW_CLANG` | `0` | Set to `1` to use Clang + ThinLTO. |
| `REALRTCW_PORTABLE` | `0` | Set to `1` for `x86-64-v3` builds. |

### Common Examples

```bash
# Full 2-pass PGO build + Steam staging (default)
./build.sh

# Fast incremental build without PGO
./build.sh --no-pgo

# Longer PGO training run on a different map
REALRTCW_PGO_DURATION=45 REALRTCW_PGO_MAP=escape2 ./build.sh

# Clang + ThinLTO + PGO build
./build.sh --clang
```
