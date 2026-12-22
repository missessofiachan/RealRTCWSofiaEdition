# Upstream Merge Touchpoints (Non-Sofia Files)

Reference checklist of every file outside `code/sofia/` and `tests/` that carries Sofia Edition hooks, engine upgrades, or Linux platform additions relative to upstream `wolfetplayer/RealRTCW` (`60` non-`rend2` touchpoints across engine, game, and `renderer`, plus `code/rend2/` as a `77`-file Sofia-added directory).

> **Include convention:** Almost all Sofia hooks inside `code/<layer>/` include headers via `../sofia/<layer>/...` (or rely on `Makefile` `-I$(<LAYER>DIR)` flags). Keep those relative paths intact when resolving merge conflicts.

---

## Rebase & Merge Workflow

1. **Fetch & inspect upstream diff:**
   ```bash
   git fetch upstream
   git --no-pager diff --stat upstream/main...HEAD -- . ':!code/sofia' ':!tests' ':!docs' ':!code/rend2'
   ```
2. **Resolve conflicts by layer:** Keep upstream logic intact and re-attach the single-line `*_Sofia*` hooks listed below.
3. **Verify standalone math tests & full build:**
   ```bash
   for t in tests/test_sofia_*.c; do gcc -O2 -Wall -Wextra -Werror "$t" -lm -o /tmp/sofia_test && /tmp/sofia_test; done
   ./build.sh --test
   ./build.sh
   ```

---

## Summary by Layer

| Layer / Directory | Files | Primary Sofia Integrations |
| :--- | :---: | :--- |
| **Build & Repo Root** | `8` | `Makefile` rules, `build.sh`, `README.md`, `.deps/mimalloc`, `.gitignore`, `.clangd`, `.clang-format`, `.clang-format-ignore` |
| **Client (`code/client/`)** | `6` | Subtick input, Discord RPC, latency tracker, console `Ctrl+V`/`Ctrl+L`, OpenAL EFX occlusion/reverb/acoustics + disconnect recovery |
| **Common (`code/qcommon/`)** | `9` | Hybrid frame pacing, P-core affinity, Reflex JIT sleep, SP zero-lag, `sofia.cfg` CVar persistence, `.pk3` cache, math fast-paths, read-only CM trace & collision hardening |
| **Platform / SDL (`code/sdl/`, `code/sys/`, `code/steamshim/`)** | `5` | Wayland HiDPI, `GL_ARB_sync` post-swap fence, `m_raw` / fractional mouse / focus-loss release & late-latch, Linux Steamshim, glibc crash backtraces |
| **OpenGL 1 Renderer (`code/renderer/`)** | `7` | Merged lightmap atlases, static BSP VBOs, offscreen HDR FBOs, `GL_ARB_sync`, Contact AO, detail culling |
| **OpenGL 2 / GLSL Renderer (`code/rend2/`)** | `77` | Entire directory added in Sofia Edition (not in `upstream/main`): PBR/CSM/SSAO, SMAA 1x + software gamma, Contact AO, detail culling, tex-decode pool, decal offset fix |
| **Game (`code/game/`)** | `16` | Gradual suspicion, lightgrid visibility, tactical AI, scripted triggers, staggered Survival spawns, ballistics, movement |
| **CGame (`code/cgame/`)** | `9` | World-space waypoints, stealth detection arc, smoothstep/smootherstep animation blending, slide/parkour view |

---

## 1. Build System & Root (`8` files)

| File | Hooks & Changes |
| :--- | :--- |
| `Makefile` | Object lists (`Q3OBJ`, `Q3R2OBJ` including `tr_smaa.o` and `tr_decals.o`, `Q3R2STRINGOBJ`, `GAMEOBJ`, `CGAMEOBJ`, `REFOBJ`), `renderer_sp_opengl2_$(SHLIBNAME)` target with Linux `-z defs`, and pattern rules for `code/sofia/{client,game,cgame,renderer}/%.c` and `code/rend2/%.c`. |
| `build.sh` | Distrobox/Fedora native Linux build, static `mimalloc` + `mold` linking, `$ORIGIN/lib` bundling, and Steam staging (both `renderer_sp_opengl1_x86_64.so` and `renderer_sp_opengl2_x86_64.so`). |
| `README.md` | Sofia Edition feature overview, CVar/doc links, and build/launch instructions. |
| `.deps/mimalloc` | Local allocator dependency reference (keep out of upstream PRs; verify `.gitignore` if untracked). |
| `.gitignore` | Ignores local build/staging artifacts and dependency outputs. |
| `.clangd`, `.clang-format`, `.clang-format-ignore` | C/C++ formatting rules and `clangd` compile-flags configuration. |

