# Upstream Merge Touchpoints (Non-Sofia Files)

This document lists every upstream engine/game file outside `code/sofia/` that contains Sofia Edition hooks or fixes. Use this as a checklist when merging upstream RealRTCW updates.

> **Include convention:** Almost all Sofia hooks in `code/<layer>/` include headers via `../sofia/<layer>/...` (or rely on `Makefile` `-I$(<LAYER>DIR)` flags), which is important to keep in mind when resolving merge conflicts.

## Build System
- `Makefile` — Object lists (`Q3OBJ`, `GAMEOBJ`, `CGAMEOBJ`, `REFOBJ`) and pattern rules for `code/sofia/{client,game,cgame,renderer}/%.c`.
- `build.sh` — Distrobox/Fedora native Linux build, `mimalloc`/`mold` linking, and Steam staging script.

## Client (`code/client/`)
- `code/client/cl_cgame.c` — CGame syscall/lightgrid/overlay bridge + `cl_sofiaLateLatch` pre-render camera rotation.
- `code/client/cl_input.c` — Includes `../sofia/client/cl_sofia_subtick.h`, hooks subtick aim/attack flushing, and provides `CL_SofiaPumpSpCmd()` (`cl_sofiaSpZeroLag`).
- `code/client/cl_main.c` — Includes `../sofia/client/cl_sofia_discord.h` & `cl_sofia_latency.h`; ticks/shuts down Discord RPC and resets latency tracker on `vid_restart`.
- `code/client/qal.c` — Exposes `qalSource3i` (`alSource3i`) under `USE_OPENAL_DLOPEN` for EFX auxiliary sends.
- `code/client/snd_openal.c` — Includes `../sofia/client/snd_sofia_occlusion.h`, `snd_sofia_reverb.h`, & `snd_sofia_acoustics.h`; hooks EFX occlusion, HRTF, geometry-driven EFX reverb, and Phase 3 acoustics.

## Common (`code/qcommon/`)
- `code/qcommon/common.c` — Sofia frame pacing (`com_sofiaFramePacing`), CPU affinity (`com_affinityMask`), Reflex JIT pre-input sleep (`cl_sofiaLowLatency`), and SP zero-lag loopback (`cl_sofiaSpZeroLag`).
- `code/qcommon/files.c` — `.pk3` central-directory disk cache (`fs_pk3Cache` / `pk3cache.dat`) and raised hash/directory limits.
- `code/qcommon/q_math.c` — `sqrtf` / `fabsf` math fast-paths.
- `code/qcommon/` (Quake3e engine overhaul) — `cmd.c`, `cvar.c`, `history.c`, `huffman*.c`, `keys.c`, `md4.c`, `md5.c`, `msg.c`, `net_*.c`, `puff.c`, `qcommon.h`, `qfiles.h`, `q_platform.h`, `q_shared.{c,h}`, `surfaceflags.h`, `unzip.{c,h}`, `cm_*`, `vm*`.

## Platform / SDL / Sys (`code/sdl/`, `code/sys/`, `code/steamshim/`)
- `code/sdl/sdl_glimp.c` — Wayland HiDPI / SDL3 GLimp updates, post-swap `GL_ARB_sync` fence insertion (`R_SofiaSync_InsertPostSwapFence`), and display refresh rate query (`SDL_GetCurrentDisplayMode`).
- `code/sdl/sdl_input.c` — `SDL_HINT_MOUSE_RELATIVE_SYSTEM_SCALE "0"`, fractional `SDL_EVENT_MOUSE_MOTION` coalescing, and `IN_SofiaPeekLateMouseDelta()` (`cl_sofiaLateLatch`).
- `code/sys/sys_unix.c` — Linux platform/sleep/workshop path updates.
- `code/steamshim/launcher/steamshim_parent_linux.c` — Native Linux Steamshim launcher.

## Renderer (`code/renderer/`)
- `code/renderer/tr_local.h` — Renderer structs/declarations for lightmap atlasing, VBO caching, and `tr_sofia_fbo.h`.
- `code/renderer/tr_public.h` — `refexport_t` Sofia sync callbacks (`SofiaSyncWaitQueue`, `SofiaSyncGetLastGpuFrameNs`, `SofiaSyncGetRefreshHz`).
- `code/renderer/tr_backend.c` — Includes `../sofia/renderer/tr_sofia_vbo.h`; VBO draw hooks and `R_SofiaFBO_BeginScene` / `R_SofiaFBO_EndSceneAndPresent`.
- `code/renderer/tr_bsp.c` — Includes `../sofia/renderer/tr_sofia_vbo.h`; lightmap atlas merging (`r_mergeLightmaps`) & static BSP VBO caching (`r_vbo`).
- `code/renderer/tr_init.c` — Includes `../sofia/renderer/tr_sofia_vbo.h` & `tr_sofia_sync.h`; registers `r_vbo`/`r_mergeLightmaps`/`r_sofiaFbo`, initializes/cleans up VBOs, FBOs, and `GL_ARB_sync` fences on shutdown/`vid_restart`.

## Game (`code/game/`)
- `code/game/g_local.h` — Includes `g_sofia_overlay.h`, `g_sofia_stealth.h`, `g_sofia_ai.h` from `../sofia/game/`.
- `code/game/g_main.c` — Initializes and ticks `G_SofiaStealth_Tick()` and `G_SofiaAI_Tick()`.
- `code/game/g_cmds.c` — Lightgrid stealth command hook (`G_SofiaStealth_SetPlayerLight`).
- `code/game/g_combat.c` — Sofia AI/stealth combat hooks.
- `code/game/g_weapon.c` — Calls `G_SofiaStealth_OnGunfire()`.
- `code/game/ai_cast_fight.c` — Calls `G_SofiaStealth_ScaleAudibleRange()`.
- `code/game/ai_cast_sight.c` — Calls `G_SofiaStealth_FilterSight()`.
- `code/game/ai_cast_think.c` — Includes `../sofia/game/g_sofia_ai.h` and applies Sofia AI movement/behavior hooks.
- `code/game/ai_cast_script.c`, `code/game/ai_cast_script_actions.c`, `code/game/g_script.c` — Scripted event/overlay/stealth hooks.
- `code/game/ai_cast_survival.c` — Staggers Survival wave AI spawns (`SURVIVAL_MAX_SPAWNS_PER_FRAME = 2`) to prevent single-frame wave-start lag spikes.

## CGame (`code/cgame/`)
- `code/cgame/cg_local.h` — Includes `cg_sofia_overlay.h` and `cg_sofia_stealth.h` from `../sofia/cgame/`.
- `code/cgame/cg_public.h`, `code/cgame/cg_syscalls.c` — CGame engine syscall bridge.
- `code/cgame/cg_main.c` — Initializes Sofia cgame overlay/stealth cvars.
- `code/cgame/cg_draw.c` — Draws Sofia world-space waypoints and stealth HUD arc.
- `code/cgame/cg_servercmds.c` — Parses `sofia_markers` and stealth server commands.
- `code/cgame/cg_players.c` — Includes `../sofia/cgame/cg_sofia_anim.h` for smooth keyframe/pose blending.
- `code/cgame/cg_weapons.c` — Includes `../sofia/cgame/cg_sofia_anim.h` for weapon animation smoothing.
