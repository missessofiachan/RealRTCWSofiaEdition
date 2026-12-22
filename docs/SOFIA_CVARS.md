# Sofia Edition — Console Commands (CVars)

Open the in-game console (`~`) and use `/seta` so settings are saved permanently to `wolfconfig.cfg`.

## World-Space Overlay

| CVar | Default | Values | Description |
| :--- | :--- | :--- | :--- |
| `cg_sofiaTreasureOverlay` | `0` | `0` / `1` | Shows **GOLD** waypoints (`<dist>m`) for uncollected treasures (`IT_TREASURE`). |
| `cg_sofiaSecretOverlay` | `0` | `0` / `1` | Shows **SECRET** waypoints (`<dist>m`) for unfound secrets; disappears when triggered. |
| `cg_sofiaNavOverlay` | `0` | `0` / `1` | Shows **ENTRY** (green) and **EXIT** (orange) waypoints. |
| `cg_sofiaObjectiveOverlay` | `0` | `0` / `1` | Shows **OBJECTIVE** (violet) waypoints. |
| `cg_sofiaOverlayAlpha` | `1.0` | `0.1` – `1.5` | Global opacity multiplier for the Sofia overlay. |
| `cg_sofiaOverlayScale` | `1.0` | `0.5` – `2.5` | Global size multiplier for the Sofia overlay. |
| `cg_sofiaOverlayMaxDist` | `0` | `0`+ (meters) | Max overlay distance in meters (`0` = unlimited). |
| `cg_sofiaOverlayShowDist` | `1` | `0` / `1` | Show distance in meters on the overlay pill. |
| `cg_sofiaOverlayFocusOnly` | `1` | `0` / `1` | `1`: crosshair-focused pill only, `0`: all on-screen markers. |
| `cg_sofiaOverlayOffscreen` | `1` | `0` / `1` | Show edge-clamped dots for off-screen markers. |
| `cg_sofiaOverlayLOS` | `0` | `0` / `1` | Hide markers occluded by world geometry. |
| `r_sofiaRenderScale` | `1.0` | `0.5` – `2.0` | Internal 3D render resolution scale in `rend2` (e.g. `1.5` = supersampling; requires `/vid_restart`). |

```text
/seta cg_sofiaTreasureOverlay 1
/seta cg_sofiaSecretOverlay 1
/seta cg_sofiaNavOverlay 1
/seta cg_sofiaObjectiveOverlay 1
```

## Input & Aim