---

## 2. Client (`code/client/` — `6` files)

| File | Includes | Hooks & Changes |
| :--- | :--- | :--- |
| `code/client/cl_cgame.c` | `../sofia/client/cl_sofia_latency.h` | CGame syscall/lightgrid/overlay bridge + `cl_sofiaLateLatch` pre-render camera rotation in `CG_R_RENDERSCENE`. |
| `code/client/cl_input.c` | `../sofia/client/cl_sofia_subtick.h`, `../sofia/bg_sofia_parkour_math.h` | Bypasses `m_filter` under `cl_subtickAim`, flushes attack/button edges, resets state in `CL_ClearKeys()`, provides `CL_SofiaPumpSpCmd()`, and registers `cg_sofiaQuickTurn` / `sofia_quickturn`. |
| `code/client/cl_keys.c` | — | Console `Ctrl+V` clipboard paste (`Sys_GetClipboardData`) and `Ctrl+L` clear in `Field_KeyDownEvent`. |
| `code/client/cl_main.c` | `../sofia/client/cl_sofia_discord.h`, `cl_sofia_latency.h` | Initializes, ticks, and shuts down background Discord RPC; resets latency tracker on `vid_restart` / disconnect. |
| `code/client/qal.c` | — | Exposes `qalSource3i` (`alSource3i`) under `USE_OPENAL_DLOPEN` for OpenAL EFX auxiliary sends. |
| `code/client/snd_openal.c` | `../sofia/client/snd_sofia_occlusion.h`, `snd_sofia_reverb.h`, `snd_sofia_acoustics.h` | Hooks 5-ray EFX occlusion, OpenAL Soft HRTF, 14-ray geometry-driven EFX reverb, air absorption, diffraction, micro-variation, limiter, blast ducking, device enumeration refresh, priority/audibility source stealing, `ALC_EXT_disconnect` (`0x313`) 500ms recovery, and `S_AL_SanitiseVelocity`. |

---

## 3. Common (`code/qcommon/` — `9` files)

> **Note:** Earlier wholesale Quake3e `code/qcommon/` replacements were reverted in `1eb22a70~1` so RealRTCW's `q_shared.h` struct layouts, savegames, and module ABI remain 100% compatible. Only the 9 files below carry Sofia/engine changes:

| File | Includes | Hooks & Changes |
| :--- | :--- | :--- |
| `code/qcommon/common.c` | `../sofia/qcommon/sys_sofia_asyncio.h` | Hybrid `CLOCK_MONOTONIC` frame pacing (`com_sofiaFramePacing`), Linux P-core affinity (`com_affinityMask`), Reflex JIT pre-input sleep + fence wait (`cl_sofiaLowLatency`), SP zero-lag loopback (`cl_sofiaSpZeroLag`), `sofia.cfg` startup exec (`Cvar_RegisterSofiaDefaults()`) & config write (`Cvar_WriteSofiaVariables()`), startup RAM auto-sizing for `com_hunkMegs` (`Com_AutoHunkMegs()`, `0` = auto, `size_t s_hunkTotal`), `Sys_SofiaAsyncIO_Flush()` on `Com_Error()`, and `Sys_SofiaAsyncIO_FlushAndShutdown()` in `Com_Shutdown()`. |
| `code/qcommon/cvar.c` | — | `Cvar_RegisterSofiaDefaults()`, `Cvar_IsSofiaCvar()`, and `Cvar_WriteSofiaVariables()` isolating Sofia CVars into `sofia.cfg` (out of `realrtcwconfig.cfg`). |
| `code/qcommon/qcommon.h` | — | Declares `Cvar_WriteSofiaVariables()` and `Cvar_RegisterSofiaDefaults()`. |
| `code/qcommon/files.c` | `../sofia/qcommon/fs_sofia_pk3cache_math.h`, `sys_sofia_asyncio.h` | `.pk3` central-directory disk cache (`fs_pk3Cache` / `pk3cache.dat` v2 with FNV-1a integrity), `Sys_SofiaAsyncIO_Flush()` before `pk3cache.dat` reads, and raised file/hash table limits (`MAX_FILEHASH_SIZE 4096`, `MAX_FOUND_FILES 0x4000`). |
| `code/qcommon/q_math.c` | — | Standard `sqrtf` / `fabsf` fast-paths in `Q_rsqrt`, `Q_fabs`, `VectorNormalize`, and `VectorNormalize2`. |
| `code/qcommon/cm_public.h` | — | Declares `CM_RayTraceReadOnly()` and `CM_RegisterMapLifecycleHooks()`. |
| `code/qcommon/cm_load.c` | — | Calls `CM_RegisterMapLifecycleHooks()` (`Pause`/`Resume` around `CM_ClearMap`/`CM_LoadMap`). |
| `code/qcommon/cm_trace.c` | — | `CM_RayTraceReadOnly()` (caller-owned `checkcount`) and swept-bound brush rejection for normal and read-only traces, with dynamic trace-bounds shrinking. |
| `code/qcommon/cm_patch.c` | — | ET: Legacy collision hardening (`CM_PlaneFromPoints` degenerate/NaN guard and `CM_AddFacetBevels` `sizeof(borderPlanes)` / `planeNum < 0` bounds guards). |

