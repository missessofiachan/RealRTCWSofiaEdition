# RealRTCW — Sofia Edition: Engineering Roadmap & Manual TODOs

> Prioritized engineering roadmap combining fixes and architecture from **ET: Legacy**, **Quake3e**, **ioquake3 / iortcw**, and **modern AAA single-player standards**, tailored to Sofia Edition's zero-ABI-break, modular `code/sofia/` design.

---

## Progress Overview

| Tier | Category | Completed | Open | Total |
| :--- | :--- | :---: | :---: | :---: |
| **Tier 0** | Reverted Fixes Ready to Re-Apply | `6` | `7` | `13` |
| **Tier 1** | Quick, High-Impact Engine & QoL Chores | `4` | `2` | `6` |
| **Tier 2** | `rend2` Visual Polish, MSAA & Stability | `1` | `4` | `5` |
| **Tier 3** | Audio, Immersion & AAA Gameplay Feel | `1` | `4` | `5` |
| **Tier 4** | Long-Term Architecture Projects | `0` | `3` | `3` |
| **Tier 5** | AAA Sound & Tactical Gameplay Polish | `0` | `12` | `12` |
| **Tier 6** | Quake3e Engine Polish | `0` | `4` | `4` |
| **Tier 7** | Codebase TODOs & Discovered Bugs | `0` | `6` | `6` |
| **Tier 8** | Stealth & Next-Gen AI Immersion | `0` | `5` | `5` |
| **Tier 9** | ET: Legacy `renderer2` Audit Improvements | `0` | `11` | `11` |
| **Tier 10** | Build, CI, Testing & Handheld / Steam Deck UX | `1` | `4` | `5` |
| **Tier 11** | Performance & Optimization Sweep *(New)* | `0` | `20` | `20` |
| **Total** | | **`13`** | **`82`** | **`95`** |

### Legend & Conventions
- `[x]` — Completed and integrated in `main`.
- `[ ]` — Open / planned.
- **Files:** Exact paths relative to repo root (`code/sofia/` preferred for new logic).
- **Ref:** Upstream reference project (e.g., `etlegacy/src/renderer2/...`).
- **Verify:** Recommended standalone test (`./build.sh --test`) or in-game console command.

---

## Tier 0 — Reverted Fixes Ready to Re-Apply (Tested & Pinpointed)

These earlier fixes were tracked after reverting to `347b2c0a`. Checked items have since been re-applied; unchecked items may be partial.

- [ ] **R1. `r_sunShadows 3` (CSM-Only) + FBO / Sky / Exposure Root-Cause Fixes**
  - **Files:** `code/rend2/tr_fbo.c`, `code/rend2/tr_backend.c`, `code/rend2/tr_scene.c`, `code/rend2/tr_main.c`, `code/rend2/tr_image.c`, `code/rend2/tr_init.c`
  - **Details:**
    - `tr_fbo.c:287`: Create `tr.renderFbo` whenever `r_hdr || r_toneMap || r_ssao || r_sunShadows || r_volumetricFog` (avoids broken default-framebuffer depth copy).
    - `tr_backend.c:380`: Always include `GL_COLOR_BUFFER_BIT` on `RDF_SKYBOXPORTAL` clears (prevents portal-sky Hall-of-Mirrors).
    - `tr_backend.c:2257`: Always `FBO_FastBlit` when `r_toneMap == 0` (removes `pow(2, r_cameraExposure)` white blowout).
    - `tr_scene.c` / `tr_main.c`: Guard CSM passes with `tr.sunShadowFbo[0] && tr.sunShadowDepthImage[0]`; guard `useStencilMark` on `r_ssao || cookie shadows`.
  - **Verify:** Load an outdoor skybox map (`escape2` / `tram`) with `r_sunShadows 3` and `r_toneMap 0`; confirm no HOM artifacts or blown-out exposure.

- [ ] **R2. Tasteful Volumetric Light-Shaft Fog (`r_volumetricFog`)**
  - **Files:** `code/rend2/glsl/volfog_fp.glsl`, `Makefile`, `code/rend2/tr_glsl.c`, `code/rend2/tr_backend.c`, `code/rend2/tr_image.c`, `code/rend2/tr_init.c`
  - **Details:** Analytic ray-to-point-light scattering around up to 8 dynamic lights (`falloff^3`, IGN dither, `0.018` scatter, single pass in `RB_MidFramePostProcess`).

- [x] **R3. Decal Z-Fighting Fix**
  - **Files:** `code/rend2/tr_shade.c`
  - **Details:** Enable/disable `GL_POLYGON_OFFSET_FILL` for `input->shader->polygonOffset || input->shader->sort == SS_DECAL`.

- [x] **R4. OpenAL Disconnect Recovery & Velocity Sanitization** *(ET: Legacy)*
  - **Files:** `code/client/snd_openal.c`
  - **Details:** `ALC_EXT_disconnect` (`0x313`) 500ms poll → `snd_restart`, plus `S_AL_SanitiseVelocity` clamping velocities to `2000.0f` and zeroing non-finite components.

- [x] **R5. Console `Ctrl+V` / `Ctrl+L` & SDL3 Focus-Loss Release** *(ET: Legacy)*
  - **Files:** `code/client/cl_keys.c`, `code/sdl/sdl_input.c`
  - **Details:** `Ctrl+V` paste and `Ctrl+L` clear in `Field_KeyDownEvent`; `Key_ClearStates()` + `IN_DeactivateMouse(qfalse)` on `SDL_EVENT_WINDOW_FOCUS_LOST`.

- [x] **R6. Collision Hardening** *(ET: Legacy)*
  - **Files:** `code/qcommon/cm_patch.c`, `code/qcommon/cm_trace.c`
  - **Details:** `CM_PlaneFromPoints` degenerate/NaN guard + `CM_AddFacetBevels` `sizeof(borderPlanes)`/`planeNum < 0` guards in `cm_patch.c`; `CM_CalcTraceBounds` dynamic `tw->bounds` shrinking in `cm_trace.c`.

- [ ] **R7. Full-Res PavlovFix SAO (`r_ssao`)** *(from `347b2c0a`)*
  - **Files:** `code/rend2/glsl/ssao_fp.glsl`, `code/rend2/glsl/ssaoblur_fp.glsl`, `code/rend2/tr_backend.c`
  - **Details:** Full-res opaque-only mid-frame SAO pass with 9-tap depth-aware blur, stencil isolation (`STENCIL_MARK_MODEL`), and `r_wolffog` fade.

- [ ] **R8. Hybrid CSM + CoD2 Soft Shadow Cookies (`r_sunShadows 1` / `2` / `3`)** *(from `347b2c0a`)*
  - **Files:** `code/rend2/glsl/cookieblur_fp.glsl`, `code/rend2/glsl/cookiereceiver_fp.glsl`, `code/rend2/tr_main.c`, `code/rend2/tr_backend.c`
  - **Details:** Per-entity CoD2-style soft shadow cookies indoors/in shade (`1`), cookies everywhere (`2`), or CSM-only (`3`).

