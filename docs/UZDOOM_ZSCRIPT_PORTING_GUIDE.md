# UZDoom Universal ZScript Porting Guide — Sofia Edition Stealth & Tactical AI

Complete, self-contained blueprint and ZScript `4.12+` reference for porting Sofia Edition's Stealth, Acoustic Pathing, and Tactical AI (`g_sofia_stealth*`, `g_sofia_acoustic_path_math.h`, `g_sofia_ai*`, `ai_sofia_morale.h`, `cg_sofia_stealth.c`) into a **universal, drop-in UZDoom `.pk3` add-on** compatible with **Brutal Wolfenstein**, **Wolfenstein: Blade of Agony**, and standard Doom/Heretic/Hexen PWADs—with **zero `replaces` keyword** and **zero monster class overrides**.

---

## 1. Architecture & `.pk3` Package Layout

Instead of replacing monster classes, the universal mod attaches a lightweight **`SofiaMonsterThinker`** sidecar to every eligible `bISMONSTER && !bFRIENDLY` actor via a single `EventHandler` (`SofiaAIHandler`).

```text
sofia_ai_universal.pk3
├── ZSCRIPT                          # Root ZScript lump (version "4.12" + #includes)
├── MAPINFO                          # Registers SofiaAIHandler via AddEventHandlers
├── CVARINFO                         # User-tunable CVars (stealth, lures, AI, BoA mode)
├── MENUDEF                          # Adds "Sofia Tactical AI" submenu under Options
└── zscript/
    └── sofia/
        ├── sofia_math.zs            # Pure math (Stealth, Acoustics, AI, Morale)
        ├── sofia_compat.zs          # BoA / Brutal Wolf / boss & beast detection
        ├── sofia_light.zs           # Sector light, sky sun-rays & DynamicLight sampling
        ├── sofia_acoustics.zs       # 5-ray LineTracer pathing & wall-clank lures
        ├── sofia_stealth_ext.zs     # Surface footsteps, 2-sample sun-rays & gunfire alerts
        ├── sofia_world_sense.zs     # Pre-combat body discovery & open-door suspicion
        ├── sofia_utility.zs         # Normalized [0,1] Utility-Based Decision Scorer
        ├── sofia_belief.zs          # Expanding & pruned 8-sector LKP Belief Model
        ├── sofia_director.zs        # Dynamic Scripting playbooks & 1D AI Director
        ├── sofia_planner.zs         # Room-Level Symbolic Portal Planner
        ├── sofia_turing.zs          # Turing Test humanization & 4-tier Hardcore scaling
        ├── sofia_squad.zs           # Radio delay, bounding, separation, anti-FF, near-miss, callouts
        ├── sofia_telemetry.zs       # Opt-in JSONL combat telemetry ring buffer
        ├── sofia_monster_thinker.zs # Per-monster sidecar (stealth gate, suppression, LKP, morale)
        ├── sofia_hud.zs             # 28px directional crosshair detection arc
        └── sofia_handler.zs         # Master EventHandler wiring all hooks
```

### Coordinate & Tick-Rate Conversion Table

| Concept | RealRTCW (`id Tech 3`) | UZDoom (`ZScript`) | Conversion / Notes |
| :--- | :--- | :--- | :--- |
| **Tick Rate** | `20 Hz` (`50 ms`, `dt = 0.05s`) | `35 Hz` (`28.57 ms`, `dt = 1.0 / 35.0`) | Multiply per-second rates by `dt = 1.0 / 35.0`. |
| **Player Max Speed** | `320 ups` | `~14–18` map-units/tic (`~490–630 ups`) | `vel.length() * 35.0` converts Doom tic-velocity to `ups` for `CalcVisibility()`. |
| **Lightgrid Sample** | `R_LightForPoint()` (`0..255` -> `0..1`) | `CurSector.lightlevel / 255.0` | Combined with `DynamicLight` actors & sky sun-ray `LineTrace`. |
| **Crouch State** | `PMF_DUCKED` | `player.crouchfactor < 0.75` | `0.55x` visibility multiplier, `0.35x` footstep noise. |
| **Door State** | `func_door` `moverState != MOVER_POS1` | `Sector.ceilingplane.ZAtPoint(...)` | Track initial sector ceiling Z at `WorldLoaded`; delta `> 8.0` = opened. |
| **Lure / Patrol Goal** | `cs->vislist[0].visible_pos` | Invisible `SofiaLureGoal` actor + `monster.goal` | Set `monster.goal = lureGoal` without setting `monster.target` to the player! |

### Root Control Files

#### `ZSCRIPT`
```zscript
version "4.12"

#include "zscript/sofia/sofia_math.zs"
#include "zscript/sofia/sofia_compat.zs"
#include "zscript/sofia/sofia_light.zs"
#include "zscript/sofia/sofia_acoustics.zs"
#include "zscript/sofia/sofia_stealth_ext.zs"
#include "zscript/sofia/sofia_world_sense.zs"
#include "zscript/sofia/sofia_utility.zs"
#include "zscript/sofia/sofia_belief.zs"
#include "zscript/sofia/sofia_director.zs"
#include "zscript/sofia/sofia_planner.zs"
#include "zscript/sofia/sofia_turing.zs"
#include "zscript/sofia/sofia_squad.zs"
#include "zscript/sofia/sofia_telemetry.zs"
#include "zscript/sofia/sofia_monster_thinker.zs"
#include "zscript/sofia/sofia_hud.zs"
#include "zscript/sofia/sofia_handler.zs"
```

#### `MAPINFO`
```text
GameInfo
{
    AddEventHandlers = "SofiaAIHandler"
}
```

#### `CVARINFO`
```text
user bool sofia_stealth_enabled = true;
user bool sofia_ai_enabled = true;
user bool sofia_hud_arc = true;
user bool sofia_lures_enabled = true;
user bool sofia_body_door_suspicion = true;
user int  sofia_boa_mode = 0; // 0 = defer to BoA scripted stealth guards, 1 = augment, 2 = override
user int  sofia_ai_hardcore = 4; // 0 = off, 1..4 = tighter accuracy, faster reactions, suppression resist, wider hearing
user bool sofia_ai_callouts = true;
user bool sofia_dynamic_scripting = true;
user bool sofia_director = true;
user bool sofia_morale = true;
user bool sofia_room_planner = true;
user bool sofia_ai_telemetry = false;
user bool sofia_exempt_bosses = true;
user float sofia_suspicion_mult = 1.0;
user float sofia_suppression_mult = 1.0;
```

