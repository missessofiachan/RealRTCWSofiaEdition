# Combat Intelligence AI Audit & Porting Guide

Audit of `/home/sofia/Desktop/cat/lua/combat_intelligence_ai/` identifying the highest-value tactical AI systems for **RealRTCW** and other source ports.

---

## Tier 1 — High-Impact Tactical Upgrades

### 1. Suppression & Pinning
- **CAI source**: `server/combat/sv_suppression.lua`, `sv_firecontrol.lua`, `sv_marksmanship.lua`
- **How to port**:
  - When a player bullet trace passes within `96` units of an AI entity, add `0.15–0.35` to `ai->suppression` (`0.0` → `1.0`, decays over time).
  - Scale AI aim spread by `1.0f + suppression * 1.5f`; above `0.75`, force the AI to crouch/seek cover instead of standing and firing.
  - **RealRTCW hook**: `Bullet_Fire` (`code/game/g_weapon.c`) + `AICast_FightThink` (`code/game/ai_cast_fight.c`).

### 2. Squad Comms & Radio Alert Delay
- **CAI source**: `server/comms/sv_comms.lua`, `sv_radio.lua`, `server/perception/sv_knowledge.lua`
- **How to port**:
  - Replace instant global alerts with a `1.5–3.0s` radio/shout delay when an AI spots the player.
  - If the AI is killed before the timer fires, nearby squads are **never** alerted (rewarding fast, silent takedowns).

### 3. Friendly-Fire & Explosive Barrel Awareness
- **CAI source**: `server/combat/sv_friendlyfire.lua`, `sv_barrels.lua`
- **How to port**:
  - Before firing, trace along the AI's aim vector; if an ally is in the cone, hold fire or strafe laterally.
  - Penalize cover nodes within `160` units of `func_explosive` / barrel entities.

### 4. Morale & Tactical Retreat
- **CAI source**: `server/combat/sv_morale.lua`, `server/brain/exec/withdraw.lua`
- **How to port**:
  - Track `morale` (`0.0` → `1.0`); squadmate deaths, explosions, and flanking reduce morale.
  - Low morale triggers a retreat/regroup state toward nearby allies.

---

## Tier 2 — Spatial & Adaptive AI

- **Door Sense & Room Clearing** (`sv_doorsense.lua`, `sv_roomclear.lua`, `sv_searchplan.lua`): Patrols notice doors left open that were closed, and split search waypoints when clearing rooms.
- **Playstyle & Weapon Intel** (`sv_playstyle.lua`, `sv_weaponintel.lua`): Tracks whether the player rushes (shotgun/SMG) or camps (sniper) and adjusts flank vs. suppress weights.

---

## Modular Integration Pattern

Keep upstream merges clean by isolating everything in `code/game/g_sofia_ai.{h,c}` with 1-line hooks in `g_weapon.c`, `ai_cast_fight.c`, and `ai_cast_sight.c`, gated by `g_sofiaAI` (`0`/`1`).
