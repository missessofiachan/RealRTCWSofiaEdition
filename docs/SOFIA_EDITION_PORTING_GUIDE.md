# Sofia Edition — Complete Feature & Porting Guide

All Sofia Edition features are isolated into standalone `*_sofia_*.{h,c}` modules with 1-line hooks in upstream files so rebasing/merging upstream changes stays conflict-free.

---

## 1. Stealth (`g_sofia_stealth_math.h`, `g_sofia_stealth.{h,c}`, `cg_sofia_stealth.{h,c}`)
*CVars: `g_sofiaStealth` (`1`), `cg_sofiaStealthHud` (`0`)*

- **Gradual Suspicion (`0.0 → 1.0`)**: `G_SofiaStealth_FilterSight()` intercepts `AICast_CheckVisibility` (`ai_cast_sight.c`) and fills a per-guard suspicion meter based on distance and player visibility. Guards only enter full combat when suspicion hits `1.0`.
- **Visibility & Muzzle-Flash**: Player visibility (`0.12–1.0`) scales with **crouch** (`0.55x`) and **movement speed**. Firing an unsuppressed weapon (`G_SofiaStealth_OnPlayerFire()` in `g_weapon.c`) spikes visibility to `1.0` for `1.5s` (decaying linearly); silenced weapons (`WP_SILENCER`, `WP_STEN`, `WP_SNOOPERSCOPE`, `WP_KNIFE`) do not spike it. *(TODO: Shootable lights.)*
- **Surface-Aware Noise & Unsuppressed Gunfire Investigation**: `G_SofiaStealth_ScaleAudibleRange()` scales `AICast_AudibleEvent` (`ai_cast_fight.c`) radius by surface (`SURF_METAL` `1.3x`, `SURF_WOOD` `1.1x`, `SURF_GRASS`/`CARPET` `0.6x`) and crouch (`0.35x`). `G_SofiaStealth_OnGunfire()` (`500ms` throttle per shooter) lets both friendlies and hostiles investigate unsuppressed shots (`180` silenced, `900` standard, `1400` heavy, `0.55x` through walls; close unobstructed shots `< 250` units instant-alert & snap-turn, mid/far cap at `0.85`).
- **Stealth Re-Entry & High-Alert Memory**: When LOS is broken, suspicion decays (`-0.04/s`). After `30s` out of sight with suspicion near `0`, `AICast_SofiaDeescalate()` drops `cs->aiState` from `AISTATE_COMBAT` back to `AISTATE_ALERT` (`enemyNum = -1`), while `wasAlerted` keeps future re-detection `1.5x` faster.
- **Directional Detection Arc**: Every `100ms`, guards with `suspicion > 0.05` send relative yaw + suspicion (`sofia_stealth`) to `cgame`, drawing subtle amber→red ticks in a `28px` ring around the crosshair.

### Porting Notes (Other Source Ports)
| Concept | id Tech 3 (RealRTCW) | Source Engine | Unity / Unreal |
| :--- | :--- | :--- | :--- |
| Light sampling | `trap_R_LightForPoint` | `engine->GetLightForPoint` | Lightmap / Probe sample |
| Noise event | `AICast_AudibleEvent` | `CSoundEnt::InsertSound` | `AISense_Hearing` |
| Sight / LOS | `AICast_SightUpdate` | `CAI_BaseNPC::FInViewCone` | `AISense_Sight` |

---

## 2. Combat Intelligence AI (`g_sofia_ai_math.h`, `g_sofia_ai.{h,c}`)
*CVar: `g_sofiaAI` (`1`)*