- [ ] **R9. 4-Tap B-Spline Bicubic Lightmaps (`r_bicubicLightmaps`)** *(from `347b2c0a`)*
  - **Files:** `code/rend2/glsl/lightall_fp.glsl`
  - **Details:** 4-tap B-spline bicubic lightmap filtering with `128×128` sub-page clamping to smooth jagged baked world shadows.

- [x] **R10. SMAA 1x + End-of-Frame Wayland/SDL3 Software Gamma (`r_smaa`)** *(from `347b2c0a`)*
  - **Files:** `code/rend2/tr_smaa.c`, `code/rend2/tr_smaa_lut.h`, `code/rend2/tr_smaa_shader.h`, `code/rend2/tr_backend.c`
  - **Details:** Morphological antialiasing (`r_smaa`) plus `RB_ApplySoftwareGamma` at end-of-frame so `r_gamma` works in menus and with `r_hdr 0` / `r_toneMap 0`.

- [ ] **R11. Configurable HDR/Bloom & `rend2`-Aware Graphics Presets** *(from `347b2c0a`)*
  - **Files:** `code/rend2/tr_postprocess.c`, `code/rend2/tr_init.c`, `code/ui/ui_main.c`
  - **Details:** `r_hdrBloom` / `r_hdrBloomScale` / `r_toneMap` / `r_autoExposure` toggles and `ui_glCustom` presets that preserve `rend2` features.

- [x] **R12. `g_sofiaBallistics` Tied to Vanilla `g_realism`** *(from `347b2c0a`)*
  - **Files:** `code/sofia/game/g_sofia_ballistics.c`
  - **Details:** Automatically disable Sofia ballistics when `g_realism` is `0`.

- [ ] **R13. Experimental Vulkan 1.2+ Renderer Backend (`code/renderervk/`)** *(from `e8d8cf20`)*
  - **Files:** `code/renderervk/`, `Makefile`, `build.sh`, `code/client/cl_main.c` *(ref: `etlegacy/src/renderer_vk/`)*
  - **Details:** Dynamic `SDL_Vulkan_LoadLibrary` dispatch + `glslc` SPIR-V shaders + automatic `vulkan -> opengl2 -> opengl1` fallback.

---

## Tier 1 — Quick, High-Impact Engine & QoL Chores

- [x] **1. Unfocused / Minimized Frame-Rate Throttling** *(ET: Legacy + Quake3e)*
  - **Files:** `code/qcommon/common.c`, `code/sdl/sdl_input.c`
  - **Goal:** Add `com_maxfpsUnfocused` (default `60`) and `com_maxfpsMinimized` (default `15`). Track SDL3 `SDL_EVENT_WINDOW_FOCUS_LOST` / `SDL_EVENT_WINDOW_MINIMIZED` flags and feed the lower cap into `com_sofiaFramePacing` so alt-tabbing drops GPU/CPU power draw immediately.

- [x] **2. Persistent Console History & Reverse Search** *(ET: Legacy `cl_console.c` / `cl_keys.c`)*
  - **Files:** `code/client/cl_keys.c`, `code/client/cl_console.c`, `code/sofia/qcommon/sys_sofia_asyncio.h`
  - **Goal:** Save/load `historyEditLines[]` to `conhistory.dat` atomically via `sys_sofia_asyncio`; add `Ctrl+R` substring search and `Ctrl+C` copy-current-line to SDL3 clipboard; upgrade `Field_CompleteCommand` to print current + default CVar values inline.

- [x] **3. Raw Mouse Input & `0% MM` ADS Sensitivity Scaling** *(Quake3e + AAA)*
  - **Files:** `code/sdl/sdl_input.c`, `code/client/cl_input.c`, `code/cgame/cg_view.c`
  - **Goal:** Add `m_raw` / verify SDL3 `SDL_SetWindowRelativeMouseMode` bypasses desktop acceleration on Wayland/X11, and add `cg_zoomSensitivity` ADS/scope FOV-scaling mode (`atan(tan(fov/2))` monitor-distance focal-length scaling) so iron sights and sniper scopes feel 1:1 with hipfire muscle memory.

- [x] **4. Shared `code/renderercommon/` Deduplication** *(ET: Legacy / ioq3)*
  - **Files:** `Makefile`, `code/renderer/`, `code/rend2/`, `code/renderervk/`
  - **Goal:** Move `tr_image_*.c` (`bmp`, `jpg`, `pcx`, `png`, `tga`), `tr_font.c`, and `tr_noise.c` into `code/renderercommon/` so bugfixes and codec upgrades apply once across all three renderers and compile times drop.

- [ ] **5. Fix Unit Test Drift & `-Wlto-type-mismatch` Warnings**
  - **Files:** `tests/test_sofia_*.c`, `code/client/cl_main.c`, `code/client/client.h`, `code/rend2/tr_main.c`
  - **Goal:**
    - Done: fixed `test_sofia_ai`, `test_sofia_asyncio`, and `test_sofia_discord`; all 23 standalone suites pass in the instrumented container build.
    - The client and `rend2` use the shared renderer interface header; a clean build without the reported LTO warnings still needs verification.

- [ ] **6. Reconcile `docs/SOFIA_CVARS.md` Defaults with Code & `sofia.cfg`** *(New)*
  - **Files:** `docs/SOFIA_CVARS.md`, `code/qcommon/cvar.c`, `README.md`
  - **Goal:** Audit CVar defaults across `SOFIA_CVARS.md` vs. actual C registration (e.g., `r_shadowBlur` default `0` vs `1`, `r_autoExposure` default `0` vs `1`, `g_sofiaBallistics` / `g_realism` coupling) so the docs match runtime behavior and `sofia.cfg` output verbatim.

---

## Tier 2 — `rend2` Visual Polish, MSAA & Stability

- [ ] **7. Re-Enable `rend2` MSAA (`msaaResolveFbo`) with HDR & Post-Processing** *(New — From Porting Guide TODO)*
  - **Files:** `code/rend2/tr_fbo.c`, `code/rend2/tr_backend.c`, `code/rend2/tr_postprocess.c`
  - **Goal:** Remove the temporary `multisample = 0` clamp in `tr_fbo.c` once `msaaResolveFbo` resolves cleanly into the single-sampled `RGBA16F` buffer ahead of `r_smaa`, `r_hdr`, bloom, and `r_postProcess` without producing black-world frames.