| CVar | Default | Values | Description |
| :--- | :--- | :--- | :--- |
| `cl_subtickAim` | `1` | `0` / `1` | Bypasses `m_filter` smoothing lag and flushes attack-edge packets immediately without waiting for `cl_maxpackets`. |
| `cl_sofiaLowLatency` | `1` | `0` = off, `1` = JIT + queue depth 1, `2` = Ultra (depth 0) | Vendor-agnostic Reflex-style JIT pre-input sleep + `GL_ARB_sync` render queue cap. |
| `cl_sofiaLatencyMarginUs` | `600` | `100` – `4000` | Safety headroom (µs) subtracted from JIT pre-input sleep. |
| `cl_sofiaVrrAutoCap` | `0` | `0` / `1` | Auto-caps uncapped FPS to `Hz - Hz^2/3600` for VRR. |
| `cl_sofiaSpZeroLag` | `1` | `0` / `1` | Eliminates 1-frame SP loopback delay when active. |
| `cl_sofiaLateLatch` | `0` | `0` / `1` | Visual-only pre-render camera mouse late-latch. |
| `cl_sofiaLatencyDebug` | `0` | `0` / `1` | Prints `cpu`, `gpu`, `sleep`, `fence`, and `estTotal` ms telemetry. |
| `cl_sofiaDiscordRPC` | `1` | `0` / `1` | Off-thread Discord Rich Presence (level name, Survival wave, HP%, weapon, secrets, gold). |
| `g_sofiaStealth` | `1` | `0` / `1` | Tier 1 StealthCat AI (gradual suspicion, light/crouch visibility, surface/wall noise scaling, LKP decay). |
| `cg_sofiaStealthHud` | `0` | `0` / `1` | Directional detection arc ticks around crosshair when AI suspicion rises. |
| `g_sofiaAI` | `1` | `0` / `1` | Tier 1 CAI (suppression/pinning, 2s radio alert delay, friendly-fire hold, Turing Test humanization, utility scorer). |
| `g_sofiaAiHardcore` | `4` | `0` = standard, `1` = Hardened, `2` = Brutal, `3` = Elite, `4` = Nightmare | AI difficulty multiplier: tightens accuracy (`0.78x`–`0.45x`), speeds up reactions, resists suppression, and widens stealth hearing (`1.30x`–`1.85x`). |
| `g_sofiaAiCallouts` | `1` | `0` / `1` | Audible contextual squad voice barks on tactic transitions with per-NPC and squad-wide cooldowns. |
| `g_sofiaDynamicScripting` | `1` | `0` / `1` | Online playbook weight adaptation (`[0.5, 2.0]`) feeding into the Utility Scorer. |
| `g_sofiaDirector` | `-1` | `-1` = auto (Survival on, Campaign off), `0` = off, `1` = on | 1D AI Director (`BUILD_UP` / `PEAK` / `RELAX`) pacing scalar. |
| `g_sofiaMorale` | `1` | `0` / `1` | OCC-inspired affective appraisal & squad morale (`STEADY` / `SHAKEN` / `BROKEN`) feeding into utility & callouts. |
| `g_sofiaRoomPlanner` | `1` | `0` / `1` | Room-level symbolic portal/doorway squad planner (`PLAN_PIN_AND_FLANK`, `PLAN_FALLBACK_REGROUP`). |
| `g_sofiaAiTelemetry` | `0` | `0` / `1` | Opt-in JSONL combat analytics ring buffer written to `sofia_ai_telemetry.jsonl`. |
| `g_sofiaSurvivalHunt` | `0` | `0` / `1` | Survival hide-and-seek: guards fan out to sweep LKP & map instead of omnisciently knowing where you are. |
| `pm_sofiaSlide` | `1` | `0` / `1` | Balanced tactical sprint-slide (stamina/cooldown gated, downhill slope boost, jump-cancel speed clamp, ADS block). |
| `pm_sofiaInputBuffer` | `1` | `0` / `1` | Short-window (`120ms`) input buffering for jump, semi-auto/bolt-action/melee/throw fire, weapon switch, reload, & quick grenade. |
| `pm_sofiaParkour` | `1` | `0` / `1` | Master toggle for Mirror's Edge-inspired tactical movement suite (`0` restores vanilla RealRTCW movement). |
| `pm_sofiaSprintFlow` | `1` | `0` / `1` | Progressive sprint momentum ramp, cornering bleed, weapon-weight scaling, and stride camera/viewmodel feel. |
| `pm_sofiaVault` | `1` | `0` / `1` | Contextual 2-trace vault (`19–36u`) and ledge mantle (`37–56u`), stamina/cooldown gated, disabled for Heavy weapons. |
| `pm_sofiaLandRoll` | `1` | `0` / `1` | Timed pre-land crouch cushion reducing non-lethal fall damage by `45%`. |
| `cg_sofiaQuickTurn` | `1` | `0` / `1` | Enables `sofia_quickturn` command for a smooth `0.18s` `180°` yaw pivot (`0.5s` cooldown). |

