# RealRTCW — Sofia Edition: Project Structure

Overview of the repository layout, isolated Sofia Edition modules (`code/sofia/`), upstream engine/game directories, and standalone unit tests.

---

## Top-Level Layout

```text
RealRTCWSofiaEdition/
├── build.sh                        # Distrobox/Fedora native build, mimalloc/mold link & Steam staging
├── Makefile                        # Main engine, renderer, and game/cgame/ui build rules
├── README.md                       # Project overview, feature summary, and quick start
├── agent.md                        # Agent instructions and repo conventions
├── .clangd / .clang-format         # C/C++ formatting and clangd compile flags config
├── docs/
│   ├── PROJECT_STRUCTURE.md        # This file
│   ├── ROADMAP_TODOS.md            # Prioritized engineering roadmap and manual TODO checklist
│   ├── SOFIA_CVARS.md              # Sofia Edition console variables reference
│   ├── SOFIA_EDITION_PORTING_GUIDE.md  # Architecture, math specs, and cross-engine porting guide
│   ├── SURVIVAL_SPAWN_FIXES.md     # Survival wave spawn staggering and cap analysis
│   ├── UPSTREAM_MERGE_TOUCHPOINTS.md   # Non-Sofia files touched for upstream RealRTCW merges
│   └── UZDOOM_ZSCRIPT_PORTING_GUIDE.md # Universal UZDoom ZScript 4.12+ porting guide
├── code/                           # Engine, Sofia modules, game logic, renderer, and bundled libs
├── main/                           # Base game assets, loadouts, and UI menus
├── main_custom_maps/               # Custom map assets and configs
├── media/                          # Media resources
├── misc/                           # Packaging and platform helper files
├── sdk/                            # Map/BSP compiler tools (e.g. rtcw-bspc-custom)
└── tests/                          # Standalone C unit tests for Sofia *_math.h headers
```

---

## `code/` Breakdown

### Sofia Edition Modules (`code/sofia/`)

All Sofia Edition subsystems are isolated under `code/sofia/<layer>/` and wired into upstream files via minimal hooks (see `docs/UPSTREAM_MERGE_TOUCHPOINTS.md`). Pure algorithms live in standalone `*_math.h` headers for host-side testing.

