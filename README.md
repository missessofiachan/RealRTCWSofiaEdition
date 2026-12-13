# RealRTCW

**RealRTCW** is a community-driven single-player overhaul for **Return to Castle Wolfenstein**, built on top of the original **iortcw** and **rtcw-sp** source code.

The project focuses on modernizing the engine, expanding gameplay systems, and improving overall stability and quality of life—while staying true to the original RTCW experience.

---

## Sofia Edition Changes

> Modular native-Linux & tactical-AI fork of **RealRTCW**. See [SOFIA_CVARS.md](docs/SOFIA_CVARS.md) for console commands and [SOFIA_EDITION_PORTING_GUIDE.md](docs/SOFIA_EDITION_PORTING_GUIDE.md) for architecture & porting details.

- **Portable Native Linux Build (`build.sh`)**: Immutable-OS-friendly (`Bazzite` / `Distrobox` + `mold` + statically linked `mimalloc` + `-O3 -march=native -flto=auto` + `$ORIGIN/lib` RPATH bundling) + Wayland HiDPI 4K scaling.
- **Native Steam Workshop & Zero-SDK Steamshim**: Resolves Linux `steamapps/workshop/content/1379630` and launches via `./launcher # %command%` for native Steam Achievements & Rich Presence.
- **AAA World-Space Overlay**: Subtle pip-by-default, single-focus hover-to-reveal waypoints for Treasures, Secrets, Level Entry/Exit, and Named Objectives.
- **Stealth**: Gradual suspicion (`-0.04/s` decay, `30s` re-entry), `1.5x` high-alert memory, crouch/speed/muzzle-flash visibility, surface-aware noise, and balanced gunfire investigation (with standalone unit tests).
- **Combat Intelligence AI**: Suppression & pinning, `2s` radio alert delay, friendly-fire hold, snap retaliation, grenade/melee dodge, reload cover, door sense, inventory-gated flushing grenades, cover-to-cover bounding, dynamic squad slots, and coordinated LKP pack search (Survival & campaign-safe).
- **Subtick Aim & Off-Thread Discord RPC**: Zero-smoothing attack-edge packet flush (`cl_subtickAim`) and non-blocking background `pthread` Discord Rich Presence (`cl_sofiaDiscordRPC`).

## ✨ Features

### Engine & Platform
- Full **iortcw feature set**, including proper widescreen support
- SDL3 backend
- **Steam integration** via *Steamshim* (by Ryan C. Gordon)
- Steam Achievements and Steam Stats support
- Steam Workshop Integration
- Steam Rich Presence support
- **FFmpeg** video playback support  
- Increased engine limits  
- Custom **BSPC** and **BSPCUI** tools
- Foliage rendering system
- Atmospheric environmental effects
- Extended scripting functionality
- Automatic AI attribute system (`.aidefaults`)   
- Expanded `.weap` file system    

### Gameplay & Content
- Expanded weapon arsenal  
- Survival game mode
- Restored console ports content and features
- Modular HUD system

### Usability & Quality of Life
- Subtitles support
- Weapon wheel
- Improved localization system  
- Enhanced controller/gamepad support
- Aim assist for gamepads
- `.pk3` gating via CVARs  
- Numerous bug fixes and general QoL improvements  

---

## 📄 Original README

The original id Software README that accompanied the RTCW source release is preserved as **`README.txt`** and can be found in the source tree for both the SP and MP codebases.

---

## 📦 Availability

- **ModDB**  
  https://www.moddb.com/mods/realrtcw-realism-mod

- **Steam**  
  https://store.steampowered.com/app/1379630/RealRTCW/

- **GOG**  
  https://www.gog.com/en/game/realrtcw

---

## 🐧 Linux Packages

- **Arch Linux (AUR)** – maintained by *M0Rf30*  
  https://aur.archlinux.org/packages/realrtcw/

- **openSUSE**  
  https://build.opensuse.org/package/show/games/realrtcw