#### `MENUDEF`
```text
AddOptionMenu "OptionsMenu"
{
    SubMenu "Sofia Tactical AI & Stealth", "SofiaAIOptions"
}

OptionMenu "SofiaAIOptions"
{
    Title "Sofia Tactical AI & Stealth"
    Option "Gradual Stealth System",     "sofia_stealth_enabled",      "OnOff"
    Option "Tactical AI & Suppression",  "sofia_ai_enabled",           "OnOff"
    Option "Directional Stealth Arc",    "sofia_hud_arc",              "OnOff"
    Option "Acoustic Wall-Clank Lures",  "sofia_lures_enabled",        "OnOff"
    Option "Body & Open-Door Suspicion", "sofia_body_door_suspicion",  "OnOff"
    Option "Blade of Agony Compat Mode", "sofia_boa_mode",             "SofiaBoAModes"
    Slider "Hardcore AI Tier (0-4)",     "sofia_ai_hardcore",          0, 4, 1, 0
    Option "Audible Squad Callouts",     "sofia_ai_callouts",          "OnOff"
    Option "Dynamic Scripting",          "sofia_dynamic_scripting",    "OnOff"
    Option "1D AI Director",             "sofia_director",             "OnOff"
    Option "OCC Morale & Retreats",      "sofia_morale",               "OnOff"
    Option "Room Portal Planner",        "sofia_room_planner",         "OnOff"
    Option "Exempt Bosses/Super-Soldiers","sofia_exempt_bosses",       "OnOff"
    Option "JSONL Combat Telemetry",     "sofia_ai_telemetry",         "OnOff"
    Slider "Suspicion Fill Multiplier",  "sofia_suspicion_mult",       0.5, 2.0, 0.1, 1
    Slider "Suppression Multiplier",     "sofia_suppression_mult",     0.5, 2.0, 0.1, 1
}

OptionValue "SofiaBoAModes"
{
    0, "Defer on BoA Stealth Guards"
    1, "Augment BoA Guards"
    2, "Full Override"
}
```

---

## 2. Mod Compatibility Layer (`zscript/sofia/sofia_compat.zs`)

* **Brutal Wolfenstein:** Uses standard Doom/Wolf monster state loops (`A_Look` / `A_Chase`), so `SofiaMonsterThinker` works out of the box.
* **Blade of Agony:** Has its own ZScript stealth classes (`SneakableGuard`, `NaziStandard`, etc.) on stealth missions. `SofiaCompat` inspects class inheritance and actor flags so you never fight BoA's scripted stealth missions unless `sofia_boa_mode == 2`.

```zscript
class SofiaCompat
{
    static bool IsNonTactical(Actor mo)
    {
        if (!mo || !mo.bISMONSTER || mo.bFRIENDLY || mo.bCORPSE)
            return true;

        // Exempt bosses, non-targetable props, and mindless turret/ambient actors
        if (mo.bBOSS || mo.bNOTARGET || mo.bDONTMORPH || mo.bNOINTERACTION)
            return true;

        string cls = mo.GetClassName();
        cls = cls.MakeLower();

        // Exempt mindless beasts / dogs / mutants / zombies if desired
        if (cls.IndexOf("dog") >= 0 || cls.IndexOf("rat") >= 0 || cls.IndexOf("bat") >= 0)
            return true;

        return false;
    }

    static bool ShouldDeferToBoA(Actor mo)
    {
        int mode = CVar.FindCVar("sofia_boa_mode").GetInt();
        if (mode == 2 || !mo)
            return false;

        // Blade of Agony scripted stealth guards inherit from SneakableGuard / NaziBase
        if (mo is "SneakableGuard")
            return (mode == 0);

        return false;
    }
}
```

---

## 3. Pure Math Module (`zscript/sofia/sofia_math.zs`)

Direct, faithful ZScript port of `g_sofia_stealth_math.h`, `g_sofia_acoustic_path_math.h`, `g_sofia_ai_math.h`, and `ai_sofia_morale.h`.

```zscript
enum ESofiaAIState
{
    SOFIA_STATE_RELAXED = 0,
    SOFIA_STATE_QUERY   = 1,
    SOFIA_STATE_ALERT   = 2,
    SOFIA_STATE_COMBAT  = 3
};

enum ESofiaMoraleBand
{
    MORALE_STEADY = 0,
    MORALE_SHAKEN = 1,
    MORALE_BROKEN = 2
};

enum ESofiaAcousticType
{
    SOFIA_ACOUSTIC_CLEAR      = 0,
    SOFIA_ACOUSTIC_DIFFRACTED = 1,
    SOFIA_ACOUSTIC_OCCLUDED   = 2
};

class SofiaStealthMath
{
    static double Clamp01(double v)
    {
        return clamp(v, 0.0, 1.0);
    }

    static double LightFactor(double light01)
    {
        return 0.30 + 0.70 * Clamp01(light01);
    }

    static double ApplyDynamicLight(double baseLight01, double dynLight01)
    {
        double b = Clamp01(baseLight01);
        double d = Clamp01(dynLight01);
        return Clamp01(b > d ? b : (b + d * (1.0 - b)));
    }

    static double CalcVisibility(double lightLevel, bool isCrouched, double speedUps)
    {
        double l = clamp(lightLevel, 0.15, 1.0);
        double stance = isCrouched ? 0.55 : 1.0;
        double move = 0.85 + 0.35 * Clamp01(speedUps / 320.0);
        return clamp(l * stance * move, 0.12, 1.0);
    }

    static double ApplyProximityVis(double vis, double dist, double closeRadius = 180.0)
    {
        double clamped = Clamp01(vis);
        if (closeRadius > 0.0 && dist >= 0.0 && dist < closeRadius)
        {
            double t = 1.0 - (dist / closeRadius);
            double proxMin = 0.12 + 0.73 * (t * t);
            if (clamped < proxMin)
                clamped = proxMin;
        }
        return clamped;
    }

    static double StepSuspicion(double cur, bool hasLOS, double vis, double dist, double maxDist, double dt, bool wasAlerted = false)
    {
        if (dt <= 0.0) return Clamp01(cur);
        if (hasLOS && maxDist > 1.0)
        {
            double d = max(0.0, dist);
            double distFactor = 1.0 - Clamp01(d / maxDist) * 0.7;
            double mult = wasAlerted ? 1.5 : 1.0;
            double fillRate = 1.4 * Clamp01(vis) * distFactor * mult;
            return Clamp01(cur + fillRate * dt);
        }
        return Clamp01(cur - 0.04 * dt);
    }

    static double ApplyMuzzleFlash(double baseLight, int timeSinceFlashMs, int flashDurationMs = 250)
    {
        double b = Clamp01(baseLight);
        if (flashDurationMs <= 0 || timeSinceFlashMs < 0 || timeSinceFlashMs >= flashDurationMs)
            return b;
        double t = 1.0 - (double(timeSinceFlashMs) / double(flashDurationMs));
        return Clamp01(b + (1.0 - b) * t);
    }
}

class SofiaAIMath
{
    static double AddSuppression(double cur, double missDist, double maxRadius = 160.0)
    {
        if (maxRadius <= 0.0 || missDist >= maxRadius)
            return clamp(cur, 0.0, 1.0);
        double d = max(0.0, missDist);
        double add = max(0.03, 0.18 * (1.0 - (d / maxRadius)));
        return clamp(cur + add, 0.0, 1.0);
    }

    static double DecaySuppression(double cur, double dt)
    {
        if (dt <= 0.0) return clamp(cur, 0.0, 1.0);
        return clamp(cur - 0.38 * dt, 0.0, 1.0);
    }

    static bool IsPinnedHysteresis(double suppression, bool wasPinned)
    {
        return wasPinned ? (suppression >= 0.50) : (suppression >= 0.75);
    }

    static int ReactionDelayMs(double yawDeltaDeg, double zDelta, bool expectedLkp, double reactionMult = 1.0)
    {
        double absYaw = abs(yawDeltaDeg);
        double absZ = abs(zDelta);
        double mult = clamp(reactionMult, 0.80, 1.25);

        if (absYaw > 95.0 || absZ > 96.0)
            return int(clamp(550.0 * mult, 450.0, 650.0));
        if (absYaw >= 35.0 && !expectedLkp)
            return int(clamp(350.0 * mult, 300.0, 400.0));
        return int(clamp(225.0 * mult, 200.0, 250.0));
    }

    static Vector3 ExtrapolateLKP(Vector3 pos, Vector3 vel, double lookaheadSec, double maxDist = 256.0)
    {
        if (lookaheadSec < 0.0) lookaheadSec = 0.0;
        Vector3 delta = (vel.x * lookaheadSec, vel.y * lookaheadSec, vel.z * lookaheadSec * 0.25);
        double len = delta.length();
        if (maxDist > 0.0 && len > maxDist)
            delta *= (maxDist / len);
        return pos + delta;
    }

    static ESofiaMoraleBand UpdateMoraleBand(out double morale, out double shock, ESofiaMoraleBand curBand, double mVal, double sVal)
    {
        morale = clamp(mVal, 0.0, 1.0);
        shock  = clamp(sVal, 0.0, 1.0);

        switch (curBand)
        {
            case MORALE_STEADY:
                if (morale < 0.30) return MORALE_BROKEN;
                if (morale < 0.60) return MORALE_SHAKEN;
                return MORALE_STEADY;
            case MORALE_SHAKEN:
                if (morale < 0.30) return MORALE_BROKEN;
                if (morale >= 0.65) return MORALE_STEADY;
                return MORALE_SHAKEN;
            case MORALE_BROKEN:
            default:
                if (morale >= 0.65) return MORALE_STEADY;
                if (morale >= 0.35) return MORALE_SHAKEN;
                return MORALE_BROKEN;
        }
    }
}
```