- [x] **8. Always-FBO Pipeline Simplification (`tr.renderFbo`)**
  - **Files:** `code/rend2/tr_fbo.c`, `code/rend2/tr_backend.c`
  - **Goal:** Always allocate `tr.renderFbo` (`GL_RGBA8` when `r_hdr 0`, `GL_RGBA16F` when `r_hdr 1`) when `glRefConfig.framebufferObject` is true, and delete the legacy `tr.renderFbo == NULL` fallback branches (`qglCopyTextureSubImage2DEXT` from backbuffer 0).

- [ ] **9. Smooth CSM Cascade Blending & Distance Fade** *(AAA Shadow Standard)*
  - **Files:** `code/rend2/glsl/shadowmask_fp.glsl`, `code/rend2/tr_main.c`
  - **Goal:**
    - Add a `10–15%` IGN-dithered blend band across the 4 CSM cascade seams so sharpness transitions are invisible when moving.
    - Fade cascade 3 smoothly to `1.0` over the last `15%` of `r_shadowCascadeZFar` instead of a hard shadow cutoff line.

- [ ] **10. Projected Decal System Upgrade** *(ET: Legacy `tr_decals.c`)*
  - **Files:** `code/rend2/tr_decals.c`, `code/rend2/tr_world.c` *(ref: `etlegacy/src/renderer2/tr_decals.c`)*
  - **Goal:** Port ET: Legacy's bounding-box decal projector + age-based fade-out ring buffer so bullet holes, blood splatters, and scorch marks wrap cleanly around corners/steps and scale to heavy Survival firefights.
  - **Status:** The renderer has a bounded projector ring, clipping, and fade handling. Gameplay integration and in-game verification remain.

- [ ] **11. Opt-In ET: Legacy Shaders** *(Default `0` / Off, Tested Per-Map)*
  - **Files:** `code/rend2/tr_image.c`, `code/rend2/glsl/lightall_fp.glsl`, `code/rend2/glsl/generic_fp.glsl`
  - **Goal:** Implement one at a time, gated off by default:
    - **Relief / POM (`r_parallaxMapping 0`):** Gate strictly to textures whose alpha channel has non-constant height variance so flat textures never warp.
    - **Refractive Water (`r_waterRefraction 0`):** Apply as an extra refraction term *inside* `generic_fp.glsl` on `SURF_WATER` stages rather than replacing multi-stage `.shader` scripts.
    - **ADS Depth of Field / Subtle Vignette:** Driven by `cg.zoomval` when aiming down sights (`cameraEffects_fp.glsl` / `depthOfField_fp.glsl`). *(Heat haze distortion intentionally excluded.)*

---

## Tier 3 — Audio, Immersion & AAA Gameplay Feel

- [x] **12. OpenAL Device Picker & Loop Priority**
  - **Files:** `code/client/snd_openal.c`
  - **Implemented:** Select an output with `s_alDevice` and inspect the refreshed `s_alAvailableDevices` list. Priority-based stealing prefers lower-priority sounds and, within a priority, less audible sources; locked and equal-priority playing sources are retained.

- [ ] **13. AAA Hit Feedback, Spring-Damper Weapon Sway & Material Ricochet Acoustics**
  - **Files:** `code/cgame/cg_weapons.c`, `code/cgame/cg_view.c`, `code/sofia/`
  - **Goal:**
    - Tie vertical velocity (`ps->velocity[2]`) and mouse angular velocity into a critically-damped 2nd-order spring on the viewmodel (`cg_weapons.c`) for weighty weapon motion without moving the crosshair.
    - Use surface flags (`SURF_METAL`, `SURF_WOOD`, `SURF_STONE`, `SURF_FLESH`) + grazing angle (`dot(dir, normal) > -0.35`) to trigger authentic WW2 ricochet whizzes and sub-bass interior gun-tail reflections when `s_sofiaReverb` detects a small enclosed room.

- [ ] **14. Atomic Savegames & 3-Slot Autosave Ring** *(AAA SP UX)*
  - **Files:** `code/game/g_save.c`, `code/server/sv_ccmds.c`, `code/sofia/qcommon/sys_sofia_asyncio.h`
  - **Goal:** Write savegames to `*.svg.tmp` + `fsync` + `rename` atomically so a crash during save never corrupts an existing slot, and maintain a 3-slot rotating autosave ring (`autosave_1..3`) at mission start and major objective completions.

- [ ] **15. In-Game "Sofia Edition" Settings Menu Tab**
  - **Files:** `code/ui/ui_main.c`, `main/ui/`
  - **Goal:** Expose key `sofia.cfg` toggles (`r_sunShadows`, `r_ssao`, `r_smaa`, `r_volumetricFog`, `cl_sofiaLowLatency`, `g_sofiaAiHardcore`, `pm_sofiaParkour`, `s_sofiaOcclusion`, `s_sofiaHRTF`) in a dedicated in-game menu page.

- [ ] **16. Expand Acoustics Worker Thread Safety Tests** *(New)*
  - **Files:** `tests/test_sofia_worker.c`, `code/sofia/client/snd_sofia_worker.c`, `code/qcommon/cm_load.c`
  - **Goal:** Add stress-test coverage for rapid `CM_ClearMap` / `CM_LoadMap` pause/resume barriers so worker raycasts never race map transitions during quick-loads or Survival restarts.

---

## Tier 4 — Long-Term Architecture Projects

- [ ] **17. Finish Vulkan 1.2+ Backend Parity** *(ET: Legacy `renderer_vk`)*
  - **Files:** `docs/VULKAN_TODO.md`, `code/renderervk/` *(ref: `etlegacy/src/renderer_vk/`)*
  - **Goal:** Port/align with ET: Legacy's `renderer_vk` (same Wolfenstein/RTCW engine lineage with MDS/MDC models, `r_wolffog`, foliage, and skybox portals) milestone by milestone: first 2D/UI/cinematics + unlit BSP stability, then MDS/MDC skeletal models, then CSM + SSAO + SMAA.

- [ ] **18. Asynchronous `GL_ARB_get_program_binary` Shader Disk Cache** *(High priority — see Tier 11 for the rest of the perf sweep)*
  - **Files:** `code/rend2/tr_glsl.c`, `code/sofia/renderer/tr_sofia_texpool.c`
  - **Goal:** Cache compiled OpenGL programs into `~/.realrtcw/main/glsl_cache/` (keyed by driver string + shader hash) so `vid_restart` and cold boot skip compiling `lightall` permutations.
  - **Status:** A synchronous program-binary cache is implemented; asynchronous operation remains.

- [ ] **19. Cross-Engine `sofia_core` Header Packaging** *(New)*
  - **Files:** `code/sofia/*/*_math.h`, `docs/SOFIA_EDITION_PORTING_GUIDE.md`
  - **Goal:** Document a single-header `SOFIA_UNIT_SCALE` macro convention across `*_math.h` so ballistics, slide/parkour, stealth, and AI modules can be dropped cleanly into meter-scale engines (e.g., `1/32` scale) without manual constant edits.