| Layer | Module Files | Responsibility |
| :--- | :--- | :--- |
| **Client** (`code/sofia/client/`) | `cl_sofia_discord.{h,c}` | Off-thread `pthread` Discord Unix-socket Rich Presence |
| | `cl_sofia_subtick.{h,c}` | Zero-smoothing attack-edge packet flush (`cl_subtickAim`) |
| | `cl_sofia_latency_math.h`, `cl_sofia_latency.{h,c}` | Reflex-style JIT pre-input sleep, VRR auto-cap, SP zero-lag, & pre-render camera late-latch |
| | `snd_sofia_occlusion_math.h`, `snd_sofia_occlusion.{h,c}` | 5-ray material-aware OpenAL EFX low-pass occlusion & HRTF |
| | `snd_sofia_reverb_math.h`, `snd_sofia_reverb.{h,c}` | 14-ray geometry-driven continuous OpenAL EFX reverb |
| | `snd_sofia_acoustics_math.h`, `snd_sofia_acoustics.{h,c}` | Air absorption, doorway diffraction, micro-variation, source radius, limiter, & blast ducking |
| | `snd_sofia_worker_math.h`, `snd_sofia_worker.{h,c}` | Background acoustics worker thread, read-only raycast jobs, & door AABB intersection |
| | `cl_sofia_subtick_math.h` | Pure-C subtick edge detection & rate-limited flush helpers |
| | `cl_sofia_discord_math.h` | UTF-8-safe Discord RPC card formatting, `g_sofiaWeaponNames[]` / `SofiaDiscord_FormatWeaponName()`, mod/difficulty badges, & JSON builders |
| `code/sofia/qcommon/` | `sys_sofia_asyncio.{h,c}`, `fs_sofia_pk3cache_math.h`, `com_sofia_profiler_math.h`, `com_sofia_profiler.{h,c}` | Single-writer 32-slot async disk I/O worker thread, shutdown flush, `pk3cache.dat` v2 FNV-1a integrity, & default-on CPU/GPU/memory/storage profiler with stall classification, `sofia_perf.log`, and Perfetto trace export |
| **Renderer** (`code/sofia/renderer/`) | `tr_sofia_vbo_math.h`, `tr_sofia_vbo.{h,c}` | `O(1)` hash-indexed static BSP `SF_FACE` VBO caching (`r_vbo`) & merged lightmap atlases (`r_mergeLightmaps`) |
| | `tr_sofia_fbo_math.h`, `tr_sofia_fbo.{h,c}` | Offscreen 16-bit HDR/MSAA FBO pipeline (`r_sofiaFbo`, `r_hdr`, `r_sofiaBloom`) |
| | `tr_sofia_sync.{h,c}` | Vendor-agnostic `GL_ARB_sync` fence ring buffer & GPU queue cap (shared by `opengl1` & `opengl2`) |
| | `tr_sofia_texpool_math.h`, `tr_sofia_texpool.{h,c}` | Parallel map-load `TGA`/`JPG` texture decoding worker pool for `rend2` |
| | `tr_sofia_rend2_math.h`, `tr_sofia_dlight_shadow_math.h` | Pure-C CSM texel snapping, bloom mip sizing, Fresnel, & dlight shadow slot/attenuation math |
| **Game** (`code/sofia/game/`) | `g_sofia_ai_math.h`, `ai_sofia_utility.h`, `ai_sofia_belief.h`, `ai_sofia_director.h`, `ai_sofia_morale.h`, `ai_sofia_planner.h`, `ai_sofia_telemetry.h`, `g_sofia_ai.{h,c}` | Tactical AI (4-tier staggering, suppression/pinning, Turing Test humanization, utility scorer, LKP belief volume, dynamic scripting, 1D director, morale, room planner, telemetry) |
| | `g_sofia_ballistics_math.h`, `g_sofia_ballistics.{h,c}` | Full-arsenal WW2 projectile ballistics (small arms always on), exponential drag, midpoint gravity, battle-zeroing, kinetic damage drop-off, & subsonic profiles |
| | `g_sofia_stealth_math.h`, `g_sofia_stealth.{h,c}`, `g_sofia_acoustic_path_math.h` | Lightgrid + sun-ray shadow visibility, surface-aware noise, acoustic path evaluation, & suspicion decay |
| | `g_sofia_overlay.{h,c}` | Server-side entity scanning for treasures, secrets, exits, and objectives |
| **Shared Movement** (`code/sofia/`) | `bg_sofia_slide_math.h` | Pure-C tactical sprint-slide physics, slope boost, stamina/cooldown gates, & camera-tilt math |
| | `bg_sofia_input_buffer_math.h` | Pure-C `120ms` rising-edge input buffering, single-consume, & conflict cancellation math |
| | `bg_sofia_parkour_math.h` | Pure-C sprint flow, weapon-weight tiers, vault/mantle classification, land-roll, & 180° quick-turn math |
| **CGame** (`code/sofia/cgame/`) | `cg_sofia_anim_math.h`, `cg_sofia_anim.{h,c}` | Hermite/Perlin `backlerp` easing & `75ms` non-firing pose cross-fade |
| | `cg_sofia_overlay.{h,c}` | World-space waypoint projection & hover-to-reveal HUD markers |
| | `cg_sofia_stealth.{h,c}` | Directional `28px` radial crosshair detection arc |

---

### Upstream Engine & Game Layers

