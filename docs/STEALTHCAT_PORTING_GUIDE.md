# StealthCat Audit & Porting Guide (RealRTCW & Other Source Ports)

Audit of `/home/sofia/Desktop/cat/stealthcat/` (GMod Stealth + Combat Intelligence AI) identifying the highest-value mechanics for upgrading stealth in **RealRTCW** and other source ports.

---

## Tier 1 — Highest Impact (Port These First)

### 1. Gradual Suspicion & Directional Detection Arc
- **StealthCat source**: `lua/stealth/sv_perception.lua`, `cl_perception.lua`, `sh_perception.lua`
- **Problem in vanilla**: AI snaps from idle to full combat the instant LOS succeeds.
- **How to port**:
  - Maintain a `suspicion[MAX_CLIENTS]` float (`0.0` → `1.0`) per AI entity.
  - Fill rate scales with `visibility * (1.0f - dist / maxSightDist)`; decays when LOS is broken.
  - Transition states: `0.0–0.35` Idle → `0.35–0.85` Investigating (look/walk toward last seen pos) → `1.0` Alerted.
  - **RealRTCW hook**: `AICast_SightUpdate` (`code/game/ai_cast_sight.c`) + compact `sofia_stealth` server command to draw a subtle directional detection arc in `cgame`.

### 2. Light & Shadow Visibility
- **StealthCat source**: `lua/stealth/sv_sight.lua`, `combat_intelligence_ai/server/perception/sv_darkness.lua`, `cl_light.lua`
- **How to port**:
  - Compute player visibility multiplier `vis = lightLevel * stanceMult * speedMult`:
    - **Light**: Sample BSP lightgrid (`trap_R_LightForPoint` in id Tech 3, `GetLightColor` in Source) normalized to `[0.15, 1.0]`.
    - **Stance**: Standing `1.0`, Crouched `0.55`, Prone `0.30`.
  - Multiply AI sight range and suspicion fill rate by `vis`.

### 3. Surface-Aware Acoustic Noise & Wall Attenuation
- **StealthCat source**: `lua/stealth/sv_noise.lua`, `combat_intelligence_ai/server/perception/sv_sound.lua`
- **How to port**:
  - Scale footstep/action noise radius by surface type (`SURF_METAL` `1.3x`, `SURF_WOOD` `1.1x`, `SURF_GRASS`/`CARPET` `0.6x`) and movement speed (crouch-walk = silent).
  - If a wall trace between sound origin and AI hits solid geometry, attenuate effective radius by `0.45x`.
  - **RealRTCW hook**: `AICast_AudibleEvent` (`code/game/ai_cast_events.c`).

### 4. Last-Known Position (LKP) & Stealth Re-Entry
- **StealthCat source**: `combat_intelligence_ai/server/perception/sv_memory.lua`, `sv_search.lua`
- **How to port**:
  - Store `lastKnownPos` + `lastSeenTime` when LOS is lost; AI moves to `lastKnownPos` and searches for `8–12s` instead of tracking the player through walls.
  - If unspotted during search, decay back to patrol/idle.

---

## Tier 2 — Nice-to-Have Additions

- **Distraction / Knock** (`cl_knock.lua`): Bindable command (`+knock` / `sofia_knock`) that traces 64 units forward and emits a small-radius `AICast_AudibleEvent` to lure nearby guards.
- **Muzzle-Flash / Flashlight Reveal** (`sv_weaponlight.lua`): Firing an unsuppressed weapon or enabling flashlight spikes `vis` to `1.0` for `1.5s`.
- **TODO — Shootable Lights** (`cl_lamps.lua`): Track destroyed light entities to darken nearby shadow cover.

---

## Modular Integration Pattern

Keep upstream merges clean by isolating all code into:
- `code/game/g_sofia_stealth.{h,c}` (suspicion, light/noise scaling, LKP decay)
- `code/cgame/cg_sofia_stealth.{h,c}` (subtle light-gem + directional suspicion arc)
- 1-line hooks in `ai_cast_sight.c`, `ai_cast_events.c`, and `cg_draw.c`, gated behind `g_sofiaStealth` (`0`/`1`) and `cg_sofiaStealthHud` (`0`/`1`).

| Concept | id Tech 3 (RealRTCW) | Source Engine | Unity / Unreal |
| :--- | :--- | :--- | :--- |
| Light sampling | `trap_R_LightForPoint` | `engine->GetLightForPoint` | Lightmap / Probe sample |
| Noise event | `AICast_AudibleEvent` | `CSoundEnt::InsertSound` | `AISense_Hearing` |
| Sight / LOS | `AICast_SightUpdate` | `CAI_BaseNPC::FInViewCone` | `AISense_Sight` |