---

## Tier 5 — AAA Sound & Tactical Gameplay Polish

### AAA Sound & Acoustics

- [ ] **20. Dynamic Gun-Tail Layering (Indoor vs. Outdoor Reflections)**
  - **Files:** `code/client/snd_openal.c`, `code/sofia/client/snd_sofia_reverb.c`
  - **Goal:** Reuse `s_sofiaReverb` 14-ray dome ratio (enclosed vs. open sky) to dynamically drive a slapback/boomier low-mid EFX send in tight stone crypts and a crisp distant crack/echo tail in outdoor courtyards.

- [ ] **21. Supersonic Bullet Crack & Near-Miss Whiz**
  - **Files:** `code/cgame/cg_weapons.c`, `code/sofia/game/g_sofia_ballistics.c`
  - **Goal:** When an enemy supersonic round (Mauser, MP40, MG42, FG42) passes within `~96–160u` of the player without hitting, play a spatialized supersonic *snap/crack* at the closest point on the bullet's ray (`point-to-segment` distance), paired with subtle suppression feedback under sustained burst fire.

- [ ] **22. Empty-Mag / Low-Ammo Mechanical Audio Cues**
  - **Files:** `code/cgame/cg_weapons.c`, `code/client/snd_openal.c`
  - **Goal:** Subtly shift metallic clack pitch on the last 3–4 rounds in a magazine and add material-matched brass-casing floor-bounce cues (concrete clink vs. snow thud vs. wood tap).

- [ ] **23. Contextual Foley & Gear Rustle**
  - **Files:** `code/cgame/cg_players.c`, `code/sofia/`
  - **Goal:** Layer subtle cloth/sling/gear foley on sprint start, `pm_sofiaSlide`, `pm_sofiaVault`, and ADS raise — louder with Heavy weapons (Venom/Panzer/MG42) and near-silent when crouching with Light weapons (Sten/Knife/Pistol).

- [ ] **24. Priority-Based Mix Ducking (Sidechain Compression)**
  - **Files:** `code/client/snd_openal.c`, `code/sofia/client/snd_sofia_acoustics.c`
  - **Goal:** Expand `s_sofiaBlastDuck` into a lightweight mix-bus ducker that briefly ducks ambient wind/machinery by `3–6 dB` when a nearby officer shouts an AI callout (`g_sofiaAiCallouts`), a grenade lands nearby, or a suppressed headshot confirms.
  - **Status:** Nearby explosions and spatialized voice trigger ambient ducking; suppressed-headshot handling and in-game verification remain.

### AAA Gameplay & Tactical Feel

- [ ] **25. Dynamic Lean + Corner Peek Auto-Rest**
  - **Files:** `code/game/bg_pmove.c`, `code/cgame/cg_weapons.c`
  - **Goal:** When leaning (`+leanleft` / `+leanright`) or crouching behind waist-high cover (short forward trace), reduce weapon sway and recoil by `~25%` ("braced / weapon-rested" state) with a subtle HUD pip.

- [ ] **26. Staged / Tactical Reload Checkpoints**
  - **Files:** `code/game/bg_pmove.c`, `code/cgame/cg_weapons.c`
  - **Goal:** Remember the reload stage (mag-out vs. mag-in) for `~3s` if interrupted by sprinting, vaulting, or switching to a sidearm so resuming the reload finishes faster instead of restarting from scratch.

- [ ] **27. Physicalized Enemy Micro-Reactions (Hit Flinch & Helmet Ping)**
  - **Files:** `code/game/g_combat.c`, `code/sofia/game/g_sofia_ai.c`
  - **Goal:** Non-lethal limb/armor hits briefly interrupt enemy aim-lock or force a stumble step (`g_sofiaAI`), while helmet hits spark/knock the helmet off with a distinct metallic *ping*.

- [ ] **28. Tactical Throwing & Grenade Cook / Underhand Toss**
  - **Files:** `code/game/g_weapon.c`, `code/cgame/cg_weapons.c`
  - **Goal:** Add a subtle diegetic fuse-tick / hand-tighten audio cue when cooking grenades, plus a gentler underhand toss (`crouch + throw`) for lobbing grenades cleanly through castle doorways/windows.

- [ ] **29. Diegetic Directional Damage & Low-Health Feedback**
  - **Files:** `code/cgame/cg_view.c`, `code/cgame/cg_draw.c`
  - **Goal:** Replace flat red screen flashes with a fast-fading directional edge-blood/vignette indicator, subtle heartbeat/breathing audio below 25 HP, and a brief `150ms` micro-camera-roll flinch proportional to incoming caliber.

- [ ] **30. Smart Contextual "Quick-Interact" & Quiet Door Peeking**
  - **Files:** `code/game/g_mover.c`, `code/sofia/game/g_sofia_stealth.c`
  - **Goal:** Let `crouch + +activate` on closed non-locked doors crack them open quietly (reduced `g_sofiaStealth` noise radius) so stealth players can peek into guard rooms before committing.

- [ ] **31. Tactical Stamina & Heart-Rate Aim Sway + Hold Breath**
  - **Files:** `code/cgame/cg_view.c`, `code/game/bg_pmove.c`
  - **Goal:** Tie low stamina (after sprinting, `pm_sofiaVault`, or `pm_sofiaSlide`) to a brief `1.5s` breathing sway on sniper scopes / iron sights, with a "hold breath" (`+speed` while scoped) stabilizer that drains stamina.

---

## Tier 6 — Quake3e Engine Polish

- [ ] **32. HiDPI Console Scaling (`con_scale`)**
  - **Files:** `code/client/cl_console.c`, `code/client/cl_scrn.c`
  - **Goal:** Add `con_scale` (`1.0–2.0` or `auto` from SDL3 display scale) so console text is crisp and readable on 1440p/4K Wayland displays without changing `r_mode`.

- [ ] **33. Multi-Monitor Display Selection (`r_monitor` / `r_displayRefresh`)**
  - **Files:** `code/sdl/sdl_glimp.c`
  - **Goal:** Allow selecting which physical monitor fullscreen opens on via `r_monitor` (`SDL_GetDisplays`) and requesting a specific refresh rate via `r_displayRefresh`.

- [ ] **34. Idle CPU Yielding (`com_yieldCPU`)**
  - **Files:** `code/qcommon/common.c`
  - **Goal:** Add `com_yieldCPU` to sleep/yield cleanly when frame pacing has spare headroom or when minimized, reducing idle power draw and thermals on laptops/handhelds.

- [ ] **35. Auto-Sized Hunk / Zone Memory (`com_hunkMegs` / `com_zoneMegs`)**
  - **Files:** `code/qcommon/common.c`
  - **Goal:** Raise/auto-size default hunk & zone pools based on system RAM so large custom Survival/SP maps and high-res texture packs never hit `Hunk_Alloc` limits.
  - **Status:** `com_hunkMegs 0` auto-sizes the hunk from system RAM; zone auto-sizing remains.

