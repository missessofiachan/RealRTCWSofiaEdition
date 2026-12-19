# Survival Wave Spawning Fixes

## Problem
On some maps, survival mode could stop spawning enemies around wave 10+.

## Root Causes & Fixes (`code/game/ai_cast_survival.c`)

1. **Special wave without `AICHAR_LOPER_SPECIAL` entities**
   - **Cause:** Once `wave >= svParams.specialWaveMinStart`, `AICast_TickSurvivalWave()` could set `svParams.specialWaveActive = qtrue`. While active, both `AIChar_AIScript_AlertEntity_Survival()` and `AICast_SurvivalRespawn()` block all non-friendly AI except `AICHAR_LOPER_SPECIAL`. On maps lacking `AICHAR_LOPER_SPECIAL` entities, nothing could spawn.
   - **Fix:** `AICast_TickSurvivalWave()` now scans `g_entities` for an active `AICHAR_LOPER_SPECIAL` entity before enabling a special wave. If none exist, it logs a warning and falls back to a normal wave (updating `killCountRequirement` and calling `AICast_UpdateMaxActiveAI()`).

2. **Triggered spawns bypassing wave spawn cap**
   - **Cause:** `AICast_SurvivalRespawn()` stops respawning once `svParams.spawnedThisWave >= svParams.killCountRequirement`, but `AIChar_AIScript_AlertEntity_Survival()` incremented `svParams.spawnedThisWave` without checking that limit.
   - **Fix:** Added `(ent->aiTeam != 1 && svParams.spawnedThisWave >= svParams.killCountRequirement)` to the guard in `AIChar_AIScript_AlertEntity_Survival()` so triggered spawns respect the same cap as respawns.

3. **Exact equality check on wave completion**
   - **Cause:** `AICast_CheckSurvivalProgression()` checked `svParams.waveKillCount == svParams.killCountRequirement`, which could miss progression if `waveKillCount` ever exceeded `killCountRequirement`.
   - **Fix:** Changed `==` to `>=`.

## Related AI Fixes

- **Squad separation steering (`code/sofia/game/g_sofia_ai.c`):** Added a repulsion nudge in `G_SofiaAI_ApplyMoveInput()` for living same-team AI within `56` units XY (`±48` units Z), with a deterministic opposite-side breakaway on exact overlap so stacked AI step apart automatically.
- **Same-team AI anti-friendly-fire (`code/game/g_combat.c`):** Added a guard in `G_Damage()` blocking damage when both `targ` and `attacker` are AI characters on the same `aiTeam`.