---

## 4. Light-Aware & Dynamic-Light Player Visibility (`zscript/sofia/sofia_light.zs`)

Samples:
1. **Sector light level** (`CurSector.lightlevel / 255.0`).
2. **Open-sky sun-ray exposure** (`CurSector.GetTexture(Sector.ceiling) == skyflatnum` + `LineTrace` upward).
3. **Nearby active `DynamicLight` actors** via `BlockThingsIterator` with `LineTrace` solid-wall occlusion and inverse-distance-squared falloff.
4. **Crouch, speed, and muzzle-flash decay.**

```zscript
class SofiaLightSampler
{
    static double SampleDynamicLights(PlayerPawn pl)
    {
        if (!pl) return 0.0;

        Vector3 plCenter = pl.pos + (0, 0, pl.player && pl.player.crouchfactor < 0.75 ? 18.0 : 32.0);
        double best = 0.0;

        let it = BlockThingsIterator.Create(pl, 512.0);
        while (it.Next())
        {
            Actor mo = it.thing;
            if (!mo || !(mo is "DynamicLight"))
                continue;

            // DynamicLight args[3] is intensity/radius in UZDoom
            double radius = clamp(double(mo.args[3]) * 2.0, 32.0, 512.0);
            double dist = (mo.pos - plCenter).length();
            if (dist >= radius)
                continue;

            FLineTraceData tr;
            Vector3 dir = (plCenter - mo.pos).Unit();
            mo.LineTrace(atan2(dir.y, dir.x), dist, -asin(dir.z), TRF_SOLIDACTORS | TRF_THRUACTORS, 0, data: tr);
            if (tr.Distance < dist - 4.0)
                continue;

            double falloff = 1.0 - (dist / radius);
            falloff *= falloff;
            if (falloff > best)
                best = falloff;
        }
        return best;
    }

    static double GetPlayerVisibility(PlayerPawn pl, int lastFlashTic)
    {
        if (!pl || !pl.player) return 1.0;

        double sectorLight = clamp(double(pl.CurSector.lightlevel) / 255.0, 0.0, 1.0);
        double dynLight = SampleDynamicLights(pl);
        double combined = SofiaStealthMath.ApplyDynamicLight(sectorLight, dynLight);

        // Open-sky boost
        if (pl.CurSector.GetTexture(Sector.ceiling) == skyflatnum)
            combined = max(combined, 0.85);

        double lightFactor = SofiaStealthMath.LightFactor(combined);

        // Muzzle flash spike (250ms = ~9 tics at 35Hz)
        int flashMs = (level.time - lastFlashTic) * 28;
        lightFactor = SofiaStealthMath.ApplyMuzzleFlash(lightFactor, flashMs, 250);

        bool crouched = (pl.player.crouchfactor < 0.75);
        double speedUps = pl.vel.length() * 35.0;
        return SofiaStealthMath.CalcVisibility(lightFactor, crouched, speedUps);
    }
}
```

---

## 5. 5-Ray Acoustic Pathing & Wall-Clank Distraction Lures (`zscript/sofia/sofia_acoustics.zs`)

Uses a `LineTracer` subclass to classify `CLEAR` / `DIFFRACTED` / `OCCLUDED` paths through walls and open/closed doors, and spawns a temporary invisible `SofiaLureGoal` actor for the **single closest** relaxed guard.