---

`code/server/sv_world.c` stops area-query recursion once an overflow is detected.

## 4. Platform, SDL & Steamshim (`code/sdl/`, `code/sys/`, `code/steamshim/` — `5` files)

| File | Hooks & Changes |
| :--- | :--- |
| `code/sdl/sdl_glimp.c` | Wayland HiDPI / SDL3 GLimp updates, post-swap `GL_ARB_sync` fence insertion (`R_SofiaSync_InsertPostSwapFence`), and display refresh rate queries (`SDL_GetCurrentDisplayMode`) for `cl_sofiaVrrAutoCap`. |
| `code/sdl/sdl_input.c` | Adds `m_raw` CVar controlling `SDL_HINT_MOUSE_RELATIVE_SYSTEM_SCALE`, coalesces fractional `SDL_EVENT_MOUSE_MOTION` deltas, splits pre-click motion for `cl_subtickAim`, provides `IN_SofiaPeekLateMouseDelta()` for `cl_sofiaLateLatch`, and clears key states (`Key_ClearStates()`) + releases mouse (`IN_DeactivateMouse(qfalse)`) on `SDL_EVENT_WINDOW_FOCUS_LOST`. |
| `code/sys/sys_main.c` | Captures up to 64 stack frames via `<execinfo.h>` (`backtrace()` / `backtrace_symbols()`) in `Sys_SigHandler()` and writes them via `CON_LogWrite()` and `stderr` before `Sys_ErrorDialog()` flushes `crashlog.txt`. |
| `code/sys/sys_unix.c` | Linux platform/sleep handling and native Steam Workshop (`steamapps/workshop/content/1379630`) path resolution. |
| `code/steamshim/launcher/steamshim_parent_linux.c` | Zero-SDK native Linux Steamshim launcher (`dlopen("libsteam_api.so")`). |

---

## 5. OpenGL 1 Renderer (`code/renderer/` — `7` files)

| File | Includes | Hooks & Changes |
| :--- | :--- | :--- |
| `code/renderer/tr_local.h` | `../sofia/renderer/tr_sofia_fbo.h` | Renderer structs/declarations for merged lightmap atlases, static BSP VBO caching, and offscreen FBO state. |
| `code/renderer/tr_public.h` | — | Exposes `SofiaSyncWaitQueue`, `SofiaSyncGetLastGpuFrameNs`, `SofiaSyncGetRefreshHz`, `ProjectDecal`, and `ClearDecals` on `refexport_t`. |
| `code/renderer/tr_backend.c` | `../sofia/renderer/tr_sofia_vbo.h` | Static VBO draw dispatch (`RB_SofiaVBO_TryDrawFace`) and `R_SofiaFBO_BeginScene` / `R_SofiaFBO_EndSceneAndPresent` around 3D world rendering. |
| `code/renderer/tr_bsp.c` | `../sofia/renderer/tr_sofia_vbo.h` | Lightmap atlas packing (`r_mergeLightmaps`) and static `SF_FACE` VBO building (`R_SofiaVBO_BuildWorld`, `r_vbo`). |
| `code/renderer/tr_init.c` | `../sofia/renderer/tr_sofia_vbo.h`, `tr_sofia_sync.h` | Registers `r_vbo`, `r_mergeLightmaps`, `r_sofiaFbo`, `r_hdr`, and `r_sofiaBloom`; initializes and tears down VBOs, FBOs, and `GL_ARB_sync` fences before context destruction on `R_Shutdown` / `vid_restart`; provides `RE_ProjectDecal_Stub` / `RE_ClearDecals_Stub` for `refexport_t` ABI parity. |
| `code/renderer/tr_main.c` | `../sofia/renderer/tr_sofia_vbo_math.h` | `SofiaVBO_ShouldCullDetailEntity()` distance-scaled detail culling on `RT_MODEL`. |
| `code/renderer/tr_light.c` | `../sofia/renderer/tr_sofia_rend2_math.h` | `SofiaRend2_CalcContactAO()` in `R_SetupEntityLightingGrid()`. |