```text
/seta cl_subtickAim 1
/seta cl_sofiaLowLatency 1
/seta cl_sofiaLatencyMarginUs 600
/seta cl_sofiaVrrAutoCap 0
/seta cl_sofiaSpZeroLag 1
/seta cl_sofiaLateLatch 0
/seta cl_sofiaLatencyDebug 0
/seta cl_sofiaDiscordRPC 1
/seta g_sofiaStealth 1
/seta cg_sofiaStealthHud 0
/seta g_sofiaAI 1
/seta g_sofiaAiHardcore 4
/seta g_sofiaAiCallouts 1
/seta g_sofiaDynamicScripting 1
/seta g_sofiaDirector -1
/seta g_sofiaMorale 1
/seta g_sofiaRoomPlanner 1
/seta g_sofiaAiTelemetry 0
/seta g_sofiaSurvivalHunt 0
/seta pm_sofiaSlide 1
/seta pm_sofiaInputBuffer 1
/seta pm_sofiaParkour 1
/seta pm_sofiaSprintFlow 1
/seta pm_sofiaVault 1
/seta pm_sofiaLandRoll 1
/seta cg_sofiaQuickTurn 1
```

## Steam Launch Options

Set in **Steam → Properties → General → Launch Options** for native Linux + Achievements + Rich Presence + Workshop:

```bash
./launcher # %command%
```

### Visual Animation Smoothing
| CVar | Default | Values | Description |
| :--- | :---: | :--- | :--- |
| `cg_sofiaSmoothAnim` | `1` | `0` = vanilla linear<br>`1` = smoothstep + 75ms pose cross-fade<br>`2` = smootherstep | Purely client-side keyframe easing & pose transition blending (zero combat/hitbox impact). |
| `com_sofiaFramePacing` | `1` | `0` = vanilla ms pacing, `1` = microsecond hybrid sleep+spin | Eliminates 1ms timer jitter on `com_maxfps` on Linux. |
| `com_maxfpsUnfocused` | `60` | `0` = disabled, `> 0` = FPS cap | Lower FPS cap when the window is unfocused / alt-tabbed. |
| `com_maxfpsMinimized` | `15` | `0` = disabled, `> 0` = FPS cap | Lower FPS cap when the window is minimized. |
| `com_affinityMask` | `0` | `0` = OS default, `auto` = auto-pin to P-cores, bitmask = manual CPU mask | Pins the main engine thread to P-cores (`auto`) or specific CPU cores on Linux (`sched_setaffinity`). |

> **Tip:** Pairing `com_affinityMask` (pinning to P-cores / a single CCD) with `com_sofiaFramePacing 1` prevents the Linux scheduler from migrating the `1.5ms` `CLOCK_MONOTONIC` spin-wait tail onto E-cores mid-frame.

| CVar | Default | Values | Description |
| :--- | :---: | :--- | :--- |
| `r_mergeLightmaps` | `1` | `0` = vanilla 128x128 lightmaps, `1` = merged 2048x2048 atlases | Packs BSP lightmaps into large atlases to cut texture-bind state changes (`vid_restart` to toggle). |
| `r_vbo` | `1` | `0` = vanilla client-side arrays, `1` = static BSP world VBO caching | Caches static BSP world faces in GPU VBOs (`GL_STATIC_DRAW`) (`vid_restart` to toggle). |
| `r_sofiaFbo` | `1` | `0` = disabled, `1` = enabled | Offscreen FBO scene rendering with MSAA/HDR support. |
| `r_hdr` | `1` | `0` = `GL_RGBA8`, `1` = `GL_RGBA16F` | Uses 16-bit float HDR render target when `r_sofiaFbo` is active (falls back to `GL_RGBA8` if unsupported). |
| `r_sofiaBloom` | `1` | `0` = off, `1` = subtle bloom | Optional subtle bloom pass on the resolved FBO scene. |
| `fs_pk3Cache` | `1` | `0` = disabled, `1` = disk cache (`pk3cache.dat`) | Caches `.pk3` central-directory metadata and checksums on disk to speed up startup and `FS_Restart`. |
| `g_sofiaExemptBosses` | `0` | `0` = disabled (default), `1` = exempt bosses & super-soldiers | Exempts bosses and super-soldiers (Proto/Super Soldiers, Heinrich, Helga) from human tactical AI overrides. Mindless/beast enemies (zombies, lopers, dogs, flesh) are always exempted. |

