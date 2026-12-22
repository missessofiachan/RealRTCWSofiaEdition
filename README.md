# RealRTCW — Sofia Edition

A modular, native-Linux, tactical-AI, modern-acoustics, and GLSL-rendered fork of [RealRTCW](https://www.moddb.com/mods/realrtcw-realism-mod), built on `iortcw` and `rtcw-sp` with selected `Quake3e` engine improvements.

Sofia Edition modernizes the single-player *Return to Castle Wolfenstein* engine with the upstream OpenGL (`opengl1`) renderer (ahead of a planned Vulkan backend), microsecond frame pacing, a vendor-agnostic Reflex-style low-latency pipeline, cached OpenAL Soft EFX occlusion and reverb, an immutable-OS-friendly Linux build setup, and overhauled stealth, combat AI, and world-space navigation—while preserving savegame, collision, and native module compatibility with upstream RealRTCW.

## Documentation

| File | Contents |
| :--- | :--- |
| [docs/SOFIA_CVARS.md](docs/SOFIA_CVARS.md) | Console variable (`CVar`) reference and defaults |
| [docs/SOFIA_EDITION_PORTING_GUIDE.md](docs/SOFIA_EDITION_PORTING_GUIDE.md) | Architecture notes, math specifications, and porting guide |
| [docs/PROJECT_STRUCTURE.md](docs/PROJECT_STRUCTURE.md) | Repository layout and `code/sofia/` module breakdown |
| [docs/UPSTREAM_MERGE_TOUCHPOINTS.md](docs/UPSTREAM_MERGE_TOUCHPOINTS.md) | Non-Sofia upstream files touched for rebases |
| [docs/ROADMAP_TODOS.md](docs/ROADMAP_TODOS.md) | Prioritized manual TODO checklist (reverted fixes, ET: Legacy, Quake3e & AAA roadmap) |
| [docs/BUILD_AND_PGO.md](docs/BUILD_AND_PGO.md) | Native Linux Distrobox build pipeline, 2-pass PGO workflow, and `build.sh` reference |

## Sofia Edition Changes

### Input, Latency & Frame Pacing
- **Low-latency pipeline (`cl_sofiaLowLatency`):** Vendor-agnostic `GL_ARB_sync` fence ring and Just-In-Time (JIT) pre-input sleep, automatic VRR frame-rate capping (`cl_sofiaVrrAutoCap`), SP loopback zero-lag command pumping (`cl_sofiaSpZeroLag`), and visual-only pre-render camera late-latch (`cl_sofiaLateLatch`).
- **Frame pacing & CPU affinity:** Hybrid `CLOCK_MONOTONIC` + `nanosleep` frame pacing (`com_sofiaFramePacing`) paired with `com_affinityMask` (`auto` Linux P-core pinning via `cpu_capacity`/`cpuinfo_max_freq` or a manual bitmask).
- **Subtick aim, raw mouse & console QoL:** Fractional `SDL_EVENT_MOUSE_MOTION` coalescing (`sdl_input.c`) with sub-frame left-click splitting (`CL_SofiaSubtickShouldSplitClick`), zero-smoothing attack-edge packet flushing (`cl_subtickAim`, `cl_sofia_subtick_math.h`), `m_raw` relative-scale toggle, SDL3 `SDL_EVENT_WINDOW_FOCUS_LOST` key-clear/mouse release, and console `Ctrl+V` paste / `Ctrl+L` clear (`cl_keys.c`).

### Renderer & Core Engine
- **Upstream `opengl1` renderer restored (`cl_renderer opengl1`):** The `rend2` (`opengl2`) experiment was retired after `sofia_perf.log` isolated 1.3 s / +1.14 GB stalls to `rend2`'s `render_endframe`; upstream `code/renderer/` (`renderer_sp_opengl1_x86_64.so`) is restored while a Vulkan renderer is planned next.
- **Single-writer async disk I/O (`sys_sofia_asyncio`):** Offloads atomic writes, file appends, and screenshot encoding to a 32-slot FIFO background thread with synchronous `Com_Shutdown` / `Com_Error` flush.
- **Default-on CPU/GPU/memory/storage profiler (`com_sofia_profiler`):** Tracks rolling 256-frame FPS (`avg`, `1% low`, `0.1% low`), CPU zones, GPU frame time, page faults/RSS/hunk free, and `FS_Read` storage I/O. Automatically classifies stalls (`sofia_stalls`), logs sessions/stalls/summaries to `sofia_perf.log`, and exports Perfetto/Chrome traces via `sofia_prof_dump` (disabled automatically during PGO training in `build.sh`).
- **Linux crash backtraces (`Sys_SigHandler`):** Captures up to 64 glibc stack frames (`backtrace()` / `backtrace_symbols()`) on fatal signals (e.g., Signal 11) and persists them into `crashlog.txt` and `stderr`.
- **Upstream `opengl1` renderer:** Uses `renderer_sp_opengl1_x86_64.so` (`code/renderer/`).
- **Self-documenting `sofia.cfg`:** All Sofia Edition CVars (gameplay, AI, stealth, parkour, overlays, `com_maxfps`, sound/OpenAL EFX, optimizations, and latency) are pre-registered on startup and written into 5 organized sections in `sofia.cfg` with aligned inline `// ...` descriptions, keeping `wolfconfig.cfg` clean.
- **Client-side animation smoothing (`cg_sofiaSmoothAnim`):** Hermite smoothstep and Perlin smootherstep `backlerp` easing with frame-rate-independent delta clamping, velocity/stance-scaled curves, eased ADS/reload/swap hand transitions (`60ms` ADS / `75ms` reload-swap / `55ms` interrupt handoff), and critically-damped muzzle blast punch on heavy weapons (zero impact on server hitboxes or fire rates).
- **Core fast-paths, RAM auto-sizing, collision hardening & filesystem limits:** `sqrtf`/`fabsf` math replacements in `q_math.c`, startup RAM auto-sizing for `com_hunkMegs` (`0` = auto, `size_t` overflow-safe `s_hunkTotal` in `common.c`), ET: Legacy collision hardening (`cm_patch.c` NaN/bevel guards and `cm_trace.c` dynamic `CM_CalcTraceBounds`), and raised `.pk3` hash/directory limits in `files.c` (`MAX_FILEHASH_SIZE 4096`, `MAX_FOUND_FILES 0x4000`, plus atomic `pk3cache.dat` v2 with FNV-1a integrity verification via `fs_pk3Cache`).
- **Collision & server fast paths:** Normal and read-only acoustic ray traces reject brushes outside their swept bounds; the server skips unused entity slots and redundant runs for unlinked `neverFree` entities, while preserving event handling, and stops area-query traversal after detecting a full result list.

### Ballistics & Gunplay
- **WW2 weapon ballistics:** Full-arsenal velocity-driven projectile flight gated on `g_sofiaBallistics 1` and `g_realism != 0`—featuring per-weapon cartridge velocities, exponential aerodynamic drag, midpoint gravity, per-weapon battle-zero sight elevation, kinetic damage drop-off, and subsonic profiles.
- **Shotgun pellet & spread behavior:** Multi-pellet spread cones (distinguishing pump/trench vs. semi-auto shotguns) with stronger long-range drag and drop.
- **Muzzle-to-sightline convergence:** Traces the camera sightline to converge muzzle trajectories and shotgun cones onto the true aim point with low-cover clearance checks.

### Tactical Movement & Traversal
- **Balanced Tactical Sprint-Slide (`pm_sofiaSlide`):** Crouch while sprinting to slide into cover with an upfront stamina cost, `1.25s` post-slide cooldown, downhill/uphill slope physics, `18%` lateral carving, jump-cancel speed clamping (no bunny-hop stacking), ADS blocking + hipfire spread penalty, damped camera roll/FOV kick, and `g_sofiaStealth` surface-aware noise.
- **Short-Window Input Buffering (`pm_sofiaInputBuffer`):** `120ms` rising-edge buffer for jump, semi-auto/bolt-action/shotgun/melee/throw fire, weapon switch, reload, and quick grenade, with conflict cancellation (switch clears fire/reload; reload clears fire) and reset on death/respawn.
- **Momentum-Driven Sprint Flow (`pm_sofiaSprintFlow`, `pm_sofiaParkour`):** Smoothstep sprint acceleration ramp (`0.72s`), cornering momentum preservation/bleed, 3-tier weapon-weight agility (`Light` / `Medium` / `Heavy`), figure-8 stride camera bob, turn banking, and spring-damped tactical weapon tuck.
- **Hardened Vault & Ledge Mantle (`pm_sofiaVault`):** Deterministic 2-trace ledge detector with Quick Vault (`19–36u`, `0.28s`, `10%` stamina) and Ledge Mantle (`37–56u`, `0.48s`, `20%` stamina, weapon lowered), strictly capped at `56u` with `CONTENTS_PLAYERCLIP`/`SURF_SKY`/`SURF_NODRAW` filtering, full clearance checks, `0.60s` cooldown, Heavy-weapon lockout, and early Cancel-to-Drop (`< 50%` progress).
- **Timed Landing Cushion (`pm_sofiaLandRoll`):** Pre-land crouch buffer (`250ms`) reducing non-lethal fall damage by `45%` (lethal falls untouched) with a damped pitch-nod and `0.35s` ADS recovery.
- **Smooth 180° Quick-Turn (`cg_sofiaQuickTurn`):** Bindable `sofia_quickturn` command executing an ease-in-out `180°` yaw pivot over `0.18s` with `0.5s` cooldown and mouse-flick cancellation.

### Tactical AI & Stealth
- **Stealth overhaul (`g_sofiaStealth`):** Gradual suspicion (`-0.04/s` decay, `30s` combat de-escalation), `1.5x` high-alert memory, hoisted per-tick BSP lightgrid shadow visibility (`R_LightForPoint`), **dynamic light-aware visibility** (`G_SofiaStealth_SampleDynamicLights` with `CONTENTS_SOLID` LOS occlusion and inverse-distance-squared falloff), **server-side sun-ray shadow checks** (2-sample chest/head `CONTENTS_SOLID` trace against sky sun angles), crouch/speed/muzzle-flash visibility, cached surface-aware footstep noise propagation, **pre-combat body discovery & open-door suspicion** (radio check-in + `AISTATE_QUERY` without revealing player position), **acoustic distraction lures** (knife-clanks & suppressed wall-impacts via `G_SofiaStealth_OnDistractionLure` pulling the single closest guard), and **acoustics-coupled gunfire investigation** (5-ray clear/diffracted/occluded path evaluation)—covered by standalone C unit tests in `tests/`.
- **Combat AI (`g_sofiaAI`):**
  - **Core & Squad Coordination:** 4-tier distance/interrupt staggering, bullet near-miss suppression and pinning (with hysteresis), `2s` radio alert delay, cached friendly-fire line-of-fire checks, grenade/melee dodging, reload cover, door sense, inventory-gated flushing grenades, cover-to-cover bounding, dynamic squad role slots, and doorway-oriented acoustic flank cues.
  - **Human-Like Tactical AI ("Turing Test" Layer):** Expectation-scaled reaction times (`200–250ms` holding angle, `300–400ms` peripheral, `450–650ms` rear flank/drop, `150–200ms` flinch floor), spring-damped aim tracking (strafe lag, reversal overshoot, burst tightening), velocity-extrapolated LKP with shadow/silent double-back gullibility, deterministic personality seeds (`Anchor` / `Flanker` / `Sprinter`), anti-repeat peek memory (`5–8s` hot-spot penalty), doorway "pie-ing" during LKP searches, and post-combat nervous de-escalation (top-off reloads, corner sweeps, fallen ally checks).
  - **Next-Gen Tactical AI:** Normalized `[0.0, 1.0]` **Utility-Based Decision Scorer** with weapon-range curves, inertia, safety gates, and anti-camping staleness breaker; **Audible Squad Tactics** (`g_sofiaAiCallouts`) using spatialized RTCW voice barks with anti-spam cooldowns; **Expanding & Pruned LKP Belief Model** with 8-sector angular bitmask clearing; **Dynamic Scripting** (`g_sofiaDynamicScripting`) + **1D AI Director** (`g_sofiaDirector`, `BUILD_UP` / `PEAK` / `RELAX`); **OCC Morale & Fear Appraisal** (`g_sofiaMorale`); **Room-Level Symbolic Portal Planner** (`g_sofiaRoomPlanner`); and opt-in **JSONL Combat Telemetry** (`g_sofiaAiTelemetry`).
- **Enemy exemptions & hardcore scaling:** Automatic tactical-AI exemption for mindless/beast enemies, optional boss/super-soldier exemption (`g_sofiaExemptBosses`), and 4-tier hardcore AI scaling (`g_sofiaAiHardcore 4` default: tighter accuracy, faster reactions, suppression resistance, and wider stealth hearing).
- **Survival & squad cohesion fixes:**
  - **Survival wave-stall guards:** Maps missing `AICHAR_LOPER_SPECIAL` entities safely fall back to normal waves, triggered spawns respect the `spawnedThisWave` cap, and wave completion uses `>=` (see [docs/SURVIVAL_SPAWN_FIXES.md](docs/SURVIVAL_SPAWN_FIXES.md)).
  - **Squad separation steering:** Same-team living AI automatically nudge apart when overlapping or crowded (`G_SofiaAI_ApplyMoveInput()`).
  - **AI anti-friendly-fire guard:** Same-team AI no longer damage each other with stray fire or splash in `G_Damage()`, complementing the line-of-fire hold check.
  - **Near-miss stealth alert:** Suppressed/unheard shots passing within `96` units promote relaxed/query guards to `AISTATE_ALERT` facing the near-miss point without revealing the shooter's exact position.

### OpenAL Soft Acoustics
- **Background acoustics worker (`snd_sofia_worker`):** Offloads 5-ray occlusion and 14-ray reverb dome probes onto a persistent `pthread` using read-only `CM_RayTraceReadOnly` (worker-private `checkcount`), map-load pause/resume barriers, and CPU affinity separation.
- **Cached EFX sound occlusion & HRTF:** Rate-limited 5-ray material-aware low-pass occlusion through world geometry and dynamic `SOLID_BMODEL` doors (250ms TTL, movement-threshold & FNV-1a bmodel invalidation, EFX delta elision; `s_sofiaOcclusion`, `s_sofiaOcclusionStrength`, `s_sofiaOcclusionDoors`, `s_sofiaOcclusionDebug`) alongside optional OpenAL Soft HRTF (`s_sofiaHRTF`).
- **Throttled EFX geometry reverb:** 14-ray dome-probed continuous `EAXREVERB` with stationary skip and per-parameter upload elision (`s_sofiaReverb`, `s_sofiaReverbStrength`, `s_sofiaReverbDebug`) coupled with per-source occlusion sends and underwater damping.
- **OpenAL disconnect recovery & velocity sanitization:** `ALC_EXT_disconnect` (`0x313`) 500ms hot-plug recovery poll (`snd_restart`) and `S_AL_SanitiseVelocity` clamping/NaN guards (`snd_openal.c`).
- **OpenAL device selection and source priority:** Inspect `s_alAvailableDevices`, set `s_alDevice` to a listed name, and run `snd_restart`; an empty name selects the default. When sources are exhausted, lower-priority and less audible sounds are preferred for eviction.
- **Acoustics suite:** Distance air absorption (`s_sofiaAirAbsorption`), doorway/corner diffraction (`s_sofiaDiffraction`), anti-repetition pitch/gain micro-variation (`s_sofiaMicroVar`), cached volumetric source radius (`s_sofiaSourceRadius`), output limiter (`s_sofiaLimiter`), and blast concussion + priority mix-bus ducking (`s_sofiaBlastDuck`, dipping ambient loops `3–6 dB` on nearby explosions and voice/AI callouts).

### Navigation, HUD & Social
- **World-space waypoints:** Subtle pip-by-default, single-focus hover-to-reveal markers for Treasures (`cg_sofiaTreasureOverlay`), Secrets (`cg_sofiaSecretOverlay`), Level Entry/Exit (`cg_sofiaNavOverlay`), and Objectives (`cg_sofiaObjectiveOverlay`).
- **4K / Native Resolution Modes:** `2560x1440 (16:9)` and `3840x2160 (16:9)` are selectable directly in the Resolution menu.
- **Off-thread Discord Rich Presence (`cl_sofiaDiscordRPC`):** Lock-free / `trylock` background `pthread` Unix-socket IPC client with main-thread `fs_game`/`description.txt` mod detection, `g_gameskill`/`g_realism` difficulty badges, full historical WW2 weapon-name formatting across the RealRTCW arsenal, themed UTF-8 emojis, `assets` tooltips, UTF-8-safe JSON escaping, immediate `"activity":null` clear on disable, and map/wave formatting across Base, *Cursed Sands*, ET SP, *The Dark Army*, and Survival.

### Linux Build & Steam Integration
- **Native Linux build script (`build.sh`):** Immutable-OS-friendly build pipeline (`Bazzite` / `Distrobox`) with **2-pass PGO enabled by default** (instrumented build → isolated 20s `escape1` 360° camera-sweep training run with `cl_skipBriefing 1` → profile-guided rebuild), linking with `mold` and statically linked `mimalloc`, compiled with `-O3 -march=native -flto=auto -fno-semantic-interposition -fno-plt`, `$ORIGIN/lib` `DT_RPATH` bundling, host `ldd` verification, and Wayland HiDPI 4K scaling. See [docs/BUILD_AND_PGO.md](docs/BUILD_AND_PGO.md) for full details.
- **Steam Workshop & zero-SDK Steamshim:** Resolves Linux `steamapps/workshop/content/1379630` directly and launches via `./launcher # %command%` for native Steam Achievements and Rich Presence.

## Building & Running

```bash
# Full 2-pass PGO build + Steam staging + host ldd verification (default)
./build.sh

# Fast incremental build without PGO
./build.sh --no-pgo

# Clang + ThinLTO + 2-pass PGO build
./build.sh --clang

# Build and run standalone Sofia math unit tests (tests/test_sofia_*.c)
./build.sh --test

# Portable x86-64-v3 build (avoids host-specific SIMD instructions)
./build.sh --portable
```

Set your Steam Launch Options to:

```text
./launcher # %command%
```

## Upstream RealRTCW Base

Sofia Edition retains the upstream RealRTCW feature set:
- **Engine & Platform:** Full `iortcw` feature set with widescreen support, SDL3 backend, Steam integration (Achievements, Stats, Workshop, Rich Presence), FFmpeg video playback, raised engine limits, custom `BSPC` / `BSPCUI` tools, foliage rendering, atmospheric effects, and extended scripting / `.aidefaults` / `.weap` systems.
- **Gameplay & QoL:** Expanded weapon arsenal, Survival mode, restored console-port content, modular HUD, subtitles, weapon wheel, improved localization, gamepad aim assist, `.pk3` gating via CVars, and upstream bug fixes.

### Upstream Links & Packages
- **Steam:** https://store.steampowered.com/app/1379630/RealRTCW/
- **GOG:** https://www.gog.com/en/game/realrtcw
- **ModDB:** https://www.moddb.com/mods/realrtcw-realism-mod
- **Arch Linux (AUR)** *(maintained by M0Rf30)*: https://aur.archlinux.org/packages/realrtcw/
- **openSUSE:** https://build.opensuse.org/package/show/games/realrtcw

### Original id Software README
The original id Software README from the RTCW source release is preserved as `README.txt` in the source tree.