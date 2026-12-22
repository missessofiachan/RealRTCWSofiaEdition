# Sofia Edition — Architecture, Feature Specification & Porting Guide

Sofia Edition isolates all gameplay, rendering, input, and platform enhancements into standalone `*_sofia_*.{h,c}` modules connected to upstream engine files via single-line hooks. Pure mathematical logic is further split into engine-agnostic `*_math.h` headers, enabling host-side unit testing without compiling or linking the full id Tech 3 / RealRTCW game modules.

## Table of Contents

* [System Architecture & Integration Contract](#system-architecture--integration-contract)

* [1. Stealth Subsystem](#1-stealth-subsystem)

* [2. Combat Intelligence AI](#2-combat-intelligence-ai)

* [3. AAA World-Space Overlay](#3-aaa-world-space-overlay)

* [4. Visual Animation Smoothing](#4-visual-animation-smoothing)

* [5. Subtick Aim & Off-Thread Discord RPC](#5-subtick-aim--off-thread-discord-rpc)

* [6. Native Linux Steamshim & Portable Builds](#6-native-linux-steamshim--portable-builds)

* [7. Standalone Unit Tests & Porting Verification](#7-standalone-unit-tests--porting-verification)

* [9. Dual-Renderer (`opengl2` / `rend2`), Hot-Path & Stealth Extensions](#9-dual-renderer-opengl2--rend2-hot-path--stealth-extensions)

* [10. Next-Gen Tactical AI (Wave 1 & Wave 2)](#10-next-gen-tactical-ai-wave-1--wave-2)

* [11. Grounded Tactical Movement & Traversal Suite](#11-grounded-tactical-movement--traversal-suite)

* [12. Small-Arms Ballistics & Hardcore AI Presets](#12-small-arms-ballistics--hardcore-ai-presets)

* [13. Survival Wave Spawning & Squad Cohesion Fixes](#13-survival-wave-spawning--squad-cohesion-fixes)

* [14. Lessons Learned](#14-lessons-learned)

* [15. Coding Style & Modular Refactoring Guide](#15-coding-style--modular-refactoring-guide)

* [16. Cross-Project Porting Blueprint](#16-cross-project-porting-blueprint)

## System Architecture & Integration Contract

### Layer & Module Isolation

Each feature lives strictly in the engine layer that owns its authority, minimizing merge conflicts during upstream rebases:

* **Server Simulation (`game`):** `g_sofia_stealth.*`, `g_sofia_ai.*`, and `g_sofia_overlay.*` own authoritative detection state, squad tactics, and world entity scanning.

* **Client Presentation (`cgame`):** `cg_sofia_stealth.*`, `cg_sofia_overlay.*`, and `cg_sofia_anim.*` handle HUD projection, directional threat arcs, and purely visual keyframe easing with zero server-side side effects.

* **Engine Client (`client`):** `cl_sofia_subtick.*` and `cl_sofia_discord.*` run in the native client binary so input latency tweaks and background IPC persist across `fs_game` mod reloads.

* **Platform & Build Layer:** `steamshim_parent_linux.c` and `build.sh` decouple Steam integration and runtime libraries from host OS packages.

### Master Upstream Hook Map

| Upstream File | Hooked Function | Sofia Hook | Purpose | 
| ----- | ----- | ----- | ----- | 
| `ai_cast_sight.c` | `AICast_CheckVisibility` | `G_SofiaStealth_FilterSight()` | Intercepts instant sight checks with gradual suspicion accumulation | 
| `ai_cast_fight.c` | `AICast_AudibleEvent` | `G_SofiaStealth_ScaleAudibleRange()` | Applies surface material and crouch multipliers to noise radius | 
| `g_weapon.c` | Weapon fire / `Bullet_Fire` | `G_SofiaStealth_OnPlayerFire()`, `G_SofiaAI_OnBulletTrace()` | Triggers muzzle-flash visibility spikes, gunfire alerts, and suppression traces | 
| `g_combat.c` | `G_Damage` | `G_SofiaAI_OnDamaged()` | Triggers snap-turn retaliation toward the attacker | 
| `cg_players.c` | `CG_RunLerpFrame`, `CG_RunLerpFrameRate`, `CG_SetLerpFrameAnimationRate` | `SofiaAnim_SmoothBacklerp()`, `CG_SofiaMinTransitionTime()` | Applies Hermite/Perlin easing and `75ms` non-firing pose blend floor | 
| `cg_weapons.c` | `CG_RunLerpFrame` | `SofiaAnim_SmoothBacklerp()` | Smooths first-person viewmodel animation transitions | 
| `cl_input.c` / `cl_main.c` | `CL_MouseMove`, `CL_ReadyToSendPacket` | `cl_sofia_subtick` hooks | Bypasses mouse smoothing and flushes attack rising-edge packets immediately | 
| `sdl_input.c` | `IN_ProcessEvents` | Fractional mouse coalescing | Accumulates `SDL_EVENT_MOUSE_MOTION` float deltas across the event batch and preserves sub-pixel remainders |
| `common.c` | `Com_Frame` | `Com_SofiaPaceFrame()` (`com_sofiaFramePacing`) | Hybrid `CLOCK_MONOTONIC` + `nanosleep` + `1.5ms` spin-wait tail for jitter-free `com_maxfps` |
| `ai_cast_think.c` | `AICast_UpdateInput` | `G_SofiaAI_ApplyMoveInput()` | Drives AI dodges, backpedals, bounding, and flanks through `Pmove` so real leg animations play without sliding |
| `tr_bsp.c` | `R_LoadLightmaps`, `ParseFace`, `ParseMesh` | `r_mergeLightmaps` atlas packing | Packs `128x128` lightmaps into `2048x2048` atlases and remaps `(s, t)` UVs |
| `tr_bsp.c` / `tr_backend.c` | `RE_LoadWorldMap`, `RB_RenderDrawSurfList` | `R_SofiaVBO_BuildWorld()`, `RB_SofiaVBO_TryDrawFace()` | Caches static `SF_FACE` BSP geometry in GPU VBOs (`r_vbo 1`) |
| `tr_init.c` / `cl_cgame.c` / `cg_sofia_stealth.c` | `GetRefAPI`, `CG_R_LIGHTFORPOINT`, `CG_DrawSofiaStealthHud` | `R_LightForPoint` → `sofia_light` → `SofiaStealth_LightFactor()` | Samples BSP lightgrid luminance at player origin for Thief-style shadow stealth |
| `common.c` / `files.c` / `q_math.c` | `Com_ApplyAffinityMask`, `FS_LoadZipFile`, `Q_rsqrt`/`VectorNormalize` | `com_affinityMask auto`, `MAX_FILEHASH_SIZE 4096`, `fs_pk3Cache` (`pk3cache.dat`), `sqrtf`/`fabsf` | Auto-pins main thread to Linux P-cores, caches `.pk3` metadata on disk for fast startup, speeds up heavy Workshop `.pk3` lookups, and removes x86_64 int/float stalls |

### Centralized CVar Reference

| CVar | Layer | Default | Modes / Behavior | 
| ----- | ----- | ----- | ----- | 
| `g_sofiaStealth` | `game` | `1` | Enables gradual suspicion, acoustic scaling, gunfire investigation, and combat de-escalation | 
| `cg_sofiaStealthHud` | `cgame` | `0` | Toggles the `28px` radial crosshair detection arc | 
| `g_sofiaAI` | `game` | `1` | Enables suppression, pinning, squad slots, bounding, flushing grenades, and adaptive tactics | 
| `g_sofiaSurvivalHunt` | `game` | `0` / mode | Enables map-wide coordinated LKP pack search (campaign scopes search to `700` units) | 
| `cg_sofiaTreasureOverlay` | `cgame` | `0` | Renders world-space markers for `IT_TREASURE` items (`T`) | 
| `cg_sofiaSecretOverlay` | `cgame` | `0` | Renders world-space markers for resolved `foundsecret` triggers (`S`) | 
| `cg_sofiaNavOverlay` | `cgame` | `0` | Renders markers for Entry (`N`) and Exit (`E`) | 
| `cg_sofiaObjectiveOverlay` | `cgame` | `0` | Renders markers for active Objectives (`O`) | 
| `cg_sofiaSmoothAnim` | `cgame` | `1` | `0` = vanilla linear, `1` = Hermite smoothstep, `2` or higher = Perlin smootherstep | 
| `cl_subtickAim` | `client` | `0` | Bypasses `m_filter` smoothing and immediately flushes `BUTTON_ATTACK` rising-edge packets | 
| `cl_sofiaDiscordRPC` | `client` | `1` | Enables the background `pthread` Discord Unix-socket Rich Presence client | 

## 1. Stealth Subsystem

**Modules:** `g_sofia_stealth_math.h`, `g_sofia_stealth.{h,c}`, `cg_sofia_stealth.{h,c}`

**CVars:** `g_sofiaStealth` (`1`), `cg_sofiaStealthHud` (`0`)

### Detection State Machine & Suspicion Math

Vanilla id Tech 3 / RTCW AI treats line-of-sight detection as a near-binary state flip. Sofia replaces this by intercepting `AICast_CheckVisibility` via `G_SofiaStealth_FilterSight()` and maintaining a continuous per-guard suspicion scalar $s \in [0.0, 1.0]$:

* **Accumulation:** While the player is inside the guard's view cone with clear line-of-sight (LOS), suspicion fills proportionally to player visibility and inversely to distance. Guards do not enter full `AISTATE_COMBAT` until $s$ reaches `1.0`.

* **Player Visibility (`0.12` to `1.0`):** Scales dynamically with stance (**crouch** applies a `0.55x` multiplier) and **horizontal movement speed**.

* **Muzzle-Flash Spike:** Firing an unsuppressed weapon (`G_SofiaStealth_OnPlayerFire()` in `g_weapon.c`) forces player visibility to `1.0` immediately, decaying linearly back to baseline over `1.5s`. Silenced weapons (`WP_SILENCER`, `WP_STEN`, `WP_SNOOPERSCOPE`, `WP_KNIFE`) bypass this spike. *(Roadmap: integrate shootable light fixtures to drop local light sampling dynamically.)*

* **Decay, De-escalation & High-Alert Memory:** When LOS breaks, suspicion decays at `-0.04/s`. After `30s` completely out of sight with suspicion near `0.0`, `AICast_SofiaDeescalate()` transitions `cs->aiState` from `AISTATE_COMBAT` back to `AISTATE_ALERT` and clears `enemyNum` to `-1`. A persistent `wasAlerted` flag increases subsequent suspicion fill rates by `1.5x` so guards stay hyper-vigilant once disturbed.

### Surface-Aware Acoustics & Gunfire Investigation

`G_SofiaStealth_ScaleAudibleRange()` modulates `AICast_AudibleEvent` (`ai_cast_fight.c`) by tracing surface flags beneath the player and applying stance dampening. Separately, `G_SofiaStealth_OnGunfire()` (throttled to `500ms` per shooter) dispatches investigative sound events to both friendly and hostile actors.

| Acoustic Source / Modifier | Value / Multiplier | Behavior Notes | 
| ----- | ----- | ----- | 
| `SURF_METAL` | `1.3x` radius | Amplifies footsteps on grates, catwalks, and steel plating | 
| `SURF_WOOD` | `1.1x` radius | Slightly louder creaking floorboards and stairs | 
| `SURF_GRASS` / `SURF_CARPET` | `0.6x` radius | Dampens movement audio on soft terrain | 
| Player Crouch | `0.35x` radius | Stacks multiplicatively with surface type | 
| Silenced Gunfire | `180` units | Short-range mechanical action noise only | 
| Standard Gunfire | `900` units | Pistols, SMGs, standard rifles | 
| Heavy Gunfire | `1400` units | Sniper rifles, explosives, heavy MGs | 
| Wall Occlusion | `0.55x` radius | Applied when world geometry blocks the direct acoustic ray | 
| Unobstructed Close Shot | `< 250` units | Instant full alert (`1.0`) and immediate snap-turn toward shooter | 
| Mid / Far Gunfire | `>= 250` units | Suspicion capped at `0.85` (triggers investigation without psychic auto-aim) | 

### Client HUD Protocol

Every `100ms`, the server serializes active threats whose suspicion exceeds `0.05` into a compact `sofia_stealth` server command containing each guard's relative yaw angle and suspicion level. `cg_sofia_stealth.c` renders subtle directional ticks along a `28px` radius ring centered on the crosshair, interpolating color from amber (low awareness) to saturated red (imminent combat lock).

### Cross-Engine Porting Matrix

| Stealth Primitive | id Tech 3 (RealRTCW) | Source Engine | Unity / Unreal Engine | 
| ----- | ----- | ----- | ----- | 
| Light sampling | `trap_R_LightForPoint` | `engine->GetLightForPoint` | Light Probe / Lightmap / Volumetric Lightmap sample | 
| Surface flags | `pm->ps` / `trace.surfaceFlags` | `surfacedata_t::game.material` | `PhysicMaterial` / `UPhysicalMaterial` (`EPhysicalSurface`) | 
| Acoustic dispatch | `AICast_AudibleEvent` | `CSoundEnt::InsertSound` | `AISense_Hearing` (`UAISense_Hearing::ReportNoiseEvent`) | 
| Sight / LOS gate | `AICast_CheckVisibility` | `CAI_BaseNPC::FInViewCone` + LOS trace | `AISense_Sight` custom visibility filter | 
| De-escalation hook | `cs->aiState` + `enemyNum = -1` | `SetSchedule(SCHED_ALERT_STAND)` | Blackboard target clear + Behavior Tree alert branch | 

## 2. Combat Intelligence AI

**Modules:** `g_sofia_ai_math.h`, `g_sofia_ai.{h,c}`

**CVars:** `g_sofiaAI` (`1`), `g_sofiaSurvivalHunt`

### Suppression & Pinning Mechanics

Every player bullet ray executes `G_SofiaAI_OnBulletTrace()` inside `g_weapon.c`, computing the closest point on the bullet segment to nearby enemy AIs. Near-misses within `96` units inject `0.12` to `0.35` suppression depending on proximity:

| Suppression Range | Tactical State | AI Behavioral Effect | 
| ----- | ----- | ----- | 
| `0.00` – `0.34` | Unsuppressed / Pressured | Weapon spread widens progressively (scales up to `2.5x` max) | 
| `0.35` – `0.74` | Suppressed | Widened spread plus lateral evasive jinking during movement | 
| `0.75` – `1.00` | **Pinned** | Forces `PMF_DUCKED` crouch posture and suppresses weapon discharge inside `Bullet_Fire` | 

### Micro-Tactical Reactions

* **2-Second Radio Alert Delay:** Full detection calls `G_SofiaAI_QueueRadioAlert()`, starting a `2000ms` countdown before broadcasting the player's position to neighboring squads. Eliminating the spotter inside this 2-second window preserves local stealth.

* **Friendly-Fire Hold & Damage Guard:** `G_SofiaAI_HasFriendlyInLineOfFire()` traces the intended firing corridor and temporarily holds fire if an allied entity obstructs the shot. In addition, `G_Damage()` in `g_combat.c` blocks same-team AI-to-AI damage (`targ->aiCharacter && attacker->aiCharacter && targ->aiTeam == attacker->aiTeam`) to prevent stray fire or splash from killing teammates.

* **Squad Separation Steering:** `G_SofiaAI_ApplyMoveInput()` in `g_sofia_ai.c` applies a lightweight repulsion nudge when living same-team AIs are within `56` units XY (`±48` units Z), including a deterministic opposite-side breakaway when two AIs overlap exactly (`distSq < 1.0f`). Urgent dodges/backpedals still take priority.

* **Snap Retaliation:** `G_SofiaAI_OnDamaged()` (hooked in `G_Damage` inside `g_combat.c`) immediately rotates struck guards toward the damage origin, eliminating sluggish reaction turns when flanked.

* **Threat Avoidance & Reload Cover:**

  * **Explosives:** Live grenades or dynamite within `220` units trigger an immediate dive away at `240` u/s.

  * **Melee Rush:** A knife-wielding player closing within `140` units causes the guard to backpedal at `180` u/s while creating firing separation.

  * **Reload Vulnerability:** Reaching `0` rounds in the active magazine triggers an automatic fallback vector toward cover during reload.

### Squad Coordination, Flushing & Adaptive Director

* **Dynamic Squad Slot Budgets (`SofiaAI_InitSquadSlots`):** Evaluates all active, unpinned AIs within `1200` units and allocates role slots dynamically to prevent "conga-line" rushing:

  * `maxAdvance`: `2` when squad size `>= 4`; otherwise `1`.

  * `maxFlank`: `2` when squad size `>= 5`; otherwise `1`.

  * `maxGrenade`: strictly `1` concurrent thrower per squad.

* **Cover-to-Cover Bounding:** Designated advancers execute `2.5s` push windows at `90` u/s while non-bounding squadmates hold position and lay down suppressing fire.

* **Tactical Flushing Grenades:** Tracks player dwell time; if the player remains within a `128`-unit radius for `>= 4000ms`, a squad member positioned `250`–`900` units away with grenade ammo in clip (`ammoclip > 0`) and a verified clear overhead parabolic arc throws a `fire_grenade`. Governed by a shared `12s` squad cooldown.

* **Door Sense & Playstyle Adaptation:** Monitors `func_door` and `func_door_rotating` state transitions, emitting a `384`-unit local awareness event when doors open nearby. Continuously classifies player behavior: against a `RUSHER` profile, AI tightens counter-fire spread (`0.85x`); against a `SNIPER` profile, AI boosts flanking movement speed to `105` u/s.

* **Coordinated LKP Pack Search:** Squads share a decaying `25s` Last Known Position (LKP) and fan out using rotating radial search offsets (`SofiaAI_SurvivalSearchOffset`) refreshed every `4s`. In normal single-player campaign maps, participation is strictly gated to guards within `700` units of the LKP so distant scripted encounters remain undisturbed.

## 3. AAA World-Space Overlay

**Modules:** `g_sofia_overlay.{h,c}`, `cg_sofia_overlay.{h,c}`

**CVars:** `cg_sofiaTreasureOverlay` (`0`), `cg_sofiaSecretOverlay` (`0`), `cg_sofiaNavOverlay` (`0`), `cg_sofiaObjectiveOverlay` (`0`)

### Server-Side Entity Scanner

`G_SendSofiaMarkers()` executes every `500ms` on the server, filtering active map entities into five typed markers without modifying map BSPs or entity scripts:

| Code | Category | Entity & Flag Matching Criteria | Lifecycle / Cleanup | 
| ----- | ----- | ----- | ----- | 
| `T` | Treasure | `IT_TREASURE` items where `!(ent->s.eFlags & EF_NODRAW)` | Disappears upon pickup | 
| `S` | Secret | `foundsecret` script events (`curEvent->params` / `ent->scriptName`), resolved 1-hop across `target_script_trigger` -> `trigger_once` or `func_*` brushes | Clears once secret trigger fires | 
| `N` | Entry | `info_player_start` spawn origin | Persistent map landmark | 
| `E` | Exit | `trigger_changelevel`, `target_changelevel`, or `changelevel` script triggers | Persistent map landmark | 
| `O` | Objective | `trigger_objective_info` (`ent->message`), or active `IT_KEY` / `IT_CLIPBOARD` items (`!(eFlags & EF_NODRAW)`, `!(svFlags & SVF_NOCLIENT)`, `contents != 0`, `item->pickup_name`) | Vanishes once collected or read | 

### Client-Side 3D-to-2D Projection

`cg_sofia_overlay.c` transforms each marker's world origin into virtual `640x480` screen space using the client's camera basis vectors (`viewaxis[0]` forward, `viewaxis[1]` left, `viewaxis[2]` up):

```
vec3_t delta;
VectorSubtract(origin, vieworg, delta);

float fwd   = DotProduct(delta, viewaxis[0]);
float right = -DotProduct(delta, viewaxis[1]);
float up    = DotProduct(delta, viewaxis[2]);

float halfFovX = tanf(DEG2RAD(fov_x * 0.5f));
float halfFovY = tanf(DEG2RAD(fov_y * 0.5f));

/* Guard against behind-camera projection inversion when fwd <= 0.001f */
float sx = 320.0f * (1.0f + right / (fwd * halfFovX));
float sy = 240.0f * (1.0f - up    / (fwd * halfFovY));

```

When porting to left-handed coordinate systems (Unity) or engines with right-positive basis vectors (`viewaxis[1]` pointing right instead of left), drop the negation on `right`. For markers behind the camera (`fwd <= 0`), mirror the projected direction vector outward before clamping so edge pips point cleanly toward the shortest turn direction rather than flipping across the center.

### Anti-Clutter Visual Hierarchy

* **Pip-by-Default:** On-screen markers render as a `3x3` color-coded core inside a `5x5` dark contrast backing. Opacity scales inversely with world distance from `0.55` (near) down to `0.22` (far).

* **Viewport Edge Clamping:** Off-screen and behind-camera markers clamp to the safe screen rectangle `[10, 630] x [10, 470]` as `3x3` edge pips at `0.22` alpha.

* **Single-Focus Hover Expansion:** Only the single marker closest to the screen center `(320, 240)` within a `24px` radius expands into a `9px` labeled pill formatted as `<Name> <dist>m`, preventing overlapping text walls in dense rooms.

## 4. Visual Animation Smoothing

**Modules:** `cg_sofia_anim_math.h`, `cg_sofia_anim.{h,c}`

**CVar:** `cg_sofiaSmoothAnim` (`1`)

Includes frame-rate-independent delta clamping (`SofiaAnim_ClampFrameDeltaSec`, `SofiaAnim_SafeBacklerp`), velocity/stance-scaled easing (`CG_SofiaCalcWeaponBacklerp`), eased ADS/reload/swap hand transitions (`CG_SofiaWeapTransitionTime`, `CG_SofiaShouldSmoothWeapSwitch`), and critically-damped muzzle blast punch (`CG_SofiaTriggerBlastPunch`, `CG_SofiaApplyBlastPunch`) in `cg_sofia_anim.{h,c}` / `cg_sofia_anim_math.h`.

### Purely Client-Side Determinism

Legacy MD3 and MDS character models author keyframes at low sample rates (often `10`–`20` FPS). Standard linear interpolation (`backlerp`) produces sharp velocity discontinuities ("kinks") whenever `lerpFrame` crosses a frame boundary. Sofia smooths `backlerp` strictly inside `cgame`, preserving exact server-side hitboxes, animation lengths, and weapon fire rates.

### Easing Curves (`SofiaAnim_SmoothBacklerp`)

Given normalized `backlerp` $b \in [0, 1]$:

* **Mode `0` (Vanilla Linear):**
  

  $$
  f(b) = b
  $$

* **Mode `1` (Hermite Smoothstep —** $C^1$ **continuous):**
  

  $$
  f(b) = b^2(3 - 2b)
  $$

* **Mode `>= 2` (Ken Perlin Smootherstep —** $C^2$ **continuous):**
  

  $$
  f(b) = b^3(b(6b - 15) + 10)
  $$

Both non-linear curves satisfy $f(0) = 0$, $f(1) = 1$, and $f'(0) = f'(1) = 0$, zeroing out angular velocity jumps at keyframe boundaries. Smootherstep additionally zeroes second-derivative acceleration ($f''(0) = f''(1) = 0$) for ultra-fluid high-refresh-rate (`144Hz+`) viewing.

### Pose Cross-Fade & Porting Checklist

* **Minimum Blend Floor (`CG_SofiaMinTransitionTime`):** Hooked in `CG_SetLerpFrameAnimationRate`, enforcing a `75ms` minimum cross-fade duration when switching between locomotion/idle animations. Animations flagged with `ANIMFL_FIRINGANIM` bypass this floor so recoil and muzzle kick remain instantaneous.

* **Required Call Sites for Porting:** Wrap `lf->backlerp` assignment in:

  1. `CG_RunLerpFrame` (`cg_players.c`)

  2. `CG_RunLerpFrameRate` (`cg_players.c`)

  3. Head/torso animation evaluation (`cg_players.c`)

  4. First-person weapon `CG_RunLerpFrame` (`cg_weapons.c`)

## 5. Subtick Aim & Off-Thread Discord RPC

**Modules:** `cl_sofia_subtick.{h,c}`, `cl_sofia_subtick_math.h`, `cl_sofia_discord.{h,c}`, `cl_sofia_discord_math.h`

**CVars:** `cl_subtickAim` (`0`), `cl_sofiaDiscordRPC` (`1`)

### Subtick Aim Input Path

In classic Quake 3 / RTCW networking, mouse deltas can suffer 1-frame smoothing lag via `m_filter`, and attack button presses wait until the next `cl_maxpackets` window to transmit.

* **Zero-Filter Mouse Read:** In `CL_MouseMove`, `cl_subtickAim` bypasses `m_filter` frame averaging so raw pointer deltas apply directly to view angles.

* **Rising-Edge Attack Flush:** In `CL_ReadyToSendPacket`, detecting a `0 -> 1` transition on `BUTTON_ATTACK` forces an immediate usercmd packet transmission instead of waiting for the next tick interval. Because flushing only fires on rising edges (not while holding fire), upstream bandwidth impact remains negligible.

### Off-Thread Discord IPC Architecture

Running Discord Rich Presence directly on the main render loop risks frame hitches whenever the local IPC socket blocks or Discord restarts. Sofia isolates all IPC I/O onto a persistent background `pthread`:

* **Cross-Mod Persistence:** Initialized in the native engine client (`client`), keeping the socket alive seamlessly across `fs_game` directory changes and map reloads.

* **Unix Domain Socket Discovery Order:**

  1. `$XDG_RUNTIME_DIR/discord-ipc-0` through `discord-ipc-9`

  2. Flatpak sandbox path (`$XDG_RUNTIME_DIR/app/com.discordapp.Discord/discord-ipc-0..9`)

  3. Fallback `/tmp/discord-ipc-0..9`

* **Telemetry Snapshot:** The main thread updates a lightweight, mutex-guarded state struct containing resolved level name (covering Base RTCW, PS2/Xbox *Cursed Sands*, ET SP, *The Dark Army*, and Survival waves), HP percentage, active weapon (formatted via the `bg_misc.c`-verified `g_sofiaWeaponNames[]` lookup table and `SofiaDiscord_FormatWeaponName()` into full historical WW2 designations), SP campaign player kill tracking, score, secrets found, and gold collected. The worker thread serializes JSON payloads and handles reconnection backoff asynchronously.

### Full-Arsenal WW2 Projectile Ballistics

**Modules:** `g_sofia_ballistics_math.h`, `g_sofia_ballistics.{h,c}`

* **Engine-Independent Arsenal Profiles:** `sofiaBallisticWeapon_t` and `SofiaBallistics_GetWeaponProfile()` cover the full RealRTCW arsenal (pistols, revolvers, SMGs, bolt/semi-auto rifles, suppressed subsonic carbines like the De Lisle & Snooper, assault rifles, M97/Auto-5/M30 shotguns, and MGs/Venom), with small-arms ballistics always enabled.
* **Aerodynamic Drag & Gravity:** `SofiaBallistics_Step()` applies exponential aerodynamic drag (`expf(-dragCoeff * dt)`) and semi-implicit midpoint gravity integration.
* **Battle-Zeroing & Damage Drop-Off:** Per-weapon sight elevation (`zeroDist` / `SofiaBallistics_CalcZeroOffsetZ()`) and velocity-based kinetic energy damage falloff (`SofiaBallistics_DamageScale()` with per-weapon `minDamageRatio` floor).
* **Subsonic & Shotgun Helpers:** `isSubsonic` / `G_SofiaBallistics_IsSubsonic()`, choke/spread scaling (`spreadScale`), `G_SofiaBallistics_GetPelletCount()`, and a `256`-round transient static pool (`SOFIA_MAX_BALLISTIC_ROUNDS`) with zero savegame/ABI struct changes.

## 6. Native Linux Steamshim & Portable Builds

**Files:** `steamshim_parent_linux.c`, `build.sh`

### Zero-SDK Dynamic Steamshim

Linking against the proprietary C++ Steamworks SDK introduces compiler ABI fragility and redistribution constraints. `steamshim_parent_linux.c` eliminates the build-time SDK dependency entirely:

* Loads `libsteam_api.so` at runtime via `dlopen()`.

* Resolves flat C-linkage symbols via `dlsym()`:

  * **Lifecycle:** `SteamAPI_Init`, `SteamAPI_RunCallbacks`

  * **Achievements & Stats:** `SteamAPI_ISteamUserStats_*`

  * **Rich Presence:** `SteamAPI_ISteamFriends_SetRichPresence`

* Fails gracefully into offline/standalone mode if Steam is absent or `libsteam_api.so` cannot be resolved.

### Portable Immutable-OS Build Pipeline (`build.sh`)

Designed to run reliably across immutable Linux distributions (SteamOS, Bazzite, Fedora Silverblue, NixOS) without host dependency drift:

```
# Representative production build flags
CFLAGS="-O3 -march=native -mtune=native -flto=auto"
LDFLAGS="-fuse-ld=mold -Wl,--whole-archive libmimalloc.a -Wl,--no-whole-archive"

# Bundle non-system shared libraries and rewrite ELF RUNPATH
patchelf --set-rpath '$ORIGIN/lib' ./realrtcw-sofia

```

* **Allocator Replacement:** Linking `libmimalloc.a` statically with `--whole-archive` overrides default glibc `malloc`/`free` across the binary for lower fragmentation and faster small-object allocations.

* **Fast Link-Time Optimization:** Combining `-flto=auto` with the `mold` linker delivers cross-module inlining without multi-minute link times.

* **Distribution Porting Caveat:** `-march=native -mtune=native` maximizes performance for local builds, but emits host-specific SIMD instructions (such as AVX-512) that will trigger `SIGILL` on older CPUs. When shipping public portable tarballs, replace `-march=native` with `-march=x86-64-v3` (AVX2 baseline) or `-march=x86-64-v2` for broad compatibility.

## 7. Standalone Unit Tests & Porting Verification

Because core algorithms live in header-only `*_sofia_*_math.h` files free of `q_shared.h` / VM traps, each subsystem compiles and executes natively in milliseconds:

```
# Strict compilation & execution
gcc -O2 -Wall -Wextra -Werror tests/test_sofia_stealth.c -o /tmp/test_sofia_stealth && /tmp/test_sofia_stealth
gcc -O2 -Wall -Wextra -Werror tests/test_sofia_ai.c      -o /tmp/test_sofia_ai      && /tmp/test_sofia_ai
gcc -O2 -Wall -Wextra -Werror tests/test_sofia_anim.c    -o /tmp/test_sofia_anim    && /tmp/test_sofia_anim

# Recommended sanitizer pass for porting & refactors (catches UB, NaN/float bugs, OOB reads)
gcc -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
    tests/test_sofia_stealth.c -o /tmp/test_sofia_stealth_san && /tmp/test_sofia_stealth_san

```

### Engine Port Verification Matrix

When porting Sofia Edition to another engine or source port, validate these boundary conditions before merging:

1. **Stealth:** Verify silenced gunfire does not trigger the `1.5s` muzzle-flash spike, wall-occluded shots scale by `0.55x`, and de-escalated guards retain the `1.5x` `wasAlerted` multiplier across save/load cycles.

2. **AI Tactics:** Confirm pinned guards (`suppression >= 0.75`) never fire even when line-of-sight is clear, killing a spotter inside `2000ms` cancels the squad radio broadcast, and campaign LKP search does not wake scripted guards beyond `700` units.

3. **Overlay:** Rotate `180` degrees away from an active objective to confirm the clamped edge pip tracks smoothly along the `[10, 630] x [10, 470]` perimeter without popping to the opposite edge.

4. **Animation:** Toggle `cg_sofiaSmoothAnim` between `0`, `1`, and `2` while recording weapon fire timing to verify `ANIMFL_FIRINGANIM` stays frame-accurate with zero added input delay.

5. **Client & Build:** Switch mods via `fs_game` while Discord is open to verify IPC socket continuity, and run `ldd ./realrtcw-sofia` on a clean container to confirm every non-glibc `.so` resolves from `$ORIGIN/lib`.



---

## Modular `code/sofia/` Layout & Recent Subsystems

All Sofia Edition modules are grouped under `code/sofia/{client,game,cgame,renderer}/` with standalone `*_math.h` headers tested under `tests/`:

- **OpenAL EFX Audio Suite (`code/sofia/client/snd_sofia_{occlusion,reverb,acoustics}*`)**:
  - Phase 1: 5-ray material-aware `AL_DIRECT_FILTER` low-pass occlusion + `ALC_SOFT_HRTF` (`s_sofiaOcclusion`, `s_sofiaOcclusionStrength`, `s_sofiaOcclusionDoors`, `s_sofiaHRTF`).
  - Phase 2: 14-ray dome-probed continuous `AL_EFFECT_EAXREVERB` + per-source `AL_AUXILIARY_SEND_FILTER` (`s_sofiaReverb`, `s_sofiaReverbStrength`).
  - Phase 3: Distance air absorption, doorway/corner diffraction, hash-driven pitch/gain micro-variation, `AL_SOFT_source_radius`, `ALC_SOFT_output_limiter`, and blast concussion ducking (`s_sofiaAirAbsorption`, `s_sofiaDiffraction`, `s_sofiaMicroVar`, `s_sofiaSourceRadius`, `s_sofiaLimiter`, `s_sofiaBlastDuck`).
- **Offscreen HDR/MSAA FBO Pipeline (`code/sofia/renderer/tr_sofia_fbo*`)**:
  - `GL_RGBA16F` (with `GL_RGBA8` fallback) + `GL_DEPTH24_STENCIL8` offscreen scene rendering with MSAA (`r_sofiaFbo`, `r_hdr`, `r_sofiaBloom`), blitted before 2D HUD/overlay passes.
- **Reflex-Style Low-Latency Pipeline (`code/sofia/client/cl_sofia_latency*` & `code/sofia/renderer/tr_sofia_sync*`)**:
  - `GL_ARB_sync` fence ring (`R_SofiaSync_WaitQueue`) + `CLOCK_MONOTONIC` JIT pre-input sleep (`cl_sofiaLowLatency`), VRR auto-cap (`cl_sofiaVrrAutoCap`), SP loopback zero-lag (`cl_sofiaSpZeroLag`), and pre-render camera late-latch (`cl_sofiaLateLatch`).

---

## 9. Dual-Renderer (`opengl2` / `rend2`), Hot-Path & Stealth Extensions

* **Renderer (`opengl1` restored, `rend2` retired):** `code/rend2/` and `code/renderercommon/` were removed after `sofia_perf.log` isolated 1.3 s / +1.14 GB stalls to `rend2`'s `render_endframe`. Upstream `code/renderer/` (`opengl1`, `cl_renderer "opengl1"`) is restored while a Vulkan renderer is planned next.
  * **Tone Mapping & Auto-Exposure:** PBR Neutral tone mapping (replacing ACES) with `r_autoExposure` defaulting off.
  * **Detail Culling & Contact AO:** Distance-scaled detail entity culling (`SofiaVBO_ShouldCullDetailEntity`) and per-surface Contact AO (`SofiaRend2_CalcContactAO`).
  * **Omnidirectional Dynamic Point-Light Shadows:** Real-time point-light shadows for the top 1–2 dlights with wall/sconce clearance and VRR-clamped flicker stabilization (`tests/test_sofia_dlight_shadow.c`).
  * **Surface & Atmosphere Polish:** Depth-faded soft particles, upgraded water (shorelines, ripples, Fresnel), weapon/metal Fresnel, and `r_wolffog` horizon/sun-inscattering.
* **Hot-path caching:** 5-ray occlusion (`250ms` TTL, `12u` move threshold, `g_occBmodelGen` door invalidation) and 14-ray reverb (`500ms` idle TTL, `16u` move threshold) eliminate redundant BSP traces; `g_sofiaAI` uses 4-tier staggering with immediate event-interrupt bypass; `cl_sofiaDiscordRPC` uses non-blocking `pthread_mutex_trylock`; `pk3cache.dat` v2 adds FNV-1a integrity verification.
* **Acoustics & AI Coupling + Sun-Ray Stealth:** `g_sofia_acoustic_path_math.h` evaluates clear/diffracted/occluded gunfire paths via `trap_Trace` so guards orient and flank toward doorway origins. `g_sofia_stealth.c` resolves map sun angles once at level init and casts 2 hoisted `CONTENTS_SOLID` sun-ray probes per tick so outdoor shadows match `rend2` CSM.
* **Background Worker Threads & Thread-Safety Boundaries:**
  - **Acoustics Worker (`snd_sofia_worker.{h,c}`):** Runs 5-ray occlusion and 14-ray reverb probes off-thread using read-only `CM_RayTraceReadOnly()` with worker-private `checkcount` arrays, paused/drained around `CM_ClearMap`/`CM_LoadMap` and separated from `com_affinityMask` via `pthread_setaffinity_np`.
  - **Texture Decode Pool (`tr_sofia_texpool.{h,c}`):** Decodes `TGA`/`JPG` buffers in parallel during `RE_LoadWorldMap` (64 MB cap); all `ri.FS_ReadFile`, `ri.Z_Malloc`, and `qgl*` calls stay on the main thread.
  - **Async Disk I/O (`sys_sofia_asyncio.{h,c}`):** Single-writer 32-slot FIFO queue for atomic writes, appends, and TGA screenshots, flushed synchronously on `Com_Error()` and `Com_Shutdown()`.
* **Linux Crash Stack-Trace Capture (`code/sys/sys_main.c`):** Under `#if defined(__linux__) && defined(__GLIBC__)`, `Sys_SigHandler()` includes `<execinfo.h>` and logs up to 64 frames via `backtrace()` / `backtrace_symbols()` to `CON_LogWrite()` and `stderr` before `Sys_ErrorDialog()` flushes `crashlog.txt`.
* **TODO (`rend2` MSAA):** `tr_fbo.c` currently forces `multisample = 0` so `rend2` stays on the single-sampled HDR FBO path; re-enable once `msaaResolveFbo` resolves cleanly with `r_hdr` / `r_postProcess`.

---

## 10. Next-Gen Tactical AI (Wave 1 & Wave 2)

Modular pure-C headers under `code/sofia/game/` wired into `g_sofia_ai.c` and `g_main.c` (`G_SofiaAI_Shutdown()`):

- **Utility-Based Decision Scorer (`ai_sofia_utility.h`):** Normalized `[0.0, 1.0]` scoring across weapon-range curves, inertia, safety gates, and anti-camping staleness breakers.
- **LKP Belief & Dynamic Scripting (`ai_sofia_belief.h`, `ai_sofia_director.h`):** Expanding/pruned LKP belief volume with 8-sector angular bitmask clearing, online playbook weight adaptation (`g_sofiaDynamicScripting`, `[0.5, 2.0]`), and a 1D AI Director (`g_sofiaDirector`, `BUILD_UP` / `PEAK` / `RELAX`).
- **Morale, Room Planner & Telemetry (`ai_sofia_morale.h`, `ai_sofia_planner.h`, `ai_sofia_telemetry.h`):** OCC-inspired squad morale (`STEADY` / `SHAKEN` / `BROKEN`, `g_sofiaMorale`), symbolic portal/doorway squad planner (`g_sofiaRoomPlanner`), audible squad callouts (`g_sofiaAiCallouts`), and opt-in JSONL combat telemetry (`g_sofiaAiTelemetry` -> `sofia_ai_telemetry.jsonl`).
- **Verification:** `tests/test_sofia_ai_tactics.c` and `tests/test_sofia_ai_wave2.c`.

---

## 11. Grounded Tactical Movement & Traversal Suite

Pure-C, engine-independent movement math in `code/sofia/bg_sofia_slide_math.h` and `code/sofia/bg_sofia_parkour_math.h`, wired into `bg_pmove.c`, `g_active.c`, `cg_view.c`, `cg_weapons.c`, and `cl_input.c` with **zero changes** to `playerState_t`, `gentity_t`, `cast_state_t`, `level_locals_t`, or `pmoveExt_t`.

- **Zero-ABI-Break State Storage:** Uses transient side-tables (`s_sofiaSlideState[MAX_CLIENTS]` and `s_sofiaParkourState[MAX_CLIENTS]`) in `bg_pmove.c` with `lastCmdTime` prediction-rollback and map/savegame reload reset safety. All traversal modes (`SLIDE`, `VAULT`, `MANTLE`, `LAND_ROLL`) are mutually exclusive.
- **Balanced Tactical Sprint-Slide (`pm_sofiaSlide`):**
  - Triggers when sprinting + pressing Crouch on ground (`>= 4000` stamina, `3500` upfront cost, `1.25s` cooldown).
  - Runs before `PM_Friction()` in `PM_WalkMove()` with capped initial impulse (`1.30x` sprint, `1.35x` flat cap), downhill/uphill slope modifiers (`1.45x` downhill cap), `18%` lateral carving, jump-cancel horizontal speed clamping, ADS blocking + hipfire spread penalty, damped camera roll/FOV kick, and `1.25x` `g_sofiaStealth` footstep noise.
- **Momentum-Driven Sprint Flow (`pm_sofiaParkour`, `pm_sofiaSprintFlow`):**
  - Smoothstep sprint ramp (`0.72s`), gentle turn preservation (`< 35°`), sharp-turn bleed (`> 70°`), 3-tier weapon-weight scaling (`Light` `1.0x`, `Medium` `0.90x`, `Heavy` `0.72x`), figure-8 stride camera bob, turn banking, FOV bloom, and spring-damped weapon tuck.
- **Hardened Vault & Ledge Mantle (`pm_sofiaVault`):**
  - 2-trace ledge detector + destination bbox clearance check: Quick Vault (`19–36u`, `0.28s`, `10%` stamina) and Ledge Mantle (`37–56u`, `0.48s`, `20%` stamina, firing & ADS blocked).
  - Strictly caps at `56u`, rejects `CONTENTS_PLAYERCLIP`, `SURF_SKY`, `SURF_NODRAW`, `normal.z < 0.70`, and Heavy weapons; enforces `0.60s` cooldown and one-vault-per-air-arc; supports Cancel-to-Drop during `progress < 0.5f`.
- **Timed Landing Cushion (`pm_sofiaLandRoll`) & 180° Quick-Turn (`cg_sofiaQuickTurn`):**
  - `250ms` pre-land crouch buffer reduces non-lethal fall damage by `45%` (lethal falls untouched) with `0.35s` ADS recovery.
  - `sofia_quickturn` executes an ease-in-out `180°` yaw pivot over `0.18s` (`0.5s` cooldown, mouse-flick cancel).
- **Verification:** `tests/test_sofia_slide.c` and `tests/test_sofia_parkour.c`.


---

## 12. Small-Arms Ballistics & Hardcore AI Presets

* **Always-On Small-Arms Ballistics (`code/sofia/game/g_sofia_ballistics{,_math}.{h,c}`):**
  * Replaces pure instant hitscan for small arms with projectile-stepped ballistic rounds using per-weapon profiles (zero distance, velocity, drag, drop, spread scale, and pellet count).
  * `SofiaBallistics_ApplyPelletSpread()` applies bounded angular spread (`[0.0, 0.35]` rad) with NaN/inf guards.
* **Hardcore AI Preset (`g_sofiaAiHardcore`, default `4`):**
  * Scales AI tactical sharpness and reaction tuning cleanly via CVar without hard-coding per-map overrides.
  * Paired with updated `r_pshadowDist` (`512`) and copy-paste CVar reference blocks in `docs/SOFIA_CVARS.md`.

---

## 13. Survival Wave Spawning & Squad Cohesion Fixes

* **Survival Wave Stall Guards (`code/game/ai_cast_survival.c`, documented in `docs/SURVIVAL_SPAWN_FIXES.md`):**
  * `AICast_TickSurvivalWave()` verifies that at least one `AICHAR_LOPER_SPECIAL` entity exists before activating `specialWaveActive`, falling back to a normal wave with a warning instead of stalling.
  * `AIChar_AIScript_AlertEntity_Survival()` enforces `svParams.spawnedThisWave >= svParams.killCountRequirement` for non-friendly AI so triggered spawns match `AICast_SurvivalRespawn()`.
  * `AICast_CheckSurvivalProgression()` uses `>=` instead of `==` so wave completion cannot be skipped on overshoot.
* **Squad Separation Steering (`code/sofia/game/g_sofia_ai.c`):**
  * `G_SofiaAI_ApplyMoveInput()` pushes apart living same-team AI within `56` units XY (`±48` units Z) with a deterministic opposite-side breakaway on exact overlap (`distSq < 1.0f`). Urgent dodges and backpedals still take priority.
* **Same-Team AI Anti-Friendly-Fire (`code/game/g_combat.c`):**
  * `G_Damage()` blocks damage when `targ != attacker` and both are AI characters on the same `aiTeam`, complementing the `G_SofiaAI_HasFriendlyInLineOfFire()` hold-fire trace.
* **Near-Miss Stealth Alert (`code/sofia/game/g_sofia_ai.c`):**
  * `G_SofiaAI_OnBulletTrace()` promotes relaxed/query guards (`cs->aiState < AISTATE_ALERT`) to `AISTATE_ALERT` facing `closest` when a bullet passes within `96` units with clear solid-wall LOS, without revealing the shooter's exact position.
* **Verification:** `tests/test_sofia_survival_and_squad.c` (bringing standalone Sofia unit tests to 23 suites under `tests/test_sofia_*.c`).

---

- **Retiring `rend2` for `opengl1` + Future Vulkan:** `sofia_perf.log` caught 1.3 s / +1.14 GB stalls inside `rend2`'s `render_endframe`; restoring upstream `code/renderer/` (`opengl1`) keeps the engine clean and stable ahead of a dedicated Vulkan backend.
- **Profiler & PGO Hygiene:** Keep the always-on profiler (`com_sofia_profiler`) pure-math/header-tested (`com_sofia_profiler_math.h`) with a thin engine shim (`com_sofia_profiler.c`). Pass `+set sofia_profiler 0` during PGO training runs so `clock_gettime`, `getrusage`, and `sofia_perf.log` flushes do not skew branch/hot-path profile counters.

1. **Zero-ABI-Break Side Tables Save You:** Putting movement and AI state in static side-tables (`s_sofiaSlideState[MAX_CLIENTS]`, `g_sofiaAIState[MAX_GENTITIES]`) keeps `playerState_t`, `gentity_t`, `cast_state_t`, and savegame layouts completely untouched — making upstream merges and save compatibility painless.
2. **Thread-Safety Needs Hard Boundaries:** Background workers (acoustics, texture decode pool, async disk I/O) must never touch main-thread engine state (`ri.FS_ReadFile`, `ri.Z_Malloc`, `qgl*`, or shared `checkcount` arrays). Drain/pause workers around map transitions (`CM_ClearMap` / `CM_LoadMap`) and flush async disk queues on `Com_Error()` / `Com_Shutdown()`.
3. **Cache Hot-Path Traces & Gate Early:** 5-ray occlusion and 14-ray reverb probes are cheap only when TTL-cached with move thresholds and door-generation invalidation. Similarly, early-return guards (`!g_sofiaAI.integer`, `SofiaAI_IsNonTactical()`, `distSq >= sepRadiusSq`) keep per-frame overhead negligible.
4. **Watch the `rend2` MSAA / HDR Interaction:** Forcing single-sampled HDR FBO (`multisample = 0` in `tr_fbo.c`) avoids black-world / MSAA resolve bugs until `msaaResolveFbo` resolves cleanly with `r_hdr` / `r_postProcess`.
5. **Defensive Guards Beat Subtle Edge Cases:** Exact `==` comparisons (`waveKillCount == killCountRequirement`), unguarded special waves on maps missing entities, and un-checked triggered spawn caps are all quiet state-machine deadlocks that only show up late in a run (e.g., wave 10+).
6. **Always Verify `Makefile` Include Paths & Pattern Rules:** When adding files under `code/sofia/{game,cgame}/`, use `override CFLAGS` on pattern-specific rules so game/cgame compilation units consistently find headers without leaking trailing `-I` flags.

---

## 15. Coding Style & Modular Refactoring Guide

### Core Pattern: Pure Math Header + Thin Engine Shim
Every new subsystem follows a two-layer split:

1. **Pure-C, engine-independent math/logic header:** `code/sofia/<layer>/<name>_math.h`
   * Zero engine globals, zero `trap_*` / `qgl*` / `ri.*` calls.
   * Uses `static inline` functions taking explicit inputs and returning structs/values.
   * Clamps ranges and guards against `NULL`, `NaN`, and `inf` at boundaries.
   * Directly compilable and unit-testable under `tests/test_<name>.c` with plain `cc` — no game engine launch required.
2. **Thin engine glue:** `code/sofia/<layer>/<name>.{h,c}`
   * Owns CVars, static side-tables, caching TTLs, entity iteration, and engine calls (`trap_Trace`, `G_Damage`, etc.).
   * Exposes a minimal public API called from 1–2 line hooks in upstream files.

### Naming & Conventions
* **Prefixing:** Exported functions use `G_Sofia*` (game), `CG_Sofia*` (cgame), `CL_Sofia*` (client), `R_Sofia*` (renderer), `S_Sofia*` (sound), `Sys_Sofia*` (platform). Pure math helpers use `Sofia<System>_*`.
* **CVars:** Lower-camelCase with subsystem prefix (`g_sofia*`, `pm_sofia*`, `cg_sofia*`, `cl_sofia*`, `r_sofia*`, `s_sofia*`). Every new CVar gets documented in `docs/SOFIA_CVARS.md`.
* **Minimal Upstream Diffs:** Keep edits to vanilla RTCW files as small, surgical hook calls, and record every touched upstream file in `docs/UPSTREAM_MERGE_TOUCHPOINTS.md`.
* **Map/Reload Safety:** Reset transient side-tables cleanly on map load, savegame restore, and shutdown (`G_SofiaAI_Shutdown()`).
* **No Silent Stalls:** Prefer safe fallbacks + concise `Com_Printf` warnings over leaving gameplay or rendering stuck when optional assets/entities are missing.

### Checklist for Refactoring a New Feature into `code/sofia/`
1. Extract pure calculations and state transitions into `*_math.h`.
2. Write a standalone unit test in `tests/test_<feature>.c` covering nominal cases and edge/boundary inputs.
3. Put CVar registration, side-table storage, and engine hooks into `<feature>.{h,c}`.
4. Wire 1–2 line calls in the upstream file(s) and log them in `docs/UPSTREAM_MERGE_TOUCHPOINTS.md`.
5. Update `Makefile` pattern rules (if adding a new source file) and document new CVars in `docs/SOFIA_CVARS.md`.

### C Idioms & Copy-Paste Module Template

* **Pure `static inline` headers:** Keep `*_math.h` free of engine headers and globals; guard `NULL`, `!isfinite()`, and min/max bounds at function entry.
* **Single-precision math:** Use `f` suffixes (`0.0f`, `1.0f`) and `sqrtf`/`fabsf`/`cosf`/`sinf` instead of `double` promotion.
* **Zero-heap side-tables:** Store per-entity state in fixed `static` arrays (`state[MAX_ENTITIES]`) cleared with `memset` on map load/reset.
* **C89/C99 + C++ friendly:** Declare locals at block top, brace all `if`/`for` bodies, and wrap public `.h` shims in `#ifdef __cplusplus extern "C" { #endif` when targeting C++ engines.
* **1-to-1 `<assert.h>` tests:** Every `*_math.h` pairs with a standalone `tests/test_sofia_<feature>.c` compiled directly with `cc -Wall -Wextra -O2 test.c -lm`.

```c
/* 1) sofia_feature_math.h — pure, engine-independent math */
#ifndef SOFIA_FEATURE_MATH_H
#define SOFIA_FEATURE_MATH_H
#include <math.h>

static inline float SofiaFeature_Step( float val, float dt ) {
	if ( !isfinite( val ) || !isfinite( dt ) || dt <= 0.0f ) {
		return 0.0f;
	}
	if ( dt > 0.1f ) {
		dt = 0.1f;
	}
	val -= dt * 0.5f;
	return ( val < 0.0f ) ? 0.0f : val;
}
#endif
```

```c
/* 2) engine_sofia_feature.c — thin engine shim + static side-table */
#include "sofia_feature_math.h"
#include <string.h>

static float s_featureState[1024];

void Feature_Reset( void ) {
	memset( s_featureState, 0, sizeof( s_featureState ) );
}

void Feature_Tick( int entId, float dt ) {
	if ( entId < 0 || entId >= 1024 ) {
		return;
	}
	s_featureState[entId] = SofiaFeature_Step( s_featureState[entId], dt );
}
```

```c
/* 3) tests/test_sofia_feature.c — standalone unit test */
#include <assert.h>
#include <stdio.h>
#include "../code/sofia/game/sofia_feature_math.h"

int main( void ) {
	assert( SofiaFeature_Step( 1.0f, 0.5f ) == 0.95f ); /* dt clamped to 0.1f */
	assert( SofiaFeature_Step( NAN, 0.1f ) == 0.0f );
	printf( "PASS: test_sofia_feature\n" );
	return 0;
}
```

---

## 16. Cross-Project Porting Blueprint

This section is a reusable blueprint for porting Sofia Edition subsystems into other engines (other `idTech3` / `ioquake3` / `Quake3e` forks, or custom C/C++ engines).

### Portability Matrix

| Subsystem | Coupling Tier | Pure-C Core (Copy Directly) | Engine Primitives Needed |
| :--- | :--- | :--- | :--- |
| **Ballistics** | Drop-in + Thin Shim | `code/sofia/game/g_sofia_ballistics_math.h` | Weapon fire hook, per-tick update (`dt`), segment ray-trace + damage callback, gravity value |
| **Tactical Movement (Slide / Parkour / Vault / Land-Roll)** | Drop-in + Thin Shim | `code/sofia/bg_sofia_slide_math.h`, `code/sofia/bg_sofia_parkour_math.h` | Player move tick (`pmove`), stamina/crouch/sprint flags, 2-trace ledge probe + bbox clearance check |
| **Tactical AI (Suppression, Utility, Belief, Director, Morale, Room Planner, Separation)** | Thin Shim | `code/sofia/game/g_sofia_ai_math.h`, `ai_sofia_{utility,belief,director,morale,planner,telemetry}.h` | Entity loop, `trap_Trace` LOS, `G_Damage` hook, AI movement input hook (`dir`/`speed`), team ID |
| **Stealth & Acoustic Pathing** | Thin Shim | `code/sofia/game/g_sofia_stealth_math.h`, `g_sofia_acoustic_path_math.h` | Ray trace (`CONTENTS_SOLID`), light-at-point sampler (optional), sun direction, footstep/weapon events |
| **OpenAL Soft Acoustics (Occlusion, Reverb, Worker)** | Medium (Audio + Collision) | `code/sofia/client/snd_sofia_{occlusion,reverb,acoustics}_math.h` | OpenAL Soft EFX (`AL_DIRECT_FILTER`, `AL_EFFECT_EAXREVERB`), read-only collision ray trace, map-load pause barrier |
| **Low-Latency & Frame Pacing** | Medium (Platform + GPU) | `code/sofia/client/cl_sofia_latency_math.h`, `cl_sofia_subtick_math.h` | `CLOCK_MONOTONIC` + `nanosleep`, `GL_ARB_sync` (or Vulkan/DX12 fence), mouse input coalescing |
| **Renderer (`rend2` Shadows, Contact AO, Detail Culling, FBO, TexPool)** | Engine-Specific | `code/sofia/renderer/tr_sofia_*_math.h` | Renderer scene graph, lightgrid/shadowmap pipeline, main-thread GL upload boundary |

### Minimal Engine Adapter Contract

To port the gameplay/AI/movement stack into a different engine, implement a small adapter exposing:

1. **Collision Ray Trace:** `trace_hit(start, end, ignore_ent, mask)` returning fraction, hit position, surface normal, surface flags, and hit entity ID.
2. **BBox Clearance Check:** `trace_box(start, end, mins, maxs, ignore_ent, mask)` for vault/mantle destination clearance and spawn overlap checks.
3. **Entity Iterator:** Living actor list with `origin`, `velocity`, `viewangles`, `team`, `health`, and `weapon`.
4. **Fixed/Bounded `dt` Tick:** Server/simulation timestamp (`level.time` in ms or `dt` in seconds clamped to `<= 0.1s` to prevent tunneling on hitches).
5. **Lifecycle Reset Hooks:** `OnMapLoad()`, `OnSaveRestore()`, and `OnShutdown()` to zero static side-tables and drain background workers.
6. **CVar / Config Bridge:** Simple float/int knobs so tuning stays data-driven without recompiles.

### Recommended Porting Order (Lowest Risk First)

1. **Copy `*_math.h` + `tests/test_sofia_*.c` first:** Compile and run all standalone C unit tests in the target repo before touching any engine code.
2. **Port Ballistics (`g_sofia_ballistics*`):** Only needs a fire hook and a tick hook. Immediately upgrades both player and AI gunplay (with automatic battle-zeroing via `SofiaBallistics_CalcZeroOffsetZ()`).
3. **Port Tactical Movement (`bg_sofia_slide_math.h`, `bg_sofia_parkour_math.h`):** Wire into player movement using zero-ABI-break static side-tables so savegames and network/entity structs remain untouched.
4. **Port Stealth + Tactical AI (`g_sofia_stealth*`, `g_sofia_ai*`):** Start with suppression/near-miss alerts + squad separation + friendly-fire damage guard, then layer in Utility/Belief/Director/Morale headers incrementally.
5. **Port Acoustics & Low-Latency Pipeline:** Add OpenAL EFX occlusion/reverb (with TTL caching and read-only worker trace) and `CLOCK_MONOTONIC` frame pacing / fence ring last, since these touch platform and audio/GPU threads.

### Cross-Engine Porting Pitfalls to Watch

* **Unit Scale:** All distances and speeds in Sofia math headers are in **Quake units** (`~32u ≈ 1 meter`, player height `56u`, vault cap `56u`, separation radius `56u`, near-miss radius `96u`, gravity `800 u/s²`). When porting to a meter-scale engine, either scale constants by `1/32` or wrap a single `SOFIA_UNIT_SCALE` factor at the adapter boundary.
* **Tick Rate & Prediction Rollback:** Movement side-tables (`s_sofiaSlideState`, `s_sofiaParkourState`) track `lastCmdTime` so client-side prediction rollbacks don't double-apply cooldowns or stamina costs. Preserve this check in any predicted client/server engine.
* **Worker Thread Ownership:** Never let background workers call engine allocators, VFS readers, or GPU APIs. Pass raw buffers in, get decoded/traced results out, and drain workers synchronously on map change and fatal errors.
* **AI + Ballistics Interaction:** Battle-zeroing handles normal engagement distances automatically, so AI don't need complex drop-prediction code at standard ranges; if porting to a large-map open-world game, add target-velocity lead and beyond-zero holdover in the AI aim shim.