* `code/client/` — Native client engine, input (`cl_input.c`), OpenAL backend (`snd_openal.c`, `qal.{h,c}`), and CGame bridge (`cl_cgame.c`)
* `code/server/` — Dedicated/local server, snapshot generation, and entity management
* `code/qcommon/` — Shared engine utilities, `cm_*` collision/BSP tracing (including ET: Legacy NaN/bevel hardening in `cm_patch.c`, `cm_trace.c`), filesystem & `.pk3` cache (`files.c`), `sofia.cfg` CVar persistence (`cvar.c`), hybrid frame pacing & P-core affinity (`common.c`), and `sqrtf`/`fabsf` math fast-paths (`q_math.c`)
* `code/renderer/` — OpenGL 1 renderer (`tr_backend.c`, `tr_bsp.c`, `tr_init.c`)
* `code/rend2/` — Sofia-added OpenGL 2 / GLSL PBR renderer (`renderer_sp_opengl2_x86_64.so`, selectable via `cl_renderer opengl2`, not in upstream RealRTCW), including SMAA 1x + software gamma (`tr_smaa.c`, `tr_smaa_lut.h`, `tr_smaa_shader.h`)
* `code/game/` — Server-side game logic (`qagame`), AI cast system (`ai_cast_*.c`), and Survival mode (`ai_cast_survival.c`, `g_survival*.{h,c}`)
* `code/cgame/` — Client-side game logic (`cgame`), HUD rendering (`cg_draw.c`), and player/weapon animation (`cg_players.c`, `cg_weapons.c`)
* `code/ui/` — In-game UI & menus (`ui`)
* `code/sdl/` — SDL3 window/GLimp (`sdl_glimp.c`), fractional mouse coalescing (`sdl_input.c`), and audio backend
* `code/sys/` — OS-specific platform layer and native Steam Workshop path resolution (`sys_unix.c`)
* `code/steam/` & `code/steamshim/` — Steamworks integration and zero-SDK native Linux Steamshim launcher (`steamshim_parent_linux.c`)
* `code/botlib/` & `code/botai/` — Bot/AI navigation library (AAS) and shared AI headers (`botai.h`)
* `code/splines/` — Camera/entity spline interpolation

---

### Bundled Third-Party Libraries & Tools

* `code/AL/` — OpenAL / EFX headers
* `code/SDL3/`, `code/curl-7.60.0/`, `code/freetype-2.9/`, `code/jpeg-8c/`, `code/libogg-1.3.3/`, `code/libvorbis-1.3.6/`, `code/opus-1.2.1/`, `code/opusfile-0.9/`, `code/zlib-1.2.11/`
* `code/libs/` — Prebuilt platform binaries (`linux32`, `linux64`, `macosx`, `win32`, `win64`)
* `code/tools/` — `lcc` & `asm` QVM/bytecode tools

---

## `tests/`

Standalone C unit test suites for all `*_sofia_*_math.h` headers (compile directly with `gcc -O2 -Wall -Wextra -Werror <file> -lm`):