- **Suppression & Pinning**: Every player shot traces its segment against enemy AIs (`G_SofiaAI_OnBulletTrace` in `g_weapon.c`); near-misses within `96` units add `0.12–0.35` suppression. Suppression widens AI spread up to `2.5x`, causes lateral jinking at `0.35–0.75`, and at `>= 0.75` **pins** the guard (forcing `PMF_DUCKED` crouch and holding fire in `Bullet_Fire`).
- **2s Radio Alert Delay**: `G_SofiaAI_QueueRadioAlert()` starts a `2000ms` timer on full detection; killing the spotter before 2s prevents alerting nearby squads.
- **Friendly-Fire Hold & Snap Retaliation**: `G_SofiaAI_HasFriendlyInLineOfFire()` holds fire if an ally is in the shot trace; `G_SofiaAI_OnDamaged()` (`G_Damage` in `g_combat.c`) snap-turns hit guards toward the attacker.
- **Grenade & Melee Dodge + Reload Cover**: Guards within `220` units of live grenades/dynamite dive away (`240` u/s); guards within `140` units of a knife rush backpedal (`180` u/s); guards with `0` rounds in clip fall back toward cover.
- **Dynamic Squad Slots, Bounding & Flushing Grenades**:
  - **Dynamic Squad Slots** (`SofiaAI_InitSquadSlots`): Counts active unpinned AIs within `1200` units and scales turn-taking budgets (`maxAdvance = 2` if squad `>= 4` else `1`, `maxFlank = 2` if squad `>= 5` else `1`, `maxGrenade = 1`) so guards never conga-line.
  - **Cover-to-Cover Bounding**: Alternates `2.5s` advance windows (`90` u/s) while non-bounding squadmates hold and suppress.
  - **Tactical Flushing Grenades**: Tracks player camping (`>= 4000ms` within `128` units); a guard `250–900` units away with grenades in inventory (`ammoclip > 0`) and clear overhead arc lobs a `fire_grenade` on a `12s` squad cooldown.
  - **Door Sense & Adaptive Playstyle**: Tracks `func_door` / `func_door_rotating` state transitions (`384`-unit sound event); `RUSHER` tightens AI counter-fire (`0.85x`), `SNIPER` boosts flanking speed (`105` u/s).
  - **Coordinated LKP Pack Search** (`g_sofiaSurvivalHunt` / `g_sofiaAI`): Guards share a decaying `25s` LKP and fan out with rotating search offsets (`SofiaAI_SurvivalSearchOffset`) every `4s`. In normal campaign, scoped to guards within `700` units of LKP so unalerted scripted guards stay intact.

---

## 3. AAA World-Space Overlay (`g_sofia_overlay.{h,c}`, `cg_sofia_overlay.{h,c}`)
*CVars: `cg_sofiaTreasureOverlay` (`0`), `cg_sofiaSecretOverlay` (`0`), `cg_sofiaNavOverlay` (`0`)*

- **Entity Scanner** (`G_SendSofiaMarkers`, every `500ms`):
  - **Treasures (`T`)**: `IT_TREASURE` items with `!(ent->s.eFlags & EF_NODRAW)`.
  - **Secrets (`S`)**: `foundsecret` script events (`curEvent->params` / `ent->scriptName`), traced 1-hop through `target_script_trigger` → `trigger_once` / `func_*` brushes.
  - **Entry (`N`) / Exit (`E`)**: `info_player_start` and `trigger_changelevel` / `target_changelevel` / `changelevel` script triggers.
  - **Named Objectives (`O`)**: `trigger_objective_info` (`ent->message`), or active `IT_KEY` / `IT_CLIPBOARD` items (`!(ent->s.eFlags & EF_NODRAW) && !(ent->r.svFlags & SVF_NOCLIENT) && ent->r.contents != 0`, `ent->item->pickup_name`, vanishing when picked up/read).