---

## Tier 7 — Codebase TODOs & Discovered Bugs

- [ ] **36. Fix `r_shadowBlur` / `depthblur_fp.glsl` Viewmodel Bleed**
  - **Files:** `code/rend2/glsl/depthblur_fp.glsl`, `code/rend2/tr_backend.c`
  - **Goal:** Reject or isolate `RF_DEPTHHACK` viewmodel/arm depth (`[0, 0.3]`) in the bilateral depth blur so enabling `r_shadowBlur 1` never bleeds bright unshadowed silhouettes onto shadowed ground. *(Currently worked around by defaulting `r_shadowBlur` to `0`.)*

- [ ] **37. Shootable Lights for Stealth (`OnLightBroken` / `ApplyBrokenLights`)**
  - **Files:** `code/sofia/game/g_sofia_stealth.h:9`, `code/sofia/game/g_sofia_stealth_math.h:74`, `code/sofia/game/g_sofia_stealth.c:328`
  - **Goal:** Finish the stubbed shootable-light hooks so shooting out bulbs/lamps dynamically lowers the player's stealth visibility at that location.

- [ ] **38. Widescreen Camera-View Handling**
  - **Files:** `code/rend2/tr_backend.c:307`
  - **Goal:** Handle widescreen aspect ratios cleanly when looking through scripted security/cutscene cameras.

- [ ] **39. Clean Up `backEnd.framePostProcessed` FBO Hacks**
  - **Files:** `code/rend2/tr_backend.c:342,1137,1225,1308`
  - **Goal:** Replace the `// FIXME: HUGE hack` branches in `RB_BeginDrawingView` / 2D stretch-pic calls with a clean post-process FBO state transition (pairs naturally with Item 8: Always-FBO).

- [ ] **40. Fix `e.shaderTime` Float Precision Loss**
  - **Files:** `code/rend2/tr_backend.c:905`
  - **Goal:** Store/pass `e.shaderTime` as an integer offset (or relative `double`) so long sessions never lose animated shader precision.

- [ ] **41. Clean Up `code/qcommon/files.c` / `Makefile` Include Paths Check** *(New)*
  - **Files:** `Makefile`
  - **Goal:** Audit pattern-specific `override CFLAGS` rules under `code/sofia/{game,cgame,client,renderer}/` to ensure no trailing `-I` flags leak across unrelated targets when adding future modules.

---

## Tier 8 — Stealth & Next-Gen AI Immersion

- [ ] **42. Pre-Combat Body Discovery & Open-Door Suspicion**
  - **Files:** `code/sofia/game/g_sofia_ai.c`, `code/sofia/game/g_sofia_ai_callouts.c`
  - **Goal:** Extend `g_sofiaAI`'s post-combat fallen-ally checks and `func_door` state transition monitoring to pre-combat stealth so a patrolling guard who spots a body or an unexpectedly opened door triggers a `g_sofiaAiCallouts` radio check-in and flips nearby guards to `wasAlerted` (`1.5x` vigilance) without revealing the player's position, with zero struct changes.
  - **Status:** Body and door checks can trigger barks and query-state transitions; the requested `wasAlerted` propagation and in-game verification remain.

- [ ] **43. Acoustic Lures & Distractions**
  - **Files:** `code/sofia/game/g_sofia_acoustic_path_math.h`, `code/sofia/game/g_sofia_ai.c`
  - **Goal:** Hook knife-clanks on `SURF_METAL`/`SURF_STONE` or suppressed wall-impacts into `g_sofia_acoustic_path_math.h`'s clear/diffracted/occluded doorway routing as a lightweight "distraction lure" event so stealth players can pull a single guard off a patrol route to investigate a corner.
  - **Status:** Impact hooks and acoustic path selection exist. The guard scan starts at `MAX_CLIENTS`; verify and correct acquisition of client-slot AI before treating the feature as complete.

- [ ] **44. Dynamic Light-Aware Stealth**
  - **Files:** `code/sofia/game/g_sofia_stealth.c`, `code/sofia/game/g_sofia_stealth_math.h`
  - **Goal:** Feed nearby active dynamic lights (wall sconces, fires, explosions) into `SofiaStealth_LightFactor()` alongside static BSP lightgrids (`R_LightForPoint`) and sky sun-rays so guard visibility aligns with the omnidirectional point-light shadows rendered in `rend2`.
  - **Status:** Entity light fields are sampled with distance falloff and occlusion; coverage of transient renderer lights and in-game verification remain.

- [ ] **45. Offline AI Telemetry Analyzer Script (`sofia_ai_telemetry.jsonl`)** *(New)*
  - **Files:** `tests/` or `media/scripts/analyze_ai_telemetry.py`
  - **Goal:** Add a tiny zero-dependency Python summary script that reads `sofia_ai_telemetry.jsonl` (produced by `g_sofiaAiTelemetry 1`) and prints per-map utility action histograms, morale state durations, average reaction times, and Survival Director pacing curves (`BUILD_UP` / `PEAK` / `RELAX`).

- [ ] **46. Automated `g_sofiaAiHardcore` & Survival Wave Regression Harness** *(New)*
  - **Files:** `tests/test_sofia_survival_and_squad.c`, `code/sofia/game/ai_sofia_director.h`
  - **Goal:** Expand test assertions to cover Director pacing transitions, morale hysteresis (`STEADY` → `SHAKEN` → `BROKEN` → recovery), and late-wave (`wave 10+`) spawn cap edge cases on maps missing optional special entities.

---

## Tier 9 — ET: Legacy `renderer2` Audit Improvements

- [ ] **47. GPU Vertex Skinning for Skeletal Models (`r_vboVertexSkinning`)**
  - **Files:** `code/rend2/tr_animation.c`, `code/rend2/tr_vbo.c`, `code/rend2/glsl/lightall_vp.glsl` *(ref: `etlegacy/src/renderer2/tr_animation_mdm.c`, `glsl/lib/vertexSkinning_vp.glsl`)*
  - **Goal:** Offload MDS/skeletal bone-matrix skinning from the CPU (`R_AddAnimSurfaces` / `RB_SurfaceAnim`) to GPU vertex shaders using bone-weight VBO attributes and bone-matrix uniforms, cutting CPU bottlenecks in heavy firefights and Survival waves.

- [ ] **48. GPU Foliage VBO Batching (`r_vboFoliage`)**
  - **Files:** `code/rend2/tr_bsp.c`, `code/rend2/tr_surface.c`, `code/rend2/tr_vbo.c` *(ref: `etlegacy/src/renderer2/tr_bsp.c`)*
  - **Goal:** Bake static BSP foliage instances into per-cluster VBOs instead of re-emitting dynamic vertices every frame, boosting FPS on outdoor forest, tram, and village maps.

