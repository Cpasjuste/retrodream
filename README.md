<div align="center">

# 🌀 RetroDream

**A game launcher and file manager for the SEGA Dreamcast**

[![Latest release](https://img.shields.io/github/v/release/Cpasjuste/retrodream?style=for-the-badge&color=ff2d95&label=release)](https://github.com/Cpasjuste/retrodream/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/Cpasjuste/retrodream/total?style=for-the-badge&color=00e5ff)](https://github.com/Cpasjuste/retrodream/releases)
![Platform](https://img.shields.io/badge/platform-Dreamcast-ff8c00?style=for-the-badge)
![Powered by](https://img.shields.io/badge/powered%20by-DreamShell-8a2be2?style=for-the-badge)

<img src="data/res/demo.gif" width="480" alt="RetroDream starting, then browsing the games with box art and video previews"/>

</div>

RetroDream lists the games of your **hard drive** (G1 IDE/ATA) or **SD card**, and starts them. Games on the hard drive use its own [virtual GD-ROM](#virtual-gd-rom), without any settings, and the ones on the SD card use the [DreamShell](https://github.com/DC-SWAT/DreamShell) ISO loader. You can use it instead of DreamShell's own interface: both share the same game settings.

| | |
|:---:|:---:|
| <img src="data/res/screen1.png" width="400" alt="Game list, with the box art and video of the selected game"/><br>Box art and video | <img src="data/res/attract.gif" width="400" alt="Attract mode"/><br>Attract mode |
| <img src="data/res/screen2.png" width="400" alt="Game options"/><br>Game options (DreamShell loader) | <img src="data/res/screen3.png" width="400" alt="RetroDream options"/><br>RetroDream options |

**Contents:** [Features](#features) · [Installation](#-installation) · [Adding games](#-adding-games) · [Box art and videos](#-box-art-and-videos) · [Controls](#-controls) · [Virtual GD-ROM](#virtual-gd-rom) · [Game options](#game-options) · [RetroDream options](#retrodream-options) · [Backups and flashing](#-backups-and-flashing) · [Skins](#-skins) · [Serial file manager](#-serial-file-manager) · [Building](#-building)

## Features

**Games**
- Starts GDI, CDI and ISO images from a hard drive or SD card, and original discs from the GD-ROM drive
- [Virtual GD-ROM](#virtual-gd-rom): GDI, CDI and ISO games start from the hard drive without presets or settings, and the Atomiswave ports also from a CHD
- DreamShell loader for everything else, with settings for each game, compatible with DreamShell presets
- Box art and video previews
- Favorites and recently played games
- VMU saves on the drive, and in-game screenshots (DreamShell loader only)

**Interface**
- Animated 3D background that follows the console clock: dawn, sunset or night
- Attract mode: your box art flies by when nobody is playing
- Screen size, position and refresh rate (50/60 Hz) settings, to fit any TV
- Interface sounds, and the name of the selected game on the VMU screen
- Skins

**Tools**
- File manager: copy, paste and delete files, start homebrew programs (`.elf`, `.bin`)
- Console language, sound and region settings
- Backup and restore of the system settings and VMUs, and backup of the BIOS
- Original SEGA BIOS started from the RAM, without flashing anything
- File transfers from a computer, with a serial cable

## 📦 Installation

1. Download `retrodream-x.x.x_dreamcast.zip` from the [latest release](https://github.com/Cpasjuste/retrodream/releases/latest).
2. Extract it, and copy the **content** of the `retrodream` folder to the root of your hard drive or SD card.
3. Start your console with a DreamShell boot loader, or a BIOS which includes one, such as [DreamBoot](https://github.com/Cpasjuste/dreamboot). It loads `DS/DS_CORE.BIN`, which is RetroDream in this zip.

DreamShell is still there, as `DS/DS.BIN`: press **START** and choose `LAUNCH DS`. If you already use DreamShell and want to keep it as the default, don't replace your `DS/DS_CORE.BIN`, and start `RD/retrodream.bin` from DreamShell.

Your drive should look like this:

```
DS/                       DreamShell files: game loaders, firmwares, your game settings
GAMES/                    your games
RD/
├── retrodream.bin        RetroDream
├── retrodream.cfg        settings, created by RetroDream
├── medias/
│   ├── box-2D/           box art (.png)
│   └── video-normalized/ videos (.roq)
├── presets/              game presets of RetroDream, never modified
├── skins/                skins
├── screenshots/          screenshots of RetroDream
├── bios/                 DreamBoot BIOS files
└── flashroms/            original system settings of some consoles
```

Keep `DS` and `RD` on the same drive. If both an SD card and a hard drive have an `RD` folder, the SD card is used.

A bootable disc image (`retrodream-x.x.x.cdi`) is also available on the release page. When started from the disc, RetroDream saves its settings and the backups in the `RD` folder of your SD card or hard drive, if there is one.

## 🎮 Adding games

Put each game in its own folder, in `GAMES`:

```
GAMES/
├── Crazy Taxi/
│   ├── Crazy Taxi.gdi
│   ├── track01.bin
│   └── ...
└── Rez/
    └── Rez.cdi
```

- A folder with a `.gdi` file is shown as a game, and pressing **A** starts it.
- A folder with a `.cdi`, `.iso` or `.chd` file is shown as a game only if there is nothing else in it. Otherwise, open the folder and start the file itself.
- The label at the top right shows the format: `GDI`, `CDI`, `ISO`, `CHD`, or `OPT` for optimized GDI images (with a `track01.iso` file).

`GAMES` is only a suggestion: you can browse to any folder, and RetroDream remembers the last one you started a game from.

## 📺 Box art and videos

Box art and videos are optional. They go in `RD/medias`, and must have **the same name as the game image** (the `.gdi`, `.cdi`, `.iso` or `.chd` file, not its folder):

| Game image | `GAMES/Rez/Rez v1.003.gdi` |
|---|---|
| Box art | `RD/medias/box-2D/Rez v1.003.png` |
| Video | `RD/medias/video-normalized/Rez v1.003.roq` |

The box art shows up after half a second on a game, and the video after 3 seconds.

| | Box art | Video |
|---|---|---|
| Format | PNG | RoQ |
| Size | 256x256 or smaller is best | 256 pixels wide is best, width and height must be multiples of 16 |
| Other | | 30 fps, 22050 Hz sound |

To convert your own files, with [ImageMagick](https://imagemagick.org) and [FFmpeg](https://ffmpeg.org):

```bash
magick "cover.jpg" -resize 256x256 "Rez v1.003.png"
ffmpeg -i "video.mp4" -r 30 -vf "scale=256:-16" -ar 22050 -t 30 "Rez v1.003.roq"
```

`tools/sscrap-retrodream.ps1` is a Windows script which downloads and converts everything from [ScreenScraper](https://www.screenscraper.fr). It needs an account, and external programs which are not included (see the script).

## 👾 Controls

| Button | Action |
|:---:|---|
| **D-pad** | Up / down: move, left / right: previous / next page |
| **A** | Start the game or program, open the folder |
| **B** | Back |
| **X** | File options |
| **Y** | Game options |
| **L** / **R** | Previous / next letter |
| **START** | RetroDream options |
| **Y** + **L** + **R** | Save a screenshot in `RD/screenshots` |

**File options (X)** let you add or remove a favorite, browse a game folder, copy, paste and delete files, and back up a VMU. `FAVORITES` and `RECENT` are shown at the top of the list once they contain a game.

**Discs:** with a disc in the GD-ROM drive, `CD` appears at the root of the list. Open it to start the disc or browse it.

## Virtual GD-ROM

GDI, CDI and ISO games on the **hard drive** don't need any settings. Instead of adding a loader next to the game, RetroDream replaces the GD-ROM driver of the console by one which reads the image from the hard drive. The game uses it as if its disc was in the drive.

### Using it

- `HDD GAMES` in the [RetroDream options](#retrodream-options) selects how these games are started: `VIRTUAL GDROM` (default) or `DREAMSHELL`. The virtual GD-ROM doesn't read faster than a real GD-ROM drive, because a few games hang when their data comes too fast, but there are no seek times.
- **For one game only**: press **Y** on it and change `START WITH`. Your DreamShell settings are kept when a game goes back to the virtual GD-ROM.
- A game which already had your own settings before this option keeps the DreamShell loader, until you change `START WITH`.
- **Region free**: a game which doesn't support the region of your console sees a console of its own region. European games keep the TV standard of the console, except a few which only work in PAL or in NTSC.
- **ISO images** work for homebrew, and for games which only need their data track. An ISO has no CD music, and a game whose program is in another track can't start from it: use the GDI image.
- **CDI images** of DiscJuggler 2, 3 and 3.5 work, with their CD music. The ones with 2448 bytes sectors are not supported.
- **CHD images** only work for the Atomiswave ports (Metal Slug 6, Dolphin Blue...), from the hard drive. They are started directly, without being extracted, but the console has to decompress them: loading takes about twice as long as with a GDI image, and much longer in Maximum Speed (about 25 seconds before a race). They have no game options.
- **Custom BIOS:** a few homebrew CDI, like Xenocider, ask the console to check its whole BIOS. They need an original BIOS, or [DreamBoot](https://github.com/Cpasjuste/dreamboot) 1.3.1 or newer: with another one, the console locks the hard drive until it's turned off.
- The DreamShell loader is still used for the SD card, for the images which are not supported, when the hard drive doesn't support DMA, and when the files of a game are in too many pieces on the disk (copy the game again in this case). When it replaces the virtual GD-ROM, the reason is shown before the game starts.
- **Leaving a game:** press **A** + **B** + **X** + **Y** + **START**, as with a disc. Some games do it directly, others show their title screen first, where it has to be pressed again. With a [DreamBoot](https://github.com/Cpasjuste/dreamboot) BIOS, RetroDream then starts again. With another BIOS, the console restarts.
- Not available with the virtual GD-ROM: VMU images, the screenshot button and changing the disc of a game on several discs.

### How it works

**The problem.** Most games don't talk to the GD-ROM drive themselves. They ask a small driver, which the BIOS copies to the memory when the console starts: "read these sectors to this address", "play this track"... An image loader has to answer instead of it, and it must stay in memory with the game. The DreamShell loader needs about 26 KB, but there is no address which is free in all games. This is why it needs presets, with the address and the other settings of each game.

**The idea.** One place is free in all games: the one of the BIOS driver itself. The virtual GD-ROM is a new driver, written to fit in the same 11 KB, with the same entry points:

```
0x8c000000   BIOS variables and entry points
0x8c001000   GD-ROM driver of the BIOS  <-  replaced by the virtual GD-ROM
0x8c003b60   other BIOS functions
0x8c008000   IP.BIN
0x8c010000   the game
```

**When a game starts:**

1. RetroDream reads the `.gdi` file, and makes a table of the position of each track on the hard drive. An `.iso` only contains one track: its position on the disc is found with its directories. A `.cdi` contains all the tracks, and their list is at its end.
2. A temporary program clears the memory, and installs the driver with this table.
3. It loads the game from the image, then sets the timers, video, sound and region as the BIOS does after it started a disc.
4. It starts the game. Only the driver stays in the main memory.

**While you play:**

- **Data**: the driver finds the requested sectors with the table, and reads them from the hard drive with the same DMA channel and the same interrupts as the GD-ROM drive.
- **CD music**: the audio track is copied little by little to a part of the sound memory that the game doesn't use, and played by two channels of the sound chip.
- **Speed**: some games fail when they are loaded too fast (Expendable), so long loads are limited to about 2 MB/s (not for homebrew CDI and ISO images). Small reads are not slowed down, as if the drive had read them in advance.

**CHD images:** the data is compressed by blocks of 16 KB. The decompression needs 60 KB of memory, and no address is free in all the games: the driver uses the end of the memory, which the Atomiswave ports leave free (KenJu doesn't, it has another address). It works a little at each call of the game, while it waits for its data. The last small reads are kept in memory, for the games which read the same sectors again and again.

**Special cases**, handled automatically:

- Phantasy Star Online restores the driver of the BIOS when it starts: it gets the virtual GD-ROM instead.
- San Francisco Rush 2049 checks the code of the BIOS driver: this check is removed from the game in memory. The image is never modified.
- A few European games only work in PAL or in NTSC: they always start with the right one.

The sources are in `src/vgd`: `drv.c` and `cdda.h` are the driver (with `chd.h` and `chdlz.h` for the CHD images), `boot.c` is the temporary program, and `vgdload.c` makes the table.

## Game options

Press **Y** on a game to change how it starts. With the [virtual GD-ROM](#virtual-gd-rom), there is nothing else to set. The other options are only shown for the DreamShell loader: the defaults or the included preset are often enough, so only change something if the game doesn't work.

| Option | Description |
|---|---|
| `START WITH` | `VIRTUAL GDROM` or `DREAMSHELL`. Only for games on the hard drive, the ones on the SD card always use the DreamShell loader |
| `LOADER` | Version of the DreamShell loader, older ones are included for the games which need them |
| `BOOT` | Start the game directly, or through its `IP.BIN` (shows the SEGA license screen) |
| `MEMORY` | Where the loader is placed in memory. The first thing to try if a game doesn't start |
| `DMA` | Faster transfers |
| `ASYNC` | How much is read at a time while the game runs. Try other values if videos or sound stutter |
| `CDDA` | CD music, for the games which use it |
| `IRQ` | Lets the loader use interrupts, needed by some games |
| `VMU` | Save to a VMU file on the drive: `SHARED` between games, `PRIVATE` to this game, or `PRIVATE 1MB` (bigger, not supported by every game) |
| `SCREENSHOT` | Press **A** + **B** + **START** in the game to save a screenshot in `DS/home/screenshot` |
| `REGION` | Console region seen by the game |
| `FAST BOOT` | Don't show the loader's text on screen |
| `OS` | System used by the game, `AUTO` is fine |
| `RESET` (**X** button) | Delete your settings for this game, and go back to the included preset, the defaults and the `HDD GAMES` choice. VMU saves are kept |

- `SHARED` VMU saves are in `DS/home/vmu/vmu001.vmd`, and `PRIVATE` ones in a `vmu001.vmd` file next to the game.
- To leave a game, press **A** + **B** + **X** + **Y** + **START** twice: many games then go back to RetroDream.

### Preset files

The settings of a game are in a preset file. RetroDream uses the first one it finds:

1. **Yours**, in `DS/home/appdata/iso_loader/presets`: created when you change an option, and shared with DreamShell.
2. **The one included with RetroDream**, in `RD/presets`: never modified, so `RESET` can go back to it.
3. **The one built in DreamShell**, then the default settings. For these, RetroDream uses `0x8c000100` instead of DreamShell's usual `0x8c004000` address, which no longer works with most games.

The name of the file is shown under the options: `PRESET` is your own file, `RD PRESET` is the one in `RD/presets`, and `NOT SAVED` means the game has no file yet. A game which starts with the virtual GD-ROM doesn't need one.

> 📝 **Updating from 4.7.7 or older?** These versions also came with a copy of the included presets in `DS/home/appdata/iso_loader/presets`. RetroDream can take the old copies for your own settings, and then starts these games with the DreamShell loader instead of the virtual GD-ROM: delete this folder once. This also deletes your own settings, so keep the files of the games you changed yourself.

DreamShell's own ISO loader (`LAUNCH DS`) doesn't use `RD/presets`, only your files and its built-in presets.

## RetroDream options

Press **START** to open them.

| Option | Description |
|---|---|
| `LAUNCH DS` | Start DreamShell |
| `SYSTEM OPTIONS` | Language, stereo / mono and auto start settings of the console |
| `REGION CHANGER` | Country and video standard of the console |
| `SCREEN` | Size, position and refresh rate of the picture |
| `SKIN` | Choose a skin, only shown if there are several |
| `TIME OF DAY` | Sky of the background: dawn, sunset, night, or `AUTO` to follow the clock |
| `ATTRACT MODE` | Time without a button press before it starts, or `OFF` |
| `SOUNDS` | Interface sounds |
| `HDD GAMES` | How the games on the hard drive are started, see [Virtual GD-ROM](#virtual-gd-rom) |
| `BACKUP BIOS` | Save the BIOS and the flash memory to the drive |
| `STOCK BIOS` | Start an original SEGA BIOS |
| `SERIAL SERVER` | Manage the files from a computer. `ALWAYS ON`: see [Serial file manager](#-serial-file-manager) |
| `REBOOT` | Restart the console. If the hard drive is not found afterwards (BIOS other than DreamBoot), turn the console off and on |
| `CREDITS` | Credits |

`SYSTEM OPTIONS` and `REGION CHANGER` write to the console's flash memory: use their `BACKUP` option first.

**Stock BIOS:** choose a version with **LEFT** / **RIGHT**, then press **A**. It runs from the RAM: nothing is written to the console, and it also works without a GD-ROM drive. Hold **A** + **B** + **X** + **Y** + **START** to come back to RetroDream. Without a GD-ROM drive, the `Play` button of the BIOS starts RetroDream too. The BIOS files are in `DS/firmware/bios/sega`, and `RD/retrodream.bin` is needed to come back.

**Settings file:** some settings are only in `RD/retrodream.cfg`: `image_delay` and `video_delay` (time before the previews, in milliseconds), `image_path` and `video_path` (folders used in `RD/medias`), and `input_delay` (repeat speed of the buttons).

## 💾 Backups and flashing

| What | Back up | Restore: press **A** on the file |
|---|---|---|
| VMU | **X** on a VMU, in the `VMU` folder at the root | `RD/001.vmu`, `002.vmu`... |
| System options | `SYSTEM OPTIONS` > `BACKUP` | `RD/block1.rom` |
| Region | `REGION CHANGER` > `BACKUP` | `RD/system.rom` |
| BIOS and flash memory | `BACKUP BIOS` | `RD/dc_boot.bin` and `RD/dc_flash.bin`: backup only, for example for emulators |

Pressing **A** on a `.bios` file writes it to the BIOS chip, if your console has a writable one.

> ⚠️ **Writing a wrong file to the BIOS chip or the flash memory, or turning the console off while writing, can make it unusable.** RetroDream always asks before writing.

## 🎨 Skins

1. Copy `RD/skins/neon.cfg` to a new name, for example `RD/skins/my_skin.cfg`.
2. Edit it to change the layout, colors and effects. To replace the 3D background, set a background `image`, or `scene = 0` for a plain color.
3. Put your images (background, logo, buttons) in `RD/skins/my_skin/`. The original ones are used if some are missing.
4. Press **START**, choose your skin in `SKIN` with **LEFT** / **RIGHT**, and press **A**.

## 🔌 Serial file manager

With a serial cable (coder's cable), you can manage the files of the hard drive from a Linux computer. It's slow, about 140 KB/s, but handy for settings, skins, box art or a new version of RetroDream.

Press **START** and select `SERIAL SERVER`, then use `tools/rdserial.py`, which only needs Python 3:

```bash
tools/rdserial.py ls RD                     # list a folder, paths are relative to /ide
tools/rdserial.py get RD/retrodream.cfg     # download a file or a folder
tools/rdserial.py put my_skin.cfg RD/skins  # upload a file or a folder, existing files are replaced
tools/rdserial.py update retrodream.bin     # install a new version of RetroDream
tools/rdserial.py ui                        # graphical interface
```

To connect without opening this menu each time, set `SERIAL SERVER` to `ALWAYS ON` with **LEFT** / **RIGHT**: the server then starts by itself when a command is sent from the computer, and stops when it's done. RetroDream must be on screen, not a game.

There are also `cp`, `mv`, `rm`, `mkdir`, `stat`, `df`, `reboot` and `shell` commands: see `tools/rdserial.py --help`. Use `-p` or `RDSERIAL_PORT` if your serial port is not `/dev/ttyUSB0`.

**The graphical interface** shows your computer on the left and the Dreamcast on the right. Drag files from one side to the other to transfer them, and right click for more. It needs Tkinter (`python3-tk` on Debian and Ubuntu).

**Limits:** the server can't be used with an SD card, because the SD adapter uses the same port. File names can only contain ASCII and Cyrillic characters.

## 🔧 Building

RetroDream uses CMake and the [PacBrew](https://github.com/PacBrew/pacbrew-packages) Dreamcast toolchain (KallistiOS). You can also use its [docker image](https://github.com/PacBrew/pacbrew-image) (`cpasjuste/pacbrew`), which has everything needed.

```bash
git clone --recursive https://github.com/Cpasjuste/retrodream.git && cd retrodream
source /opt/pacbrew/dc/dc-env
cmake -G Ninja -B build -DPLATFORM_DREAMCAST=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build --target retrodream_dreamcast_release   # release zip
cmake --build build --target retrodream.cdi                 # bootable disc image
```

The DreamShell loaders and built-in presets are built from its sources (`src/ds`), and the virtual GD-ROM from `src/vgd`.

**Testing on the console:** `tools/rdserial.py run retrodream.elf` replaces a running RetroDream with your build, without installing it, and shows the debug console. Debug builds start the serial server by themselves. If RetroDream isn't running, the file is sent to dcload with `dc-tool-ser`.

## Thanks

- [SWAT](https://github.com/DC-SWAT), for all the work on [DreamShell](https://github.com/DC-SWAT/DreamShell) and for sharing its sources. A lot of ideas and code come from it.
- [DragonCity](http://dragoncity17.wordpress.com), for the ideas and testing.

<div align="center">

**Made with ❤️ for the Dreamcast. It's thinking.**

</div>