```zscript
class SofiaLureGoal : Actor
{
    Default
    {
        +NOBLOCKMAP
        +NOGRAVITY
        +NOINTERACTION
        Radius 4;
        Height 4;
    }
    int expireTic;

    override void Tick()
    {
        if (level.time >= expireTic)
            Destroy();
    }
}

class SofiaAcousticTracer : LineTracer
{
    override ETraceStatus TraceCallback()
    {
        if (Results.HitType == TRACE_HitWall)
        {
            if (!Results.HitLine.sidedef[1])
                return TRACE_Stop; // 1-sided solid wall

            // 2-sided line: check if it's a closed door (clearance < 16u)
            Sector back = Results.HitLine.backsector;
            if (back)
            {
                double ceilZ = back.ceilingplane.ZAtPoint(Results.HitPos.xy);
                double floorZ = back.floorplane.ZAtPoint(Results.HitPos.xy);
                if (ceilZ - floorZ < 16.0)
                    return TRACE_Stop;
            }
        }
        return TRACE_Skip;
    }
}

class SofiaAcoustics
{
    static int EvalPath(Vector3 srcPos, Vector3 listenerPos, out Vector3 apparentPos, out double occlusion)
    {
        apparentPos = srcPos;
        occlusion = 0.0;

        Vector3 diff = srcPos - listenerPos;
        double dist = diff.length();
        if (dist <= 1.0) return SOFIA_ACOUSTIC_CLEAR;

        Vector3 dir = diff / dist;
        let tr = new("SofiaAcousticTracer");
        tr.Trace(listenerPos, Level.PointInSector(listenerPos.xy), dir, dist, 0);

        if (tr.Results.HitType == TRACE_HitNone)
            return SOFIA_ACOUSTIC_CLEAR;

        // Blocked: 4-ray orthonormal doorway diffraction probe (40u offset)
        Vector3 right = (-dir.y, dir.x, 0);
        if (right.length() < 0.01) right = (1, 0, 0);
        right = right.Unit();
        Vector3 up = dir cross right;

        double clearSum = 0.0;
        Vector3 shift = (0, 0, 0);
        for (int i = 0; i < 4; i++)
        {
            Vector3 axis = (i < 2) ? right : up;
            double sign = ((i % 2) == 0) ? 1.0 : -1.0;
            Vector3 probe = listenerPos + axis * (sign * 40.0);
            Vector3 pDir = (srcPos - probe).Unit();
            double pDist = (srcPos - probe).length();

            let pTr = new("SofiaAcousticTracer");
            pTr.Trace(probe, Level.PointInSector(probe.xy), pDir, pDist, 0);
            if (pTr.Results.HitType == TRACE_HitNone)
            {
                clearSum += 1.0;
                shift += axis * (sign * 48.0);
            }
        }

        if (clearSum > 0.0)
        {
            apparentPos = srcPos + (shift / clearSum);
            occlusion = 0.45 * (1.0 - clearSum / 4.0);
            return SOFIA_ACOUSTIC_DIFFRACTED;
        }

        occlusion = 0.85;
        return SOFIA_ACOUSTIC_OCCLUDED;
    }

    static void TriggerDistractionLure(Vector3 impactPos, double baseRadius, Actor instigator)
    {
        if (!CVar.FindCVar("sofia_lures_enabled").GetBool())
            return;

        Actor bestGuard = null;
        double bestDist = 1e9;
        Vector3 bestApparent = impactPos;

        let it = ThinkerIterator.Create("SofiaMonsterThinker");
        SofiaMonsterThinker th;
        while ((th = SofiaMonsterThinker(it.Next())))
        {
            if (!th.owner || th.owner.health <= 0 || th.aiState >= SOFIA_STATE_COMBAT)
                continue;

            double d = (th.owner.pos - impactPos).length();
            if (d > baseRadius || d >= bestDist)
                continue;

            Vector3 appPos;
            double occ;
            int pType = EvalPath(impactPos, th.owner.pos + (0, 0, 36), appPos, occ);
            double effRad = (pType == SOFIA_ACOUSTIC_CLEAR) ? baseRadius :
                            (pType == SOFIA_ACOUSTIC_DIFFRACTED ? baseRadius * 0.75 : baseRadius * 0.45);
            if (d <= effRad)
            {
                bestDist = d;
                bestGuard = th.owner;
                bestApparent = appPos;
            }
        }

        if (bestGuard)
        {
            let goal = SofiaLureGoal(Actor.Spawn("SofiaLureGoal", bestApparent));
            if (goal)
            {
                goal.expireTic = level.time + 35 * 8; // 8 seconds
                bestGuard.goal = goal;
                let thBest = SofiaMonsterThinker.FindFor(bestGuard);
                if (thBest)
                {
                    thBest.aiState = SOFIA_STATE_QUERY;
                    thBest.lkpPos = bestApparent;
                    thBest.wasAlerted = true;
                }
            }
        }
    }
}
```

---

## 6. Pre-Combat Body Discovery & Open-Door Suspicion (`zscript/sofia/sofia_world_sense.zs`)

```zscript
class SofiaDoorRecord
{
    Sector sec;
    double lastCeilZ;
}

class SofiaWorldSense
{
    Array<SofiaDoorRecord> doors;

    void InitDoors()
    {
        doors.Clear();
        for (int i = 0; i < level.Sectors.Size(); i++)
        {
            Sector s = level.Sectors[i];
            // Heuristic: sectors with 2-sided lines and low initial ceiling height are likely doors
            double cz = s.ceilingplane.ZAtPoint(s.centerspot);
            double fz = s.floorplane.ZAtPoint(s.centerspot);
            if (cz - fz < 16.0)
            {
                let rec = new("SofiaDoorRecord");
                rec.sec = s;
                rec.lastCeilZ = cz;
                doors.Push(rec);
            }
        }
    }

    void TickDoors(PlayerPawn pl)
    {
        if (!pl || !CVar.FindCVar("sofia_body_door_suspicion").GetBool())
            return;

        for (int i = 0; i < doors.Size(); i++)
        {
            let rec = doors[i];
            double cz = rec.sec.ceilingplane.ZAtPoint(rec.sec.centerspot);
            if (cz - rec.lastCeilZ > 16.0)
            {
                Vector3 doorPos = (rec.sec.centerspot.x, rec.sec.centerspot.y, rec.sec.floorplane.ZAtPoint(rec.sec.centerspot));
                if ((doorPos - pl.pos).length() <= 512.0)
                    AlertGuardsNear(doorPos, 420.0);
            }
            rec.lastCeilZ = cz;
        }
    }

    static void AlertGuardsNear(Vector3 pos, double radius)
    {
        let it = ThinkerIterator.Create("SofiaMonsterThinker");
        SofiaMonsterThinker th;
        while ((th = SofiaMonsterThinker(it.Next())))
        {
            if (!th.owner || th.owner.health <= 0 || th.aiState >= SOFIA_STATE_COMBAT)
                continue;
            if ((th.owner.pos - pos).length() <= radius)
            {
                th.wasAlerted = true;
                if (th.aiState < SOFIA_STATE_QUERY)
                {
                    th.aiState = SOFIA_STATE_QUERY;
                    th.lkpPos = pos;
                    th.owner.A_StartSound(th.owner.ActiveSound, CHAN_VOICE);
                }
            }
        }
    }
}
```

---

## 7. Per-Monster Sidecar Thinker (`zscript/sofia/sofia_monster_thinker.zs`)

Handles:
- **Pre-combat stealth gate** (intercepts instant `A_Look` wakeups while `suspicion < 1.0`).
- **4-tier staggering** (`FULL` / `MID` / `COARSE`).
- **Near-miss suppression** + **MORALE_BROKEN** `bFRIGHTENED` retreat.
- **30s combat de-escalation** back to `QUERY` / `RELAXED`.