```text
/seta cg_sofiaSmoothAnim 1
/seta com_sofiaFramePacing 1
/seta com_maxfpsUnfocused 60
/seta com_maxfpsMinimized 15
/seta com_affinityMask 0
/seta r_mergeLightmaps 1
/seta r_vbo 1
/seta r_sofiaFbo 1
/seta r_hdr 1
/seta r_sofiaBloom 1
/seta fs_pk3Cache 1
/seta g_sofiaExemptBosses 0
```

### OpenAL EFX Sound Occlusion & HRTF
| CVar | Default | Values | Description |
| :--- | :---: | :--- | :--- |
| `s_alDevice` | empty | OpenAL output device name | Selects an output device; run `snd_restart` to apply. Empty uses the default device. |
| `s_alAvailableDevices` | empty | Read-only device list | Available OpenAL output devices, refreshed on sound initialization when enumeration is supported. |
| `s_sofiaOcclusion` | `1` | `0` = disabled, `1` = enabled | Real-time 5-ray OpenAL EFX low-pass sound occlusion through walls and doors. |
| `s_sofiaOcclusionStrength` | `0.25` | `0.0` – `1.5` | Scales low-pass and gain attenuation intensity. |
| `s_sofiaOcclusionDoors` | `1` | `0` = world BSP only, `1` = include `SOLID_BMODEL` doors | Traces dynamic `SOLID_BMODEL` doors/elevators from the client snapshot. |
| `s_sofiaHRTF` | `1` | `0` = off, `1` = request `ALC_HRTF_SOFT` | Requests OpenAL Soft HRTF binaural spatialization on context creation (`snd_restart` to apply). |
| `s_sofiaOcclusionDebug` | `0` | `0` = off, `1` = throttled console stats | Prints active occluded source count, average occlusion, and cached bmodels. |
| `s_sofiaReverb` | `1` | `0` = disabled, `1` = enabled | Continuous 14-ray geometry-driven OpenAL EFX reverb. |
| `s_sofiaReverbStrength` | `1.0` | `0.0` – `1.5` | Scales wet reverb gain without altering decay time or HF damping. |
| `s_sofiaReverbDebug` | `0` | `0` = off, `1` = throttled console stats | Prints `skyRatio`, `roomSize`, `absorption`, `decayTime`, and wet `gain`. |
| `s_sofiaAirAbsorption` | `1` | `0` = off, `1` = enabled | Distance-based high-frequency air absorption (`300u`–`2000u`). |
| `s_sofiaDiffraction` | `1` | `0` = off, `1` = enabled | Virtual doorway/corner source bending from the 5-ray occlusion bundle. |
| `s_sofiaMicroVar` | `1` | `0.0` – `1.5` | Anti-repetition pitch & gain micro-variation (voices/music/loops locked). |
| `s_sofiaSourceRadius` | `1` | `0` = off, `1` = enabled | Volumetric `AL_SOFT_source_radius` sizing on ambient loops and blasts. |
| `s_sofiaLimiter` | `1` | `0` = off, `1` = enabled | Enables `ALC_OUTPUT_LIMITER_SOFT` soft output limiting (`snd_restart` to apply). |
| `s_sofiaBlastDuck` | `1` | `0.0` – `1.5` | Brief blast concussion ducking and HF dip on nearby explosions. |