- [ ] **49. Dynamic Light Scissor & Depth-Bounds Culling (`r_noLightScissors` / `GL_EXT_depth_bounds_test`)**
  - **Files:** `code/rend2/tr_light.c`, `code/rend2/tr_backend.c`, `code/rend2/tr_shade.c` *(ref: `etlegacy/src/renderer2/tr_light.c`, `tr_backend.c`)*
  - **Goal:** Project each dynamic light's bounding sphere to a tight screen-space `glScissor` rect (and optional `glDepthBoundsEXT` min/max Z range) during `dlight` passes to eliminate wasted fragment shading on explosions, muzzle flashes, and point lights.

- [ ] **50. Shadow-Pass LOD Bias (`r_shadowLodBias` / `r_shadowLodScale`)**
  - **Files:** `code/rend2/tr_mesh.c`, `code/rend2/tr_main.c` *(ref: `etlegacy/src/renderer2/tr_mesh.c`)*
  - **Goal:** Select coarser MD3/MDC/MDS mesh LODs during CSM sun-shadow and point-light shadow map passes (`r_shadowLodScale 0.8`), reducing shadow-pass vertex throughput with no visible silhouette loss.

- [ ] **51. CHC++ Hardware Occlusion Query Culling (`r_dynamicBspOcclusionCulling` / `r_dynamicEntityOcclusionCulling`)**
  - **Files:** `code/rend2/tr_world.c`, `code/rend2/tr_main.c` *(ref: `etlegacy/src/renderer2/tr_world.c`)*
  - **Goal:** Use asynchronous `GL_ARB_occlusion_query` Coherent Hierarchical Culling (CHC++) on BSP nodes and distant entities/dlights to cull occluded geometry that PVS alone cannot reject in open courtyards and multi-story castles.

- [ ] **52. Per-Cluster BSP Surface Merging (`r_mergeClusterFaces` / `r_mergeClusterCurves` / `r_mergeClusterTriangles`)**
  - **Files:** `code/rend2/tr_bsp.c`, `code/rend2/tr_vbo.c` *(ref: `etlegacy/src/renderer2/tr_bsp.c`, `tr_vbo.c`)*
  - **Goal:** Merge same-shader/same-lightmap BSP faces, bezier curves, and trisurfs within each PVS cluster into static merged VBOs at map load, slashing draw-call counts on complex maps.

- [ ] **53. Automatic `_n` / `_s` Material Discovery (`r_materialScan`)**
  - **Files:** `code/rend2/tr_shader.c`, `code/rend2/tr_image.c` *(ref: `etlegacy/src/renderer2/tr_shader.c`)*
  - **Goal:** Automatically discover companion `_n` (normal), `_s` (specular), and `_h` (height) textures for legacy RTCW shaders that don't explicitly declare `normalMap` / `specularMap` stages, enabling HD texture packs without hand-editing `.shader` scripts.

- [ ] **54. Smooth Shared-Vertex Normals & Tangents (`r_vboSmoothNormals`)**
  - **Files:** `code/rend2/tr_bsp.c`, `code/rend2/tr_vbo.c` *(ref: `etlegacy/src/renderer2/tr_bsp.c`, `tr_vbo.c`)*
  - **Goal:** Average vertex normals and tangent frames across shared vertices on curved/organic BSP trisurfs and models during VBO generation so normal-mapped stonework and arches don't show hard faceted seams.

- [ ] **55. Entity Rim Lighting & Wrap-Around Diffuse (`r_rimLighting` / `r_wrapAroundLighting`)**
  - **Files:** `code/rend2/glsl/lightall_fp.glsl`, `code/rend2/tr_glsl.c`, `code/rend2/tr_init.c` *(ref: `etlegacy/src/renderer2/glsl/vertexLighting_DBS_entity_fp.glsl`)*
  - **Goal:** Add opt-in Fresnel rim lighting (`r_rimLighting`, `r_rimExponent`) for character readability in dark crypts and soft wrap-around diffuse (`r_wrapAroundLighting`) to eliminate harsh terminator bands on low-poly character models.

- [ ] **56. Selectable Filmic Tone-Mapping & Subtle Camera PostFX (`r_hdrToneMappingOperator` / `r_cameraPostFX`)**
  - **Files:** `code/rend2/glsl/tonemap_fp.glsl`, `code/rend2/tr_postprocess.c`, `code/rend2/tr_init.c` *(ref: `etlegacy/src/renderer2/glsl/toneMapping_fp.glsl`, `cameraEffects_fp.glsl`)*
  - **Goal:** Support selectable tone-mapping curves (Reinhard, ACES/Filmic, Uncharted 2) via `r_hdrToneMappingOperator`, plus opt-in subtle film grain and lens vignette (`r_cameraVignette`, `r_cameraFilmGrainScale`) in the final post-process pass.

- [ ] **57. Renderer Debug Visualization Overlays (`r_showShadowMaps`, `r_showParallelShadowSplits`, `r_showLightScissors`, `r_showLightGrid`)**
  - **Files:** `code/rend2/tr_backend.c`, `code/rend2/tr_main.c`, `code/rend2/glsl/shadowmask_fp.glsl` *(ref: `etlegacy/src/renderer2/tr_backend.c`, `glsl/debugShadowMap_fp.glsl`)*
  - **Goal:** Add developer visualization toggles to inspect CSM cascade splits, shadow map atlases, dynamic light scissor rects, and BSP lightgrid samples in-game when tuning lighting and stealth.

---

## Tier 10 — Build, CI, Testing & Handheld / Steam Deck UX *(New)*

- [x] **58. ASan + UBSan Sanitizer Pass in `build.sh`**
  - **Files:** `build.sh`
  - **Goal:** Add a sanitizer flag running all `tests/test_sofia_*.c` with `-O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined` to catch UB, NaN/float edge cases, and out-of-bounds reads before staging.
  - **Status:** Implemented as `--sanitizers` / `--asan`; a fresh sanitizer run remains to be verified.

- [ ] **59. GitHub Actions CI for Standalone Sofia Unit Tests & Portable Build**
  - **Files:** `.github/workflows/ci.yml`
  - **Goal:** Run all 23 standalone `tests/test_sofia_*.c` suites (strict `-Wall -Wextra -Werror` + sanitizers) on every push/PR so test drift never sneaks into `main`.

- [ ] **60. Steam Deck / Handheld Default Profile (`1280×800` + Battery Pacing)**
  - **Files:** `code/qcommon/cvar.c`, `code/sdl/sdl_glimp.c`
  - **Goal:** Provide a lightweight handheld preset (`com_maxfps 45/60`, `com_yieldCPU 1`, `r_shadowMapSize 1024`, `r_smaa 1`, `cg_sofiaQuickTurn` bound to back-paddle/stick-click) tuned for Steam Deck OLED/LCD frame-time stability.

