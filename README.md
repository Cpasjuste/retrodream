<div align="center">

# 🌀 RetroDream

**A fast, good-looking game launcher and file manager for the SEGA Dreamcast**

[![Latest release](https://img.shields.io/github/v/release/Cpasjuste/retrodream?style=for-the-badge&color=ff2d95&label=release)](https://github.com/Cpasjuste/retrodream/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/Cpasjuste/retrodream/total?style=for-the-badge&color=00e5ff)](https://github.com/Cpasjuste/retrodream/releases)
![Platform](https://img.shields.io/badge/platform-Dreamcast-ff8c00?style=for-the-badge)
![Powered by](https://img.shields.io/badge/powered%20by-DreamShell-8a2be2?style=for-the-badge)

<img src="data/res/screen1.png" width="640" alt="RetroDream with the NEON skin"/>

*Browse your games, tweak them, launch them. That's it. That's the magic.* ✨

</div>

---

## 🎮 What is RetroDream?

RetroDream is a file manager and game loader for the SEGA Dreamcast. It finds the games on your **hard drive** (G1 IDE/ATA) or **SD card**, shows them in a clean, skinnable interface, and boots them with the [DreamShell](https://github.com/DC-SWAT/DreamShell) ISO loader.

Think of it as a friendly front-end for your Dreamcast library, and a cool alternative to [DreamShell](https://github.com/DC-SWAT/DreamShell)'s own interface.

| | |
|:---:|:---:|
| <img src="data/res/screen2.png" width="400" alt="Game options"/> | <img src="data/res/screen3.png" width="400" alt="RetroDream options"/> |
| **Game options**: per-game settings, shared with DreamShell | **Options**: skins, system options, region changer... |

### ✨ Features

- 📂 Browse your hard drive and SD card, copy, paste and delete files
- 🚀 Launch your games with the DreamShell ISO loaders (CDI, GDI, ISO...)
- 🖼️ Box art and ROQ video previews
- ⚙️ Per-game options, **100% compatible** with DreamShell presets
- 🎨 The synthwave **NEON** skin, with an animated 3D background, or make your own
- ⭐ Favorites and recently played games, at the top of the list
- 🚀 Warp speed game launch, animated startup, and a sky following the console clock (dawn, sunset or night)
- 🌃 Attract mode: when nobody is playing, your box arts fly through the valley
- 🔊 Interface sounds, and the selected game on the VMU screen
- 📺 Screen size, position and refresh rate (50/60 Hz) settings, to fit any CRT TV
- 💾 VMU emulation, screenshots, region, fast boot and more, per game
- 🌀 Start the original SEGA BIOS from the ram, without flashing anything: 2 MB dumps in `DS/firmware/bios/sega`, also works without a GD-ROM drive. Press **A+B+X+Y+START** to come back to RetroDream (needs `RD/retrodream.bin`)

---

## 📦 Installation

> **TL;DR**: unzip the release on your hard drive or SD card, then boot your console.

1. ⬇️ Download the latest `retrodream-x.x.x_dreamcast.zip` from the [releases page](https://github.com/Cpasjuste/retrodream/releases/latest).
2. 📁 Extract it to the root of your **hard drive** or **SD card**. You get:
   ```
   DS/      DreamShell, its ISO loaders and built-in presets
   RD/      RetroDream (retrodream.bin, config, skins, medias)
   GAMES/   put your games here
   ```
3. 🎮 Copy your games in `GAMES/`.
4. ▶️ Start RetroDream:
   - boot your console with the DreamShell boot loader: it starts `DS/DS_CORE.BIN`, which is RetroDream in the release zip, **or**
   - load `RD/retrodream.bin` from DreamShell.

   DreamShell itself is in `DS/DS.BIN`, use **LAUNCH DS** in the RetroDream options to start it.

A bootable disc image (`retrodream-x.x.x.cdi`) is also available on the releases page.

> 💡 RetroDream uses the DreamShell files in `DS/` (loaders, presets, preview images), so keep that folder on the same drive as your games.

---

## 🕹️ Controls

| Button | Action |
|:---:|---|
| **A** | Run game / enter directory |
| **B** | Back |
| **L** / **R** | Previous / next letter |
| **X** | File options (favorites, copy, paste, delete) |
| **Y** | Game options |
| **START** | RetroDream options (screen size, 50/60 Hz, time of day, attract mode, sounds, skins, DreamShell, region changer, bios backup, stock bios, reboot...) |
| **Y** + **L** + **R** | Take a screenshot |

---

## ⚙️ Game options (presets)

Press **Y** on a game to change how it boots: boot mode, memory, DMA, CDDA, IRQ, VMU, screenshot, region, fast boot, OS and loader.

- 🤝 Settings are saved as **DreamShell presets** in `DS/home/appdata/iso_loader/presets`, so RetroDream and DreamShell always use the same settings for a game.
- ↩️ `RESET` deletes your settings for a game, and goes back to the built-in preset or the defaults. VMU saves are kept.
- 📚 No preset for a game? The DreamShell **built-in presets** are used (community tested settings for a lot of games), or the DreamShell defaults.
- 💾 **VMU**:
  - `SHARED` uses `DS/home/vmu/vmu001.vmd` (created if needed),
  - `PRIVATE` creates a `vmu001.vmd` next to the game,
  - `PRIVATE 1MB` is a bigger VMU, not supported by every game.

> Presets from older versions (`DS/apps/iso_loader/presets`) are not used anymore: copy them to the new location if needed.

---

## 🎨 Skins

RetroDream comes with the **NEON** skin. Want your own look? 🖌️

1. Copy `RD/skins/neon.cfg` to a new name, for example `RD/skins/my_skin.cfg`.
2. Edit it: layout, colors and effects are all in there. Set a background `image` to replace the 3D scene, or `scene = 0` for a plain color.
3. Put your own images (background, logo, buttons) in `RD/skins/my_skin/`. Missing images fall back to the built-in ones.
4. Press **START**, highlight **SKIN**, choose **MY SKIN** with **LEFT** / **RIGHT** and press **A**.

---

## 🔌 Serial file manager

With a serial (coder's) cable, you can manage the files of the hard drive from a Linux computer. It's slow (about 140 KB/s at 1500000 bauds), but handy for configs, skins, box art or new builds.

1. Press **START** and select **SERIAL SERVER** (debug builds start it by themselves).
2. Use the client, it only needs Python 3:

```bash
tools/rdserial.py ls RD                    # paths are relative to /ide
tools/rdserial.py get RD/retrodream.cfg    # download a file or a folder
tools/rdserial.py put my_skin.cfg RD/skins # upload a file or a folder, existing files are replaced
tools/rdserial.py mv RD/a.cfg RD/b.cfg     # also: cp, mkdir, rm, stat, df, reboot
tools/rdserial.py shell                    # type several commands
tools/rdserial.py update retrodream.bin    # replace RD/retrodream.bin with a new version, then reboot
```

Prefer a graphical interface? `tools/rdserial.py ui` shows your computer on the left and the Dreamcast on the right (it needs Tkinter, `python3-tk` on Debian/Ubuntu):

- drag files from one side to the other to transfer them, on a folder to put them in it,
- on the same side, drag files on a folder to move them, or with **Ctrl** to copy them,
- right click for more: copy, paste, rename, delete, new folder,
- the debug console is shown at the bottom, and a new build can be started with **Run a build...**

Use `-p` or `RDSERIAL_PORT` if the serial port is not `/dev/ttyUSB0`.

- The SD card adapter uses the same port: the server can't be used with an SD card.
- File names are limited to ASCII and Cyrillic characters.

**For developers**: `tools/rdserial.py run retrodream.elf` replaces a running RetroDream with a new build, then shows the debug console (`console` shows it without uploading). If RetroDream is not running, the file is sent to dcload with `dc-tool-ser -n`: the console and file server of dc-tool are not used, so `/pc` is not available.

---

## 🛠️ Building

RetroDream uses CMake and the [PacBrew](https://github.com/PacBrew/pacbrew-packages) Dreamcast toolchain (KallistiOS 2.3, GCC 15).

```bash
git clone --recursive https://github.com/Cpasjuste/retrodream.git && cd retrodream
source /opt/pacbrew/dc/dc-env
cmake -G Ninja -B build -DPLATFORM_DREAMCAST=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build --target retrodream_dreamcast_release   # release zip
cmake --build build --target retrodream.cdi                  # bootable disc image
```

The DreamShell ISO loaders and built-in presets are built from the DreamShell sources (`src/ds`) as part of the build.

🐳 Don't want to install the toolchain? Use the [PacBrew docker image](https://github.com/PacBrew/pacbrew-image) (`cpasjuste/pacbrew`), which has everything needed, CDI tools included.

---

## 💖 Greetings

- A huge thanks to [SWAT](https://github.com/DC-SWAT) for all the work on [DreamShell](https://github.com/DC-SWAT/DreamShell), and for making its sources public. A lot of inspiration, ideas and code come from DreamShell. All my projects are open source: I like to share, and I like to see people sharing. Thanks mate! 🙏
- Another big thanks to [DragonCity](http://dragoncity17.wordpress.com) for all the ideas and testing, it was really helpful.

<div align="center">

**Made with ❤️ for the Dreamcast. It's thinking.** 🌀

</div>