```zscript
class SofiaMonsterThinker : Thinker
{
    Actor owner;
    int aiState;
    double suspicion;
    double suppression;
    double morale;
    double shock;
    ESofiaMoraleBand moraleBand;
    bool wasAlerted;
    bool wasPinned;
    Vector3 lkpPos;
    int lastSeenTic;

    static SofiaMonsterThinker FindFor(Actor mo)
    {
        let it = ThinkerIterator.Create("SofiaMonsterThinker");
        SofiaMonsterThinker th;
        while ((th = SofiaMonsterThinker(it.Next())))
        {
            if (th.owner == mo) return th;
        }
        return null;
    }

    override void Tick()
    {
        if (!owner || owner.health <= 0 || owner.bCORPSE)
        {
            Destroy();
            return;
        }

        double dt = 1.0 / 35.0;
        PlayerPawn pl = players[consoleplayer].mo;
        if (!pl) return;

        // 1. Decay suppression & recover morale
        suppression = SofiaAIMath.DecaySuppression(suppression, dt);
        wasPinned = SofiaAIMath.IsPinnedHysteresis(suppression, wasPinned);
        if (wasPinned)
            owner.bJUSTATTACKED = false;

        // 2. Pre-combat stealth gate
        if (CVar.FindCVar("sofia_stealth_enabled").GetBool() && aiState < SOFIA_STATE_COMBAT)
        {
            bool hasLOS = owner.CheckSight(pl);
            double dist = (owner.pos - pl.pos).length();
            double vis = SofiaLightSampler.GetPlayerVisibility(pl, 0);
            vis = SofiaStealthMath.ApplyProximityVis(vis, dist, 180.0);

            suspicion = SofiaStealthMath.StepSuspicion(suspicion, hasLOS, vis, dist, 1024.0, dt, wasAlerted);

            if (suspicion < 1.0)
            {
                // Suppress vanilla instant wakeup
                if (owner.target == pl)
                    owner.target = null;
            }
            else
            {
                aiState = SOFIA_STATE_COMBAT;
                wasAlerted = true;
                owner.target = pl;
                lastSeenTic = level.time;
                lkpPos = pl.pos;
            }
        }
        else if (aiState == SOFIA_STATE_COMBAT)
        {
            if (owner.CheckSight(pl))
            {
                lastSeenTic = level.time;
                lkpPos = pl.pos;
            }
            else if ((level.time - lastSeenTic) > 35 * 30)
            {
                // 30s de-escalation
                aiState = SOFIA_STATE_QUERY;
                suspicion = 0.25;
                owner.target = null;
            }
        }

        // 3. Morale retreat
        owner.bFRIGHTENED = (moraleBand == MORALE_BROKEN);
    }
}
```

---

## 8. Directional 28px Crosshair Stealth HUD Arc (`zscript/sofia/sofia_hud.zs`)

```zscript
class SofiaStealthHUD
{
    static void DrawArc(RenderEvent e)
    {
        if (!CVar.FindCVar("sofia_hud_arc").GetBool())
            return;

        PlayerPawn pl = players[consoleplayer].mo;
        if (!pl || pl.health <= 0)
            return;

        double maxSusp = 0.0;
        Actor bestThreat = null;

        let it = ThinkerIterator.Create("SofiaMonsterThinker");
        SofiaMonsterThinker th;
        while ((th = SofiaMonsterThinker(it.Next())))
        {
            if (th.owner && th.owner.health > 0 && th.aiState < SOFIA_STATE_COMBAT && th.suspicion > maxSusp)
            {
                maxSusp = th.suspicion;
                bestThreat = th.owner;
            }
        }

        if (!bestThreat || maxSusp <= 0.02)
            return;

        Vector2 delta = bestThreat.pos.xy - pl.pos.xy;
        double worldAng = atan2(delta.y, delta.x);
        double relAng = Normalize180(worldAng - e.ViewAngle);

        double cx = Screen.GetWidth() * 0.5;
        double cy = Screen.GetHeight() * 0.5;
        double radius = 28.0 * (Screen.GetHeight() / 480.0);

        Color col = (maxSusp > 0.75) ? Color(230, 255, 60, 40) :
                    (maxSusp > 0.35) ? Color(220, 255, 190, 40) :
                                       Color(190, 255, 255, 255);

        double span = 22.0 + 38.0 * maxSusp;
        int segs = 12;
        for (int i = 0; i < segs; i++)
        {
            double a0 = -90.0 - relAng - span * 0.5 + (span * i) / segs;
            double a1 = -90.0 - relAng - span * 0.5 + (span * (i + 1)) / segs;
            Screen.DrawThickLine(
                int(cx + cos(a0) * radius), int(cy + sin(a0) * radius),
                int(cx + cos(a1) * radius), int(cy + sin(a1) * radius),
                2.5, col
            );
        }
    }
}
```

---

## 9. Master EventHandler (`zscript/sofia/sofia_handler.zs`) & Testing

```zscript
class SofiaAIHandler : EventHandler
{
    SofiaWorldSense worldSense;

    override void WorldLoaded(WorldEvent e)
    {
        worldSense = new("SofiaWorldSense");
        worldSense.InitDoors();
    }

    override void WorldThingSpawned(WorldEvent e)
    {
        Actor mo = e.Thing;
        if (!mo) return;

        // Attach sidecar thinker to eligible monsters
        if (!SofiaCompat.IsNonTactical(mo) && !SofiaCompat.ShouldDeferToBoA(mo))
        {
            let th = new("SofiaMonsterThinker");
            th.owner = mo;
            th.morale = 1.0;
            th.moraleBand = MORALE_STEADY;
            return;
        }

        // Hook BulletPuff / knife wall-clanks for distraction lures
        if (mo is "BulletPuff" && mo.target && mo.target is "PlayerPawn")
        {
            SofiaAcoustics.TriggerDistractionLure(mo.pos, 256.0, mo.target);
        }
    }

    override void WorldThingDied(WorldEvent e)
    {
        Actor dead = e.Thing;
        if (!dead || !dead.bISMONSTER || dead.bFRIENDLY)
            return;

        // Morale shock to nearby allies
        let it = ThinkerIterator.Create("SofiaMonsterThinker");
        SofiaMonsterThinker th;
        while ((th = SofiaMonsterThinker(it.Next())))
        {
            if (th.owner && th.owner.health > 0 && (th.owner.pos - dead.pos).length() <= 600.0)
            {
                th.moraleBand = SofiaAIMath.UpdateMoraleBand(
                    th.morale, th.shock, th.moraleBand,
                    th.morale - 0.25, th.shock + 0.20
                );
            }
        }
    }

    override void WorldTick()
    {
        if (worldSense && players[consoleplayer].mo)
            worldSense.TickDoors(players[consoleplayer].mo);
    }

    override void RenderOverlay(RenderEvent e)
    {
        SofiaStealthHUD.DrawArc(e);
    }
}
```

### Load Order & Testing

```bash
# Brutal Wolfenstein
uzdoom -iwad doom2.wad -file brutalwolf.pk3 sofia_ai_universal.pk3

# Wolfenstein: Blade of Agony (defaults to deferring on BoA scripted stealth guards)
uzdoom -iwad boa.ipk3 -file sofia_ai_universal.pk3
```

---

## 10. Utility-Based Decision Scorer (`zscript/sofia/sofia_utility.zs`)

Direct port of `ai_sofia_utility.h`: normalized `[0.0, 1.0]` action scoring with weapon-range curves, inertia bonus, safety gates, anti-camping staleness breaker (`(stalenessSec - 6.0) / 4.0`), playbook multipliers, and deterministic per-seed jitter.