- [ ] **61. Portable Tarball Smoke-Check (`ldd` + `x86-64-v3`)**
  - **Files:** `build.sh`
  - **Goal:** Extend `./build.sh --portable` with an automated `ldd` verification check ensuring every non-glibc shared library resolves from `$ORIGIN/lib`, preventing `SIGILL` or missing `.so` errors on non-host Linux distros.

- [ ] **62. Upstream RealRTCW Merge Dry-Run Checklist**
  - **Files:** `docs/UPSTREAM_MERGE_TOUCHPOINTS.md`
  - **Goal:** Keep the `60` non-`rend2` upstream touchpoints synchronized with `wolfetplayer/RealRTCW` by documenting any new hook files immediately when added and running `git diff --stat upstream/main...HEAD -- . ':!code/sofia' ':!tests' ':!docs' ':!code/rend2'` periodically.


---

## Tier 11 — Performance & Optimization Sweep *(New)*

> Optimization-first tier. Shader disk cache (`GL_ARB_get_program_binary`) is tracked as **Item 18**; per-cluster BSP merging as **Item 52**; GPU skinning/foliage/light scissors/CHC++ as **Items 47–51**. Items below are additional. Measure every change with Item 82 (frame-time logger) before/after.

### Renderer CPU / GPU

- [ ] **63. Persistent-Mapped Ring Buffer for Dynamic Geometry (`GL_ARB_buffer_storage`)** *(Quake3e / modern GL)*
  - **Files:** `code/rend2/tr_vbo.c`, `code/rend2/tr_extensions.c`, `code/rend2/tr_local.h`
  - **Goal:** Replace per-draw `glBufferData(NULL)` + `glBufferSubData()` in `RB_UpdateTessVao()` (HUD, particles, decals, models, sprites) with a triple-buffered `GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT` ring (fence-synced via `glFenceSync`). Fall back to current `GL_STREAM_DRAW` orphaning when the extension is missing. **Verify:** `r_speeds` dynamic-VAO draw time + Item 82 frame-time percentiles.
  - **Status:** Implemented for tessellation buffers with fallback; hardware performance verification remains.

- [ ] **64. Multi-Draw Batching (`glMultiDrawElements` / `r_mergeMultidraws`)** *(ET: Legacy / ioq3)*
  - **Files:** `code/rend2/tr_shade.c`, `code/rend2/tr_vbo.c`, `code/rend2/tr_surface.c`
  - **Goal:** Coalesce consecutive static-VBO surfaces sharing shader + lightmap + fog into one `glMultiDrawElements`/`glMultiDrawElementsBaseVertex` call instead of one draw per surface. Pairs with Item 52.
  - **Status:** Existing same-shader VBO batching is retained; multi-draw is not implemented.

- [ ] **65. PVS / Frustum Culling Fast-Paths** *(Quake3e)*
  - **Files:** `code/rend2/tr_main.c`, `code/rend2/tr_world.c`, `code/qcommon/q_math.c`
  - **Goal:** (a) SSE/AVX `R_CullLocalBox` / `R_CullPointAndRadius` / `BoxOnPlaneSide` (4 planes per op); (b) cache `R_MarkLeaves` result when `viewcluster` and `areamask` are unchanged (stationary player / cutscenes) so BSP cluster marking is skipped; (c) early-out entity culling using cached per-frame frustum planes.
  - **Status:** Stationary-view leaf lookup and transformed-box bound calculations have fast paths; SIMD and further culling work remain.

- [ ] **66. UBO / Per-Frame Uniform Blocks & Bindless-Friendly State**
  - **Files:** `code/rend2/tr_glsl.c`, `code/rend2/glsl/*.glsl`
  - **Goal:** Move per-frame/per-view constants (view/projection matrices, fog, sun, dlight arrays, `u_Time`) into a single `std140` UBO uploaded once per view so `GLSL_SetUniform*` traffic drops on the already-cached path.

- [ ] **67. Hardware Instancing for Repeated Geometry (Foliage, Decals, Particles, Gibs)**
  - **Files:** `code/rend2/tr_surface.c`, `code/rend2/tr_decals.c`, `code/rend2/tr_vbo.c`
  - **Goal:** Draw repeated small meshes with `glDrawElementsInstanced` + per-instance attribute buffer (model matrix/color) instead of rebuilding vertices on the CPU each frame.

- [ ] **68. Immutable Textures & Async PBO Uploads (`GL_ARB_texture_storage` + `GL_ARB_pixel_buffer_object`)**
  - **Files:** `code/rend2/tr_image.c`, `code/rend2/tr_backend.c` (`RE_UploadCinematic`)
  - **Goal:** Allocate world textures with `glTexStorage2D` (lower driver validation cost) and stream cinematic/video frames (`wolfintro.webm`) and level-load uploads through double-buffered PBOs so uploads don't stall the render thread.

- [ ] **69. Texture Compression & VRAM Budgeting (`r_ext_compressed_textures`, BC7/BC1 offline pack)**
  - **Files:** `code/rend2/tr_image.c`, `code/rend2/tr_image_dds.c`, `tools/` script
  - **Goal:** Loader support for pre-compressed DDS (BC1/BC3/BC5/BC7) HD packs + an optional offline conversion script, plus an `r_vramBudgetMB` LRU that evicts least-recently-used mip levels (`image->frameUsed`) so 4K + `r_sofiaRenderScale 2.0` stays inside VRAM on 8–12 GB GPUs.

- [ ] **70. Front-End / Back-End Render Thread Split (`r_smp`)** *(Quake3 SMP / Quake3e)*
  - **Files:** `code/rend2/tr_cmds.c`, `code/sdl/sdl_glimp.c`, `code/client/cl_main.c`
  - **Goal:** Run the GL backend (`RB_ExecuteRenderCommands`) on a dedicated context thread while the main thread builds the next frame's command buffer, hiding CPU-bound frontend cost in heavy firefights. Long-term; needs careful `ri.*` thread safety audit.

### Math, Collision & Server

- [ ] **71. Hardware `sqrt` / SIMD Math Core (`q_math.c`)**
  - **Files:** `code/qcommon/q_math.c`, `code/qcommon/q_shared.h`
  - **Goal:** Replace the legacy `Q_rsqrt` integer bit-hack with `1.0f / sqrtf(x)` (compiles to `sqrtss`/`rsqrtss + Newton`, avoids int/float store-forward stall); add SSE/AVX paths for `VectorNormalize`, `MatrixMultiply`, `Mat4Multiply`, `AngleVectors`, and bone-matrix transforms. **Verify:** `tests/` micro-bench + NaN/precision unit test.
  - **Status:** `Q_rsqrt` already uses `sqrtf`; the wider SIMD and benchmark work remains.