---

## 6. OpenGL 2 / GLSL Renderer (`code/rend2/` — `77` files, New Directory)

> **Note:** `code/rend2/` does not exist in `upstream/main`, so it has zero upstream merge conflicts. Key Sofia-customized files inside `code/rend2/`:

| File(s) | Includes | Hooks & Changes |
| :--- | :--- | :--- |
| `tr_extensions.c`, `tr_vbo.c`, `tr_glsl.c`, `tr_world.c` | — | Extension pointer definitions, persistent tessellation streaming, GLSL program-binary cache, and stationary-view PVS leaf lookup. |
| `tr_local.h`, `tr_init.c`, `tr_fbo.c`, `tr_bsp.c`, `tr_image.c` | `../sofia/renderer/tr_sofia_texpool.h` | `R_SofiaTexPool_*` parallel map-load decode hooks, single-sampled HDR FBO (`multisample = 0`, MSAA TODO), and `r_pshadowDist 512`, `r_autoExposure 0`, `r_shadowBlur 0`, `r_toneMap`, `r_smaa` defaults/CVars. |
| `tr_main.c` | `../sofia/renderer/tr_sofia_vbo_math.h` | `SofiaVBO_ShouldCullDetailEntity()` distance-scaled detail culling on `RT_MODEL`. |
| `tr_light.c` | `../sofia/renderer/tr_sofia_rend2_math.h` | `SofiaRend2_CalcContactAO()` in `R_SetupEntityLightingGrid()`. |
| `tr_shade.c` | — | `GL_POLYGON_OFFSET_FILL` fix for `SS_DECAL` z-fighting. |
| `tr_backend.c`, `tr_smaa.c`, `tr_smaa_lut.h`, `tr_smaa_shader.h` | — | SMAA 1x anti-aliasing pass (`r_smaa`) + `RB_ApplySoftwareGamma` end-of-frame Wayland/SDL3 software gamma. |
| `tr_decals.c`, `tr_world.c` | — | ET: Legacy-inspired bounding-box projected decal ring buffer (`MAX_DECAL_PROJECTORS 512`, `RE_ProjectDecal` / `RE_ClearDecals`) hooked into `R_AddWorldSurfaces()`. |

---

## 7. Game (`code/game/` — `16` files)