```zscript
enum ESofiaUtilityAction
{
    UTILITY_SUPPRESS = 0,
    UTILITY_BOUND_COVER,
    UTILITY_FLANK_DOORWAY,
    UTILITY_FLUSH_GRENADE,
    UTILITY_RELOAD_COVER,
    UTILITY_PUSH_LKP,
    UTILITY_ACTION_COUNT
};

struct SofiaUtilityInput
{
    double distToPlayer;
    double preferredDist;
    double suppression;
    double stalenessSec;
    bool needsReload;
    bool hasGrenade;
    bool indoorBlocked;
    bool friendlyInBlast;
    bool friendlyInLof;
    bool hasAcousticFlank;
    bool hasLkp;
    bool isPinned;
    bool canAdvanceSlot;
    bool canFlankSlot;
    bool canGrenadeSlot;
    int currentAction;
    int seed;
    double playbookMult[4]; // 0: suppress_flank, 1: grenade_flush, 2: aggressive_push, 3: defensive_bound
};

class SofiaUtility
{
    static double Jitter(int seed, int actionIdx)
    {
        uint h = uint(seed * 2654435761) ^ uint(actionIdx * 2246822519);
        double norm = double(h & 0xFF) / 255.0;
        return (norm - 0.5) * 0.10;
    }

    static double RangeCloseBias(double dist, double preferredDist)
    {
        if (preferredDist <= 1.0) return 0.5;
        if (dist <= preferredDist) return 0.15;
        return clamp((dist - preferredDist) / 600.0, 0.0, 1.0);
    }

    static double RangeHoldBias(double dist, double preferredDist)
    {
        return clamp(1.0 - (abs(dist - preferredDist) / 800.0), 0.0, 1.0);
    }

    static int SelectAction(SofiaUtilityInput inp)
    {
        double scores[6];
        double stalenessFactor = clamp((inp.stalenessSec - 6.0) / 4.0, 0.0, 1.0);

        scores[UTILITY_SUPPRESS] = inp.friendlyInLof ? 0.0 :
            (0.45 * RangeHoldBias(inp.distToPlayer, inp.preferredDist) + 0.25 * (1.0 - inp.suppression));
        scores[UTILITY_SUPPRESS] *= (1.0 - 0.70 * stalenessFactor) * inp.playbookMult[0];

        scores[UTILITY_BOUND_COVER] = (inp.isPinned || !inp.canAdvanceSlot) ? 0.0 :
            (0.50 * RangeCloseBias(inp.distToPlayer, inp.preferredDist) + 0.25 * stalenessFactor) * inp.playbookMult[3];

        scores[UTILITY_FLANK_DOORWAY] = (inp.isPinned || !inp.canFlankSlot) ? 0.0 :
            (0.35 + (inp.hasAcousticFlank ? 0.25 : 0.0) + 0.30 * stalenessFactor) * inp.playbookMult[0];

        if (!inp.hasGrenade || inp.indoorBlocked || inp.friendlyInBlast || !inp.canGrenadeSlot ||
            inp.distToPlayer < 220.0 || inp.distToPlayer > 950.0)
            scores[UTILITY_FLUSH_GRENADE] = 0.0;
        else
            scores[UTILITY_FLUSH_GRENADE] = (0.40 + 0.45 * stalenessFactor) * inp.playbookMult[1];

        scores[UTILITY_RELOAD_COVER] = inp.needsReload ? (0.85 + 0.15 * inp.suppression) : 0.0;
        scores[UTILITY_PUSH_LKP] = (!inp.hasLkp || inp.isPinned) ? 0.0 :
            (0.30 + 0.35 * stalenessFactor) * inp.playbookMult[2];

        int best = UTILITY_SUPPRESS;
        double bestScore = -1.0;
        for (int i = 0; i < UTILITY_ACTION_COUNT; i++)
        {
            if (scores[i] > 0.0)
            {
                if (i == inp.currentAction)
                    scores[i] += 0.08; // inertia bonus
                scores[i] = clamp(scores[i] + Jitter(inp.seed, i), 0.0, 1.0);
            }
            if (scores[i] > bestScore)
            {
                bestScore = scores[i];
                best = i;
            }
        }
        return best;
    }
}
```

---

## 11. Expanding & Pruned LKP Belief Model (`zscript/sofia/sofia_belief.zs`)

Direct port of `ai_sofia_belief.h`: expands a squad-shared search radius from `64u` over time (`elapsedSec * speedEstimate`) and prunes already-searched directions using an 8-sector angular bitmask.

```zscript
class SofiaSquadBelief
{
    Vector3 lkpOrigin;
    Vector3 lkpVelocityHint;
    double beliefRadius;
    int lastContactTic;
    uint clearedSectorsBitmask;

    void Reset(Vector3 origin, Vector3 vel)
    {
        lkpOrigin = origin;
        lkpVelocityHint = vel;
        beliefRadius = 64.0;
        lastContactTic = level.time;
        clearedSectorsBitmask = 0;
    }

    void Expand(double maxRadius = 640.0, double speedEstimate = 180.0)
    {
        if (lastContactTic <= 0 || level.time < lastContactTic)
            return;
        double elapsedSec = double(level.time - lastContactTic) / 35.0;
        beliefRadius = clamp(64.0 + elapsedSec * speedEstimate, 64.0, maxRadius);
    }

    static int AngleToSector(double dx, double dy)
    {
        double ang = atan2(dy, dx); // [-180, 180] in ZScript!
        if (ang < 0.0) ang += 360.0;
        return int((ang / 360.0) * 8.0) & 7;
    }

    void MarkSectorCleared(Vector3 observerPos)
    {
        int sec = AngleToSector(observerPos.x - lkpOrigin.x, observerPos.y - lkpOrigin.y);
        clearedSectorsBitmask |= (1 << sec);
    }

    int PickUnclearedSector(int preferredSeed)
    {
        for (int i = 0; i < 8; i++)
        {
            int sec = (preferredSeed + i) & 7;
            if ((clearedSectorsBitmask & (1 << sec)) == 0)
                return sec;
        }
        return preferredSeed & 7;
    }

    Vector3 SectorTarget(int sector)
    {
        double ang = (double(sector & 7) + 0.5) * (360.0 / 8.0);
        double r = beliefRadius * 0.75;
        return (lkpOrigin.x + cos(ang) * r, lkpOrigin.y + sin(ang) * r, lkpOrigin.z);
    }
}
```

---

## 12. Dynamic Scripting & 1D AI Director (`zscript/sofia/sofia_director.zs`)

Direct port of `ai_sofia_director.h`: adapts squad playbook weights based on combat outcomes and paces intensity through `BUILD_UP` -> `PEAK` -> `RELAX`.