| Test Harness | Tested Header | Coverage |
| :--- | :--- | :--- |
| `tests/test_sofia_acoustic_path.c` | `g_sofia_acoustic_path_math.h` | Clear/diffracted/occluded acoustic path evaluation, open/closed doors, material weights |
| `tests/test_sofia_acoustics.c` | `snd_sofia_acoustics_math.h` | Air absorption, doorway diffraction, micro-variation, source radius, blast ducking |
| `tests/test_sofia_ai.c` | `g_sofia_ai_math.h` | Suppression, pin hysteresis, 4-tier bucketing, squad slots, bounding pairs, LKP offsets, Turing Test math |
| `tests/test_sofia_ai_tactics.c` | `ai_sofia_utility.h`, `ai_sofia_belief.h`, `ai_sofia_director.h` | Utility scorer, LKP belief expansion/pruning, dynamic scripting weights, 1D AI Director |
| `tests/test_sofia_ai_wave2.c` | `ai_sofia_morale.h`, `ai_sofia_planner.h`, `ai_sofia_telemetry.h` | OCC morale appraisal/hysteresis, symbolic portal planner, JSONL telemetry ring buffer |
| `tests/test_sofia_ballistics.c` | `g_sofia_ballistics_math.h` | Gravity drop, drag, stepped segment traces, & shotgun spread math |
| `tests/test_sofia_anim.c` | `cg_sofia_anim_math.h` | Linear/smoothstep/smootherstep easing and pose transition floor clamping |
| `tests/test_sofia_dlight_shadow.c` | `tr_sofia_dlight_shadow_math.h` | Dlight priority scoring, 2-slot hysteresis, face culling, windowed inv-sq attenuation |
| `tests/test_sofia_fbo.c` | `tr_sofia_fbo_math.h` | Tone-mapping curves, bloom threshold/weights, HDR/MSAA clamping |
| `tests/test_sofia_latency.c` | `cl_sofia_latency_math.h` | Asymmetric CPU/GPU envelope tracking, VRR auto-cap, JIT pre-input sleep, p95 telemetry |
| `tests/test_sofia_occlusion.c` | `snd_sofia_occlusion_math.h` | Material transmission weights, 5-ray probe aggregation, cache TTL/invalidation, EFX gain/gainHF |
| `tests/test_sofia_pk3cache.c` | `fs_sofia_pk3cache_math.h`, `tr_sofia_vbo_math.h` | `pk3cache.dat` v2 header/FNV-1a round-trip, corruption rejection, VBO hash-table sizing |
| `tests/test_sofia_rend2.c` | `tr_sofia_rend2_math.h` | CSM texel snapping, auto-exposure clamping, bloom mip dims, soft particles, Fresnel, fog inscatter |
| `tests/test_sofia_reverb.c` | `snd_sofia_reverb_math.h` | Surface absorption, 14-ray dome reduction, stationary/teleport probe gating, EAXREVERB bounds |
| `tests/test_sofia_stealth.c` | `g_sofia_stealth_math.h` | Visibility scaling, lightgrid + sun-ray shadow math, suspicion accumulation/decay, gunfire occlusion |
| `tests/test_sofia_subtick.c` | `cl_sofia_subtick_math.h` | Subtick attack edge detection, rate-limiting, & clock-jump handling |
| `tests/test_sofia_discord.c` | `cl_sofia_discord_math.h` | RPC state parsing, mod/difficulty formatting, UTF-8-safe JSON truncation, & card builders |
| `tests/test_sofia_worker.c` | `snd_sofia_worker_math.h` | Ray-vs-AABB door intersection, map-generation currency, & worker lifecycle |
| `tests/test_sofia_texpool.c` | `tr_sofia_texpool_math.h` | Worker count sizing, name hashing, 64 MB cap, & pure-memory TGA decoding |
| `tests/test_sofia_asyncio.c` | `sys_sofia_asyncio.c` | Atomic write, FIFO append, TGA screenshot encode, & `FlushAndShutdown` |
| `tests/test_sofia_profiler.c` | `com_sofia_profiler_math.h` | Rolling frame/FPS percentiles, stall detection & classification, ring wraparound, GPU/memory/storage stats, & slow file event ring |
| `tests/test_sofia_slide.c` | `bg_sofia_slide_math.h` | Trigger gating, stamina/cooldown, slope & flat speed caps, jump-cancel clamp, & camera roll/FOV |
| `tests/test_sofia_input_buffer.c` | `bg_sofia_input_buffer_math.h` | Rising-edge recording, `120ms` expiration, single-consume, conflict cancellation, & death/respawn reset |
| `tests/test_sofia_parkour.c` | `bg_sofia_parkour_math.h` | Sprint flow/weights, vault/mantle classification, 45% non-lethal fall reduction, & 180° quick-turn |
| `tests/test_sofia_survival_and_squad.c` | `ai_cast_survival.c` / `g_sofia_ai.c` invariants | Special-wave Loper guard, `spawnedThisWave` cap, wave completion, AI friendly-fire block, & squad separation nudge |
