# RealRTCW Sofia Edition — Project Structure

## Top-Level Layout

```text
RealRTCWSofiaEdition/
├── build.sh                     # Distrobox/Fedora build & Steam staging script
├── Makefile                     # Main engine, renderer, and game/cgame/ui build rules
├── README.md                    # Project overview and feature list
├── docs/
│   ├── PROJECT_STRUCTURE.md     # This file
│   ├── SOFIA_CVARS.md           # Sofia Edition console variables reference
│   └── SOFIA_EDITION_PORTING_GUIDE.md
├── code/                        # Engine, game logic, renderer, and bundled third-party libs
├── main/                        # Base game assets, loadouts, and UI menus
├── main_custom_maps/            # Custom map assets/configs
├── media/                       # Media resources
├── misc/                        # Packaging/platform helper files
├── sdk/                         # Map/BSP compiler tools (e.g. rtwc-bspc-custom)
└── tests/                       # Standalone unit tests for Sofia math headers
```

## `code/` Breakdown

### Core Engine & Game Modules
- `code/sofia/client/` — Sofia client & audio modules:
  - `cl_sofia_discord.{h,c}` — Off-thread Discord Rich Presence
  - `cl_sofia_subtick.{h,c}` — Subtick aim/attack input flushing
  - `cl_sofia_latency_math.h`, `cl_sofia_latency.{h,c}` — Reflex-style JIT pre-input sleep, VRR auto-cap, & SP zero-lag / late-latch
  - `snd_sofia_occlusion_math.h`, `snd_sofia_occlusion.{h,c}` — 5-ray OpenAL EFX low-pass occlusion & HRTF
  - `snd_sofia_reverb_math.h`, `snd_sofia_reverb.{h,c}` — 14-ray geometry-driven OpenAL EFX reverb
  - `snd_sofia_acoustics_math.h`, `snd_sofia_acoustics.{h,c}` — Air absorption, doorway diffraction, micro-variation, source radius, output limiter, & blast ducking
- `code/server/` — Dedicated/local server, snapshot generation, entity management
- `code/qcommon/` — Shared engine utilities, `cm_*` collision/BSP tracing, filesystem (`files.c`), cvars, math
- `code/sofia/renderer/` — `tr_sofia_vbo.{h,c}`, `tr_sofia_fbo_math.h`, `tr_sofia_fbo.{h,c}`, `tr_sofia_sync.{h,c}` (static BSP VBO caching, offscreen HDR/MSAA FBO pipeline, & `GL_ARB_sync` queue cap)
- `code/sys/` — OS-specific platform layer (Linux/Windows/macOS)
- `code/sdl/` — SDL3 window/input/audio backend
- `code/steam/` & `code/steamshim/` — Steamworks integration and native Linux Steamshim launcher
- `code/botlib/` — Bot/AI navigation library (AAS)
- `code/splines/` — Camera/entity spline interpolation

### Game Logic (`qagame`, `cgame`, `ui`)
- `code/game/` — Server-side game logic (`qagame`), Survival mode (`ai_cast_survival.c`, `g_survival*.{h,c}`)
- `code/sofia/game/` — Sofia AI/stealth/overlay modules:
  - `g_sofia_ai_math.h`, `g_sofia_ai.{h,c}` — Tactical AI (suppression, bounding, squad slots, LKP search)
  - `g_sofia_stealth_math.h`, `g_sofia_stealth.{h,c}` — Stealth visibility, noise radius, suspicion
  - `g_sofia_overlay.{h,c}` — Server-side waypoint/secret/objective tracking
- `code/cgame/` — Client-side game logic (`cgame`), rendering HUD/entities
- `code/sofia/cgame/` — Sofia cgame modules:
  - `cg_sofia_anim_math.h`, `cg_sofia_anim.{h,c}` — Keyframe easing & pose cross-fade
  - `cg_sofia_overlay.{h,c}` — World-space treasure/secret/nav waypoints
  - `cg_sofia_stealth.{h,c}` — Stealth HUD detection arc
- `code/ui/` — In-game UI & menus (`ui`)

### Bundled Third-Party Libraries & Tools
- `code/AL/` — OpenAL / EFX headers
- `code/SDL3/`, `code/curl-7.60.0/`, `code/freetype-2.9/`, `code/jpeg-8c/`, `code/libogg-1.3.3/`, `code/libvorbis-1.3.6/`, `code/opus-1.2.1/`, `code/opusfile-0.9/`, `code/zlib-1.2.11/`
- `code/libs/` — Prebuilt platform binaries (`linux32`, `linux64`, `macosx`, `win32`, `win64`)
- `code/tools/` — `lcc` & `asm` QVM/bytecode tools

## `tests/`
Standalone C unit tests (compile directly with `gcc ... -lm`):
- `tests/test_sofia_acoustics.c`
- `tests/test_sofia_ai.c`
- `tests/test_sofia_anim.c`
- `tests/test_sofia_fbo.c`
- `tests/test_sofia_latency.c`
- `tests/test_sofia_occlusion.c`
- `tests/test_sofia_reverb.c`
- `tests/test_sofia_stealth.c`