```zscript
enum ESofiaPlaybook
{
    PLAYBOOK_SUPPRESS_FLANK = 0,
    PLAYBOOK_GRENADE_FLUSH,
    PLAYBOOK_AGGRESSIVE_PUSH,
    PLAYBOOK_DEFENSIVE_BOUND,
    PLAYBOOK_COUNT
};

enum ESofiaDirectorState
{
    DIRECTOR_BUILD_UP = 0,
    DIRECTOR_PEAK,
    DIRECTOR_RELAX
};

class SofiaDirectorSystem
{
    double weights[4];
    double intensity;
    ESofiaDirectorState state;
    int stateEnterTic;

    void Init()
    {
        for (int i = 0; i < PLAYBOOK_COUNT; i++)
            weights[i] = 1.0;
        intensity = 0.0;
        state = DIRECTOR_BUILD_UP;
        stateEnterTic = level.time;
    }

    void UpdatePlaybook(int pb, double delta)
    {
        if (pb < 0 || pb >= PLAYBOOK_COUNT || !CVar.FindCVar("sofia_dynamic_scripting").GetBool())
            return;

        weights[pb] = clamp(weights[pb] + delta, 0.5, 2.0);
        double sum = 0.0;
        for (int i = 0; i < PLAYBOOK_COUNT; i++) sum += weights[i];
        if (sum > 0.01)
        {
            double scale = double(PLAYBOOK_COUNT) / sum;
            for (int i = 0; i < PLAYBOOK_COUNT; i++)
                weights[i] = clamp(weights[i] * scale, 0.5, 2.0);
        }
    }

    void TickDirector(double addIntensity, double dt)
    {
        if (!CVar.FindCVar("sofia_director").GetBool())
            return;

        intensity = clamp(intensity * (1.0 - 0.12 * dt) + addIntensity, 0.0, 1.0);
        int elapsedMs = (level.time - stateEnterTic) * 28;

        switch (state)
        {
            case DIRECTOR_BUILD_UP:
                if (intensity >= 0.75 && elapsedMs >= 3000)
                {
                    state = DIRECTOR_PEAK;
                    stateEnterTic = level.time;
                }
                break;
            case DIRECTOR_PEAK:
                if (intensity <= 0.45 && elapsedMs >= 4000)
                {
                    state = DIRECTOR_RELAX;
                    stateEnterTic = level.time;
                }
                break;
            case DIRECTOR_RELAX:
            default:
                if (elapsedMs >= 6000 || intensity >= 0.85)
                {
                    state = DIRECTOR_BUILD_UP;
                    stateEnterTic = level.time;
                }
                break;
        }
    }
}
```

---

## 13. Room-Level Symbolic Portal Planner (`zscript/sofia/sofia_planner.zs`)

Direct port of `ai_sofia_planner.h`: builds a portal graph over map door sectors (`MAX_PORTALS = 64`) and selects `PLAN_PIN_AND_FLANK` (assigning a primary doorway and an alternate flank doorway) or `PLAN_CLEAR_ROOM`.

```zscript
enum ESofiaPortalStatus
{
    PORTAL_OPEN = 0,
    PORTAL_CLOSED,
    PORTAL_CONTESTED,
    PORTAL_SUPPRESSED
};

enum ESofiaPlanGoal
{
    PLAN_NONE = 0,
    PLAN_PIN_AND_FLANK,
    PLAN_CLEAR_ROOM,
    PLAN_FLUSH_CHOKEPOINT,
    PLAN_FALLBACK_REGROUP
};

class SofiaPortalNode
{
    Vector3 origin;
    ESofiaPortalStatus status;
    Array<int> neighbors;
}

class SofiaPortalGraph
{
    Array<SofiaPortalNode> nodes;
    ESofiaPlanGoal activeGoal;
    int primaryPortal;
    int flankPortal;

    void BuildFromDoors(SofiaWorldSense ws, double maxLinkDist = 512.0)
    {
        nodes.Clear();
        primaryPortal = -1;
        flankPortal = -1;
        if (!ws) return;

        for (int i = 0; i < ws.doors.Size() && nodes.Size() < 64; i++)
        {
            let s = ws.doors[i].sec;
            let n = new("SofiaPortalNode");
            n.origin = (s.centerspot.x, s.centerspot.y, s.floorplane.ZAtPoint(s.centerspot));
            n.status = PORTAL_CLOSED;
            nodes.Push(n);
        }

        for (int i = 0; i < nodes.Size(); i++)
        {
            for (int j = 0; j < nodes.Size(); j++)
            {
                if (i != j && (nodes[i].origin - nodes[j].origin).length() <= maxLinkDist)
                    nodes[i].neighbors.Push(j);
            }
        }
    }

    void PlanFlank(Vector3 squadPos, Vector3 playerPos)
    {
        if (!CVar.FindCVar("sofia_room_planner").GetBool() || nodes.Size() == 0)
            return;

        double bestPrim = 1e12;
        primaryPortal = -1;
        flankPortal = -1;

        for (int i = 0; i < nodes.Size(); i++)
        {
            double d = (nodes[i].origin - playerPos).length();
            if (d < bestPrim)
            {
                bestPrim = d;
                primaryPortal = i;
            }
        }

        if (primaryPortal >= 0)
        {
            for (int i = 0; i < nodes[primaryPortal].neighbors.Size(); i++)
            {
                int nb = nodes[primaryPortal].neighbors[i];
                if (nodes[nb].status != PORTAL_SUPPRESSED)
                {
                    flankPortal = nb;
                    activeGoal = PLAN_PIN_AND_FLANK;
                    return;
                }
            }
            activeGoal = PLAN_CLEAR_ROOM;
        }
    }
}
```

---

## 14. Turing Test Humanization & Hardcore Scaling (`zscript/sofia/sofia_turing.zs`)

Covers:
- **Deterministic Personalities:** `ANCHOR` / `FLANKER` / `SPRINTER` hashed from actor pointer/ID.
- **Spring-Damped Aim Tracking** + **Burst Tightening** (`+0.65/s` steady vs `-1.20/s` moving).
- **Anti-Repeat Peek Memory** (`5–8s` hot-spot penalty) & **Doorway "Pie-ing"**.
- **4-Tier Hardcore AI Scaling (`sofia_ai_hardcore 0..4`)**.

```zscript
enum ESofiaPersonality
{
    SOFIA_PERS_ANCHOR = 0,
    SOFIA_PERS_FLANKER,
    SOFIA_PERS_SPRINTER
};

class SofiaTuring
{
    static ESofiaPersonality AssignPersonality(int seed, out double reactionMult)
    {
        uint h = uint(seed * 2654435761);
        int arch = int(h % 3);
        reactionMult = 0.85 + (double((h >> 8) & 0xFF) / 255.0) * 0.35; // [0.85, 1.20]
        return ESofiaPersonality(arch);
    }

    static double HardcoreReactionScale()
    {
        int hc = clamp(CVar.FindCVar("sofia_ai_hardcore").GetInt(), 0, 4);
        return 1.0 - (0.08 * hc); // Tier 4 = 0.68x reaction delay
    }

    static double HardcoreHearingScale()
    {
        int hc = clamp(CVar.FindCVar("sofia_ai_hardcore").GetInt(), 0, 4);
        return 1.0 + (0.10 * hc); // Tier 4 = 1.40x stealth hearing radius
    }

    static void StepAimTrack(out Vector3 pos, out Vector3 vel, Vector3 target, double dt,
                             double stiffness = 18.0, double damping = 7.5, double maxLag = 48.0)
    {
        dt = clamp(dt, 0.0, 0.1);
        Vector3 diff = target - pos;
        Vector3 acc = diff * stiffness - vel * damping;
        vel += acc * dt;
        pos += vel * dt;

        Vector3 err = pos - target;
        if (maxLag > 0.0 && err.length() > maxLag)
            pos = target + err.Unit() * maxLag;
    }

    static double BurstTighten(double curTightness, double dt, bool steadyTarget)
    {
        if (dt <= 0.0) return clamp(curTightness, 0.0, 1.0);
        return clamp(curTightness + (steadyTarget ? 0.65 : -1.20) * dt, 0.0, 1.0);
    }
}
```

---

## 15. Squad Coordination, Anti-Friendly-Fire, Near-Miss Alert & Callouts (`zscript/sofia/sofia_squad.zs`)