```text
/seta s_sofiaOcclusion 1
/seta s_sofiaOcclusionStrength 0.25
/seta s_sofiaOcclusionDoors 1
/seta s_sofiaHRTF 1
/seta s_sofiaOcclusionDebug 0
/seta s_sofiaReverb 1
/seta s_sofiaReverbStrength 1.0
/seta s_sofiaReverbDebug 0
/seta s_sofiaAirAbsorption 1
/seta s_sofiaDiffraction 1
/seta s_sofiaMicroVar 1
/seta s_sofiaSourceRadius 1
/seta s_sofiaLimiter 1
/seta s_sofiaBlastDuck 1
```

### OpenGL 2 (`rend2`) Renderer
| CVar | Default | Values | Description |
| :--- | :---: | :--- | :--- |
| `cl_renderer` | `"opengl2"` | `"opengl2"` / `"opengl1"` | Selects `renderer_sp_opengl2_x86_64.so` (default) or `renderer_sp_opengl1_x86_64.so` (`vid_restart` to switch). |
| `r_sunShadows` | `1` | `0` / `1` | Cascaded Sun Shadows (CSM) on outdoor maps with sky sun. |
| `r_persistentMapping` | `1` | `0` / `1` | Enables synchronized persistent-mapped dynamic tessellation buffers when `GL_ARB_buffer_storage` and sync objects are supported; otherwise uses the existing streaming fallback. (`vid_restart` to toggle.) |
| `r_shadowMapSize` | `2048` | `512` – `4096` | CSM shadow-map resolution per cascade. |
| `r_shadowFilter` | `2` | `0` / `1` / `2` | PCF shadow filtering (`2` = 9-tap IGN-rotated Poisson). |
| `r_shadowBlur` | `1` | `0` / `1` | Depth-aware shadow softening pass. |
| `r_dlightMode` | `1` | `0` / `1` / `2` | Windowed inverse-square dynamic lights & bounded 2-slot point-light shadow FBOs. |
| `r_ext_framebuffer_multisample` | `4` | `0` / `2` / `4` / `8` | MSAA sample count on the HDR FBO. |
| `r_pshadowDist` | `512` | `0` – `512` | Grounded indoor projected entity shadow distance (skipped outdoors when CSM is active). |
| `r_autoExposure` | `1` | `0` / `1` | Clamped eye-adaptation auto-exposure (`1.2s` smooth adaptation). |
| `r_ssao` | `0` | `0` / `1` | Screen-space ambient occlusion (off by default; TODO). |

```text
/seta cl_renderer "opengl2"
/seta r_sunShadows 1
/seta r_shadowMapSize 2048
/seta r_shadowFilter 2
/seta r_shadowBlur 1
/seta r_dlightMode 1
/seta r_ext_framebuffer_multisample 4
/seta r_pshadowDist 512
/seta r_autoExposure 1
/seta r_ssao 0
```

## Profiler & Stall Diagnostics

| CVar | Default | Flags | Description |
| :--- | :---: | :---: | :--- |
| `sofia_profiler` | `1` | `CVAR_ARCHIVE` | Enable default-on CPU, GPU, memory, and storage profiling. Set to `0` during PGO training (`build.sh` does this automatically). |
| `sofia_profiler_stall_ms` | `16.6` | `CVAR_ARCHIVE` | Frame CPU time threshold (ms) above which a stall record is captured and classified. |
| `sofia_profiler_stall_log` | `0` | `CVAR_ARCHIVE` | Print immediate `SOFIA_STALL` alerts to the console when a stall occurs. |
| `sofia_profiler_log` | `1` | `CVAR_ARCHIVE` | Auto-append `SESSION`, `STALL`, and 10s `SUMMARY` lines to `sofia_perf.log` in the writable homepath. |

**Console commands:** `sofia_prof` (context + FPS/1%low/0.1%low + CPU/GPU/memory/storage table), `sofia_stalls` (16 most recent classified stalls), `sofia_prof_files` (32 most recent slow/large `FS_Read` loads), `sofia_prof_dump` (export `sofia_trace.json` for Perfetto / Chrome Tracing), `sofia_prof_reset` (clear history and stall buffers).