- [ ] **72. Collision Trace Early-Outs (`CM_TraceThroughBrush` / `CM_TraceThroughLeaf`)** *(Quake3e)*
  - **Files:** `code/qcommon/cm_trace.c`
  - **Goal:** Add swept-AABB vs. brush-bounds rejection before the per-plane loop, skip already-tested brushes via `checkcount`, and add a fast `CM_BoxTrace` path for axis-aligned short moves. Speeds up player physics, hitscan, AI LOS, **and** the acoustics worker `CM_RayTraceReadOnly`.
  - **Status:** Swept-bound rejection and duplicate-brush checks cover normal and read-only traces; the short-move path remains.

- [ ] **73. Snapshot Build Optimization (`SV_BuildClientSnapshot`)**
  - **Files:** `code/server/sv_snapshot.c`, `code/server/sv_world.c`
  - **Goal:** Replace the `qsort` of entity numbers (`sv_snapshot.c:628`) with insertion/radix sort (list is already near-sorted), cache `SV_AreaEntities` results per client frame, and skip dormant/non-networked entities early in `SV_AddEntitiesVisibleFromPoint`.
  - **Status:** Area-query recursion stops after detecting result overflow; snapshot sorting and caching remain.

- [ ] **74. Dormant / Inactive Entity Fast-Skip in `G_RunFrame`**
  - **Files:** `code/game/g_main.c`, `code/game/g_active.c`, `code/sofia/game/`
  - **Goal:** Skip `G_RunEntity` think/physics for far, non-visible, non-moving script entities and idle AI outside `g_sofiaOverlayMaxDist`/PVS (while preserving script-trigger correctness) to cut server tick CPU in large Survival waves.
  - **Status:** Unused slots and redundant runs for unlinked `neverFree` entities are skipped; event and attachment processing remains active. General off-screen AI/script throttling is not implemented.

### AI & Gameplay Systems

- [ ] **75. Uniform-Grid Spatial Hash for AI Neighbor Queries**
  - **Files:** `code/sofia/game/g_sofia_ai.c`, `code/sofia/game/ai_sofia_squad_math.h`
  - **Goal:** Replace $O(N^2)$ pairwise loops (squad separation steering, friendly-fire line-of-fire checks, role-slot assignment, ally/fallen-body checks) with a per-frame uniform grid keyed by `origin >> 7`, rebuilt once per `G_RunFrame`.
  - **Status:** Not implemented. Preserve live positions and unlinked actors; entity movement and lifecycle changes need reliable index invalidation.

- [ ] **76. Frame-Level Visibility / Trace Cache for AI & Stealth**
  - **Files:** `code/sofia/game/g_sofia_stealth.c`, `code/sofia/game/g_sofia_ai.c`
  - **Goal:** Cache guard→player and guard→guard `trap_Trace`/PVS visibility results for the current server frame (keyed by entity pair, invalidated on movement thresholds) so multiple subsystems (stealth, callouts, utility scorer, LOF) share one trace instead of re-tracing.

### Audio

- [ ] **77. OpenAL Source Pool, Priority Scoring & Async Sound Decode**
  - **Files:** `code/client/snd_openal.c`, `code/client/snd_codec_*.c`
  - **Goal:** Pre-allocate/reuse `alGenSources` handles (no per-sound create/delete churn), apply ET: Legacy channel-stealing priority scoring (Item 12), and decode `.ogg`/`.opus`/`.wav` on a worker thread during map load/streaming so `S_RegisterSound` never hitches gameplay.
  - **Status:** Source pooling and priority/audibility-based selection are present; asynchronous sound decoding remains.

### Loading, Memory & Filesystem

- [ ] **78. Parallel Map-Load Pipeline (Threaded Image Decode)**
  - **Files:** `code/rend2/tr_image.c`, `code/renderercommon/tr_image_*.c`, `code/sofia/renderer/tr_sofia_texpool.c`
  - **Goal:** Decode JPG/PNG/TGA/DDS on a worker pool (decode-only, upload on GL thread) while the BSP/shader scripts parse, cutting map-load time (`CL_InitCGame` ~15 s on `escape2`) several-fold.
  - **Status:** Worker decoding covers JPG and TGA with main-thread upload; PNG/DDS worker decoding and performance measurements remain.

- [ ] **79. Filesystem Hash Index & Huge-Page Hunk (`FS_FOpenFileRead`, `MAP_HUGETLB`/`madvise`)**
  - **Files:** `code/qcommon/files.c`, `code/qcommon/common.c`
  - **Goal:** Ensure pk3 lookups use an open-addressing hash of lowercase paths (no linear directory scans on shader/model registration) and back the hunk/zone with `madvise(MADV_HUGEPAGE)` / `MAP_HUGETLB` to cut TLB misses on large maps (pairs with Item 35).
  - **Status:** PK3 lookup already uses a hash table with chained buckets; open addressing and huge-page allocation remain.

### Build, PGO & Profiling

- [ ] **80. PGO Hardening & Broader Training Workload**
  - **Files:** `build.sh`, `docs/BUILD_AND_PGO.md`
  - **Goal:** (a) Add `-fprofile-update=atomic` (acoustics worker/discord threads corrupt non-atomic `.gcda` counters); (b) train on multiple scenarios (`escape1` + menu + a combat/Survival map + a cinematic) and merge profiles; (c) add `-ffunction-sections -fdata-sections -Wl,--gc-sections -Wl,-O2 -Wl,--hash-style=gnu` and evaluate `-fprofile-partial-training`; (d) optional `--bolt` post-link layout pass when `llvm-bolt` is present.
  - **Status:** The OpenGL 2 renderer links with Linux `-z defs`, and the default training duration is 60 seconds. An offscreen run initialized OpenGL 2 but crashed while quitting during map startup; full PGO training/use and the broader hardening above remain to be verified or implemented.

- [ ] **81. Link-Time Size & Startup Trim**
  - **Files:** `build.sh`, `Makefile`
  - **Goal:** Strip unused sections, ensure `-fvisibility=hidden` on renderer/game modules (only export `GetRefAPI`/`vmMain`/`dllEntry`), and use `-Wl,-z,now -Wl,-z,relro` only where it doesn't hurt startup; measure cold-start time before/after.

- [ ] **82. Built-In Frame-Time Logger & Perf Regression Harness (`com_sofiaFrameLog`)**
  - **Files:** `code/qcommon/common.c`, `code/sofia/client/`, `tests/`
  - **Goal:** Optional CSV capture of per-frame CPU/GPU ms (`GL_TIMESTAMP` queries) with avg / 1% low / 0.1% low / max summary on exit, and a `timedemo`-driven `./build.sh --bench` mode so every item above can be validated with hard numbers.