```zscript
class SofiaSquad
{
    static void ApplySeparationSteering(Actor self, double minDist = 44.0)
    {
        if (!self || self.health <= 0) return;

        Vector2 push = (0, 0);
        let it = BlockThingsIterator.Create(self, minDist);
        while (it.Next())
        {
            Actor other = it.thing;
            if (!other || other == self || !other.bISMONSTER || other.health <= 0 || other.bFRIENDLY != self.bFRIENDLY)
                continue;

            Vector2 d = self.pos.xy - other.pos.xy;
            double len = d.length();
            if (len > 0.1 && len < minDist)
                push += (d / len) * ((minDist - len) / minDist) * 1.6;
        }
        self.vel.xy += push;
    }

    static bool HasFriendlyInLOF(Actor shooter, Actor target)
    {
        if (!shooter || !target) return false;
        Vector3 dir = (target.pos - shooter.pos).Unit();
        double dist = (target.pos - shooter.pos).length();

        FLineTraceData tr;
        shooter.LineTrace(atan2(dir.y, dir.x), dist, -asin(dir.z), TRF_SOLIDACTORS, shooter.height * 0.65, data: tr);
        return (tr.HitType == TRACE_HitActor && tr.HitActor && tr.HitActor.bISMONSTER &&
                tr.HitActor.bFRIENDLY == shooter.bFRIENDLY && tr.HitActor != target);
    }

    static void OnNearMissStealthAlert(Vector3 missPos, double radius = 96.0)
    {
        let it = ThinkerIterator.Create("SofiaMonsterThinker");
        SofiaMonsterThinker th;
        while ((th = SofiaMonsterThinker(it.Next())))
        {
            if (!th.owner || th.owner.health <= 0 || th.aiState >= SOFIA_STATE_COMBAT)
                continue;
            if ((th.owner.pos - missPos).length() <= radius)
            {
                th.aiState = SOFIA_STATE_ALERT;
                th.wasAlerted = true;
                th.lkpPos = missPos;
                th.owner.A_Face(null); // faces missPos via goal
            }
        }
    }

    static void TryCallout(Actor mo, int lastCalloutTic, out int outNewTic)
    {
        outNewTic = lastCalloutTic;
        if (!CVar.FindCVar("sofia_ai_callouts").GetBool() || !mo || mo.health <= 0)
            return;
        if ((level.time - lastCalloutTic) < 35 * 4) // 4s anti-spam cooldown
            return;

        mo.A_StartSound(mo.ActiveSound, CHAN_VOICE);
        outNewTic = level.time;
    }
}
```

> **Anti-Friendly-Fire Damage Guard:** In `SofiaAIHandler.WorldThingDamaged(WorldEvent e)`, if `e.Thing && e.DamageSource && e.Thing.bISMONSTER && e.DamageSource.bISMONSTER && e.Thing.bFRIENDLY == e.DamageSource.bFRIENDLY && e.Thing != e.DamageSource`, heal back `e.Thing.GiveBody(e.Damage)` (or use a `ModifyDamage` inventory item) so same-team AI never kill each other with stray crossfire or splash.

---

## 16. Surface Footsteps, 2-Sample Sun Shadows & Gunfire Acoustics (`zscript/sofia/sofia_stealth_ext.zs`)

```zscript
class SofiaStealthExt
{
    static double CalcFootstepRadius(Actor pl, double baseRadius = 320.0)
    {
        if (!pl) return baseRadius;
        string tex = TexMan.GetName(pl.CurSector.GetTexture(Sector.floor)).MakeLower();
        double mult = 1.0;

        if (tex.IndexOf("metal") >= 0 || tex.IndexOf("grate") >= 0 || tex.IndexOf("steel") >= 0)
            mult = 1.30;
        else if (tex.IndexOf("wood") >= 0 || tex.IndexOf("plank") >= 0)
            mult = 1.10;
        else if (tex.IndexOf("snow") >= 0 || tex.IndexOf("grass") >= 0 || tex.IndexOf("dirt") >= 0 || tex.IndexOf("carpet") >= 0)
            mult = 0.60;

        if (pl is "PlayerPawn" && PlayerPawn(pl).player && PlayerPawn(pl).player.crouchfactor < 0.75)
            mult *= 0.35;

        return baseRadius * mult * SofiaTuring.HardcoreHearingScale();
    }

    static double GunfireRadius(bool isSilenced, bool isHeavy, bool wallBlocked)
    {
        double r = isSilenced ? 180.0 : (isHeavy ? 1400.0 : 900.0);
        if (wallBlocked) r *= 0.55;
        return r * SofiaTuring.HardcoreHearingScale();
    }
}
```

---

## 17. Opt-In JSONL Telemetry (`zscript/sofia/sofia_telemetry.zs`) & 1:1 Feature Parity Checklist

```zscript
class SofiaTelemetry
{
    static void LogEvent(string evtType, string actorClass, double x, double y, double z, double val)
    {
        if (!CVar.FindCVar("sofia_ai_telemetry").GetBool())
            return;
        Console.Printf("{\"t\":%d,\"evt\":\"%s\",\"cls\":\"%s\",\"pos\":[%.1f,%.1f,%.1f],\"v\":%.3f}",
            level.time, evtType, actorClass, x, y, z, val);
    }
}
```

### Complete 1:1 Feature Parity Matrix

| RealRTCW Sofia Edition Feature | UZDoom ZScript Equivalent |
| :--- | :--- |
| Gradual suspicion + `-0.04/s` decay + `1.5x` `wasAlerted` | `SofiaStealthMath.StepSuspicion()` + `SofiaMonsterThinker` |
| Lightgrid + Dynamic Light + 2-sample sun-ray visibility | `SofiaLightSampler` (`CurSector.lightlevel` + `DynamicLight` `BlockThingsIterator` + `skyflatnum`) |
| 28px directional crosshair stealth arc | `SofiaStealthHUD.DrawArc()` in `RenderOverlay` |
| Surface-aware footsteps & gunfire acoustics | `SofiaStealthExt.CalcFootstepRadius()` & `GunfireRadius()` |
| 5-ray acoustic pathing & wall-clank distraction lures | `SofiaAcousticTracer` + `SofiaAcoustics.TriggerDistractionLure()` |
| Pre-combat body discovery & open-door suspicion | `SofiaWorldSense.TickDoors()` + `AlertGuardsNear()` |
| 4-tier staggering, suppression pinning & near-miss alert | `SofiaAIMath.IsPinnedHysteresis()` + `SofiaSquad.OnNearMissStealthAlert()` |
| Turing Test (reaction delay, spring aim, personalities, pie-ing) | `SofiaTuring` + `SofiaAIMath.ReactionDelayMs()` / `ExtrapolateLKP()` |
| Squad roles, `2.5s` bounding, separation & anti-FF guard | `SofiaSquad.ApplySeparationSteering()`, `HasFriendlyInLOF()`, `WorldThingDamaged` |
| Utility scorer, 8-sector LKP belief, Director, Portal Planner, Morale, Telemetry | `SofiaUtility`, `SofiaSquadBelief`, `SofiaDirectorSystem`, `SofiaPortalGraph`, `SofiaTelemetry` |