| File | Includes | Hooks & Changes |
| :--- | :--- | :--- |
| `code/game/g_local.h` | `../sofia/game/g_sofia_overlay.h`, `g_sofia_stealth.h`, `g_sofia_ai.h`, `g_sofia_ballistics.h` | Shared server-side Sofia declarations. |
| `code/game/g_main.c` | `../sofia/game/g_sofia_entity_math.h` | Initializes, ticks, and shuts down Sofia game systems; skips unused slots and redundant runs for unlinked `neverFree` entities while retaining event and attachment handling. |
| `code/game/g_cmds.c` | — | Receives `sofia_light` client commands (`G_SofiaStealth_SetPlayerLight`). |
| `code/game/g_combat.c` | — | Snap-turn retaliation and combat awareness hooks (`G_SofiaAI_OnDamaged`); same-team AI-to-AI friendly-fire damage guard in `G_Damage()`. |
| `code/game/g_weapon.c` | — | Muzzle-flash visibility spike (`G_SofiaStealth_OnPlayerFire`), gunfire acoustic alerts (`G_SofiaStealth_OnGunfire`), bullet near-miss suppression & alert promotion (`G_SofiaAI_OnBulletTrace`), expectation-scaled reaction gating (`G_SofiaAI_IsReacting`), spring-damped aim tracking (`G_SofiaAI_ApplyAimTracking`), and ballistic round dispatch (`G_SofiaBallistics_Fire`). |
| `code/game/ai_cast_events.c` | `../sofia/game/g_sofia_overlay.h` | `G_SofiaOverlay_OnCampaignKill()` in `AICast_Die()` for SP campaign kill tracking. |
| `code/game/ai_cast_fight.c` | — | Modulates audible movement radius (`G_SofiaStealth_ScaleAudibleRange`) and suppresses weapon fire while pinned. |
| `code/game/ai_cast_sight.c` | — | Replaces binary sight lock with gradual suspicion accumulation (`G_SofiaStealth_FilterSight`) and post-combat de-escalation (`AICast_SofiaDeescalate` -> `G_SofiaAI_OnDeescalate`). |
| `code/game/ai_cast_think.c` | `../sofia/game/g_sofia_ai.h` | Routes AI dodges, backpedals, bounding, flanks, and squad separation steering through `Pmove` (`G_SofiaAI_ApplyMoveInput`). |
| `code/game/ai_cast_survival.c` | — | Staggers Survival wave spawns (`SURVIVAL_MAX_SPAWNS_PER_FRAME = 2`) to eliminate wave-start frame spikes; guards special waves on maps lacking `AICHAR_LOPER_SPECIAL`, enforces `spawnedThisWave` cap on triggered spawns, and uses `>=` for wave completion. |
| `code/game/ai_cast_script.c` | — | Scripted event hooks for stealth/AI state resets and secret resolution. |
| `code/game/ai_cast_script_actions.c` | — | Script action hooks for `foundsecret` and objective state tracking. |
| `code/game/g_script.c` | — | Entity script trigger hooks for multi-hop secret/exit overlay resolution. |
| `code/game/bg_public.h` | — | Declares `BG_SofiaSlide_IsActive()` and `BG_SofiaSlide_GetVisualState()`. |
| `code/game/bg_pmove.c` | `../sofia/bg_sofia_slide_math.h`, `../sofia/bg_sofia_parkour_math.h`, `../sofia/bg_sofia_input_buffer_math.h` | Transient `s_sofiaSlideState`/`s_sofiaParkourState`/`s_sofiaInputBuffer` side-tables, sprint-slide, sprint flow, 2-trace vault/mantle, timed land-roll, & `120ms` input buffering (`pm_sofiaInputBuffer`). |
| `code/game/g_active.c` | `../sofia/bg_sofia_parkour_math.h` | Scales `AICast_AudibleEvent` range on slide/parkour footsteps and applies `45%` non-lethal fall damage cushion (`pm_sofiaLandRoll`). |

---

## 8. CGame (`code/cgame/` — `9` files)

| File | Includes | Hooks & Changes |
| :--- | :--- | :--- |
| `code/cgame/cg_local.h` | `../sofia/cgame/cg_sofia_overlay.h`, `cg_sofia_stealth.h` | Shared client-game Sofia declarations. |
| `code/cgame/cg_public.h` | — | Declares `CG_R_LIGHTFORPOINT` engine import enum. |
| `code/cgame/cg_syscalls.c` | — | Implements `trap_R_LightForPoint` syscall wrapper. |
| `code/cgame/cg_main.c` | — | Registers Sofia `cgame` overlay, stealth HUD, and animation smoothing CVars. |
| `code/cgame/cg_draw.c` | — | Renders world-space waypoints (`CG_DrawSofiaOverlay`) and the crosshair stealth arc (`CG_DrawSofiaStealthHud`). |
| `code/cgame/cg_servercmds.c` | — | Parses `sofia_markers` and `sofia_stealth` server commands. |
| `code/cgame/cg_players.c` | `../sofia/cgame/cg_sofia_anim.h` | Applies smoothstep/smootherstep `backlerp` easing and `75ms` non-firing pose blend floor. |
| `code/cgame/cg_weapons.c` | `../sofia/cgame/cg_sofia_anim.h`, `../sofia/bg_sofia_parkour_math.h` | Applies `CG_SofiaCalcWeaponBacklerp()`, `CG_SofiaShouldSmoothWeapSwitch()`, `CG_SofiaWeapTransitionTime()`, `CG_SofiaTriggerBlastPunch()`, `CG_SofiaApplyBlastPunch()`, and parkour sprint/vault weapon tuck. |
| `code/cgame/cg_view.c` | `../sofia/bg_sofia_slide_math.h` | Applies damped camera roll and temporary FOV kick during active slides (`pm_sofiaSlide`). |