- **Client Projection & Subtle UX**:
  ```c
  delta = origin - vieworg;
  fwd   = dot(delta, viewaxis[0]);
  right = -dot(delta, viewaxis[1]);
  up    = dot(delta, viewaxis[2]);
  sx    = 320.0f * (1.0f + right / (fwd * tan(fov_x * 0.5f)));
  sy    = 240.0f * (1.0f - up    / (fwd * tan(fov_y * 0.5f)));
  ```
  - **Pip-by-default**: `3×3` colored dot inside a `5×5` dark backing (`0.55` → `0.22` alpha by distance); off-screen/behind-camera markers clamp to `[10, 630] × [10, 470]` as `3×3` edge pips (`0.22` alpha).
  - **Single-focus hover**: Only the single marker closest to `(320, 240)` within `24px` expands its `9px` label pill (`<Name> <dist>m`).

---

## 4. Visual Animation Smoothing (`cg_sofia_anim_math.h`, `cg_sofia_anim.{h,c}`)
*CVar: `cg_sofiaSmoothAnim` (`1`)*

Purely client-side visual interpolation in `cgame` with **zero** impact on server hitboxes, fire rates, or combat timers:
- **Smoothstep / Smootherstep `backlerp` Easing** (`SofiaAnim_SmoothBacklerp`): Replaces linear `backlerp` between low-FPS MD3/MDS keyframes with Hermite smoothstep (`mode == 1`: `b*b*(3 - 2*b)`) or Ken Perlin smootherstep (`mode >= 2`), eliminating velocity kinks on characters and first-person viewmodels.
- **Pose Cross-Fade** (`CG_SofiaMinTransitionTime`): Enforces a minimum `75ms` transition blend on non-firing pose switches in `CG_SetLerpFrameAnimationRate` while leaving `ANIMFL_FIRINGANIM` snappy.
- **Porting**: Wrap `lf->backlerp` in `CG_RunLerpFrame`, `CG_RunLerpFrameRate`, head animation (`cg_players.c`), and weapon `CG_RunLerpFrame` (`cg_weapons.c`).

---

## 5. Subtick Aim & Off-Thread Discord RPC (`cl_sofia_subtick.{h,c}`, `cl_sofia_discord.{h,c}`)
*CVars: `cl_subtickAim` (`0`), `cl_sofiaDiscordRPC` (`1`)*

- **Subtick Aim**: Bypasses `m_filter` smoothing in `CL_MouseMove` and flushes `BUTTON_ATTACK` rising-edge packets immediately in `CL_ReadyToSendPacket`.
- **Discord RPC**: Dedicated background `pthread` over Unix IPC socket (`$XDG_RUNTIME_DIR/discord-ipc-0..9`, Flatpak Discord, `/tmp`), persisting across `fs_game` mod switches. Displays level name (Base, PS2/Xbox Cursed Sands, ET SP, The Dark Army, Survival wave), HP%, weapon, kills, score, secrets, and gold.

---

## 6. Native Linux Steamshim & Portable Builds (`steamshim_parent_linux.c`, `build.sh`)

- **Zero-SDK Steamshim**: `dlopen("libsteam_api.so")` + flat C API (`SteamAPI_Init`, `SteamAPI_RunCallbacks`, `SteamAPI_ISteamUserStats_*`, `SteamAPI_ISteamFriends_SetRichPresence`).
- **Portable Immutable-OS Binary**: `-fuse-ld=mold -O3 -march=native -mtune=native -flto=auto`, static `libmimalloc.a` (`--whole-archive`), non-system `.so`s bundled in `./lib/`, and `patchelf --set-rpath '$ORIGIN/lib'`.

---

## 7. Standalone Unit Tests

```bash
gcc -O2 -Wall -Wextra -Werror tests/test_sofia_stealth.c -o /tmp/test_sofia_stealth && /tmp/test_sofia_stealth
gcc -O2 -Wall -Wextra -Werror tests/test_sofia_ai.c -o /tmp/test_sofia_ai && /tmp/test_sofia_ai
gcc -O2 -Wall -Wextra -Werror tests/test_sofia_anim.c -o /tmp/test_sofia_anim && /tmp/test_sofia_anim
```
