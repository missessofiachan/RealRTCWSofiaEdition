# RealRTCW — Sofia Edition

**RealRTCW — Sofia Edition** is a modular, native-Linux and tactical-AI fork of **RealRTCW**, a community-driven single-player overhaul for **Return to Castle Wolfenstein** built on **iortcw** and **rtcw-sp**.

Sofia Edition modernizes the engine core with **Quake3e** improvements, adds an immutable-OS-friendly native Linux toolchain, and overhauls stealth, combat AI, and world-space navigation—while staying true to the classic RTCW experience.

> **Documentation:** See [SOFIA_CVARS.md](docs/SOFIA_CVARS.md) for console commands, [SOFIA_EDITION_PORTING_GUIDE.md](docs/SOFIA_EDITION_PORTING_GUIDE.md) for architecture and porting details, [PROJECT_STRUCTURE.md](docs/PROJECT_STRUCTURE.md) for the repository layout, and [UPSTREAM_MERGE_TOUCHPOINTS.md](docs/UPSTREAM_MERGE_TOUCHPOINTS.md) for non-Sofia files touched for upstream merges.

---

## 🚀 Sofia Edition Highlights

### Engine & Core (`qcommon` & Platform)
- **Microsecond Frame Pacing, Mouse Coalescing & P-Core Affinity:** Hybrid `CLOCK_MONOTONIC` + `nanosleep` frame pacing (`com_sofiaFramePacing`), fractional `SDL_EVENT_MOUSE_MOTION` coalescing (`sdl_input.c`), `com_affinityMask` (`auto` Linux P-core pinning via `cpu_capacity`/`cpuinfo_max_freq` or manual bitmask), `sqrtf`/`fabsf` math fast-paths (`q_math.c`), raised `.pk3` hash/directory limits (`files.c`: `MAX_FILEHASH_SIZE 4096`, `MAX_FOUND_FILES 0x4000`, `pk3cache.dat` via `fs_pk3Cache`), and **OpenGL Renderer Upgrades** (**Merged Lightmap Atlases** `r_mergeLightmaps` + **Static World VBO Caching** `r_vbo` + **Offscreen HDR/MSAA FBO Pipeline** `r_sofiaFbo`, `r_hdr`, `r_sofiaBloom`) while preserving full RTCW `qcommon` savegame, collision, and module compatibility.
- **Portable Native Linux Build (`build.sh`):** Immutable-OS-friendly build pipeline (`Bazzite` / `Distrobox`), linking with `mold` and statically linked `mimalloc`, compiled with `-O3 -march=native -flto=auto`, `$ORIGIN/lib` RPATH bundling, and Wayland HiDPI 4K scaling.
- **Native Steam Workshop & Zero-SDK Steamshim:** Resolves Linux `steamapps/workshop/content/1379630` directly and launches via `./launcher # %command%` for native Steam Achievements and Rich Presence.
- **Visual Animation Smoothing (`cg_sofiaSmoothAnim`), Reflex Low-Latency Pipeline & Subtick Aim / Discord RPC:** Client-side smoothstep/smootherstep `backlerp` easing + `75ms` pose cross-fading, vendor-agnostic `GL_ARB_sync` + JIT pre-input sleep (`cl_sofiaLowLatency`, `cl_sofiaVrrAutoCap`, `cl_sofiaSpZeroLag`, `cl_sofiaLateLatch`), zero-smoothing attack-edge packet flush (`cl_subtickAim`), and non-blocking background `pthread` Discord Rich Presence (`cl_sofiaDiscordRPC`).

### Tactical AI & Stealth
- **Overhauled Stealth System:** Gradual suspicion (`-0.04/s` decay, `30s` re-entry), `1.5x` high-alert memory, BSP lightgrid shadow visibility (`R_LightForPoint`), crouch/speed/muzzle-flash visibility, surface-aware noise propagation, and balanced gunfire investigation (backed by standalone unit tests).
- **Combat Intelligence AI:** Suppression and pinning, `2s` radio alert delay, friendly-fire hold, snap retaliation, grenade/melee dodging, reload cover, door sense, inventory-gated flushing grenades, cover-to-cover bounding, dynamic squad slots, and coordinated Last Known Position (LKP) pack searches (Survival & campaign-safe), with automatic tactical-AI exemption for mindless/beast enemies and optional boss/super-soldier exemption (`g_sofiaExemptBosses`).
- **OpenAL EFX Sound Occlusion & HRTF:** 5-ray material-aware low-pass occlusion through world geometry and dynamic `SOLID_BMODEL` doors (`s_sofiaOcclusion`, `s_sofiaOcclusionStrength`, `s_sofiaOcclusionDoors`, `s_sofiaOcclusionDebug`) plus optional OpenAL Soft HRTF (`s_sofiaHRTF`).
- **OpenAL EFX Geometry Reverb:** 14-ray dome-probed continuous EAXREVERB (`s_sofiaReverb`, `s_sofiaReverbStrength`, `s_sofiaReverbDebug`) coupled with per-source occlusion sends and underwater damping.
- **OpenAL Soft Acoustics Suite:** Distance air absorption (`s_sofiaAirAbsorption`), doorway/corner diffraction (`s_sofiaDiffraction`), anti-repetition micro-variation (`s_sofiaMicroVar`), volumetric source radius (`s_sofiaSourceRadius`), output limiter (`s_sofiaLimiter`), and blast concussion ducking (`s_sofiaBlastDuck`).

### UX & Navigation
- **AAA World-Space Overlay:** Subtle pip-by-default, single-focus hover-to-reveal waypoints for Treasures, Secrets, Level Entry/Exit, and Named Objectives.

---

## ✨ Upstream RealRTCW Features

### Engine & Platform
- Full **iortcw** feature set, including proper widescreen support
- **SDL3** backend
- **Steam integration** via *Steamshim* (by Ryan C. Gordon): Achievements, Stats, Workshop, and Rich Presence
- **FFmpeg** video playback support
- Increased engine limits
- Custom **BSPC** and **BSPCUI** tools
- Foliage rendering system & atmospheric environmental effects
- Extended scripting functionality, automatic AI attribute system (`.aidefaults`), and expanded `.weap` file system

### Gameplay & Content
- Expanded weapon arsenal
- Survival game mode
- Restored console-port content and features
- Modular HUD system

### Usability & Quality of Life
- Subtitles support & weapon wheel
- Improved localization system
- Enhanced controller/gamepad support with aim assist
- `.pk3` gating via CVARs
- Numerous bug fixes and general QoL improvements

---

## 📄 Original README

The original id Software README that accompanied the RTCW source release is preserved as **`README.txt`** and can be found in the source tree for both the SP and MP codebases.

---

## 📦 Upstream Availability

- **ModDB:** https://www.moddb.com/mods/realrtcw-realism-mod
- **Steam:** https://store.steampowered.com/app/1379630/RealRTCW/
- **GOG:** https://www.gog.com/en/game/realrtcw

---

## 🐧 Linux Packages (Upstream)

- **Arch Linux (AUR)** – maintained by *M0Rf30*  
  https://aur.archlinux.org/packages/realrtcw/
- **openSUSE**  
  https://build.opensuse.org/package/show/games/realrtcw
  