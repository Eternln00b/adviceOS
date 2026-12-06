<p align="center">
  <img src="docs/splash.jpg" width="640" alt="Advice OS">
</p>

<h1 align="center">Advice OS</h1>

<p align="center">
  A bare metal Sega 8 and 16-bit emulator for the Raspberry Pi.<br>
  No Linux underneath: the Pi boots straight into your games.
</p>

---

Advice OS runs [PicoDrive](https://github.com/irixxxx/picodrive) (irixxxx's
fork) directly on the hardware, with
[Circle](https://github.com/rsta2/circle) and
[circle-stdlib](https://github.com/smuehlst/circle-stdlib), behind an
XMB-style front end (as in RetroArch).

**Advice OS is the base of my bare metal emulation projects.** The kernel,
video through the GPU, sound on its own core, background box art loading,
the boot screen and the complete power-off were all built here first. The
other systems, such as Next SF-Box for the Super Nintendo, reuse them.

- **Consoles**: Mega Drive / Genesis, Master System, Game Gear, Mega CD,
  SG-1000 / SC-3000 (32X is disabled).
- **Video** through the GPU (VideoCore IV): full screen HDMI, adjustable
  aspect ratio, *sharp-bilinear* filter.
- **Boots** in a few seconds, **powers off** completely from the front end.
- Targets: **Raspberry Pi 3** (tested on a 3 B+), **Pi 2** and **Pi 1 /
  Zero** (untested), in 32-bit, each with a kernel built for its CPU. One SD
  card can serve them all: the firmware picks the right kernel.
- Runs alone on the SD card, or next to other systems with
  [emuBoot](#with-emuboot).

### Made for the VideoCore IV

Advice OS is designed for the Raspberry Pi models that are built around the
**VideoCore IV** GPU and use it fully: Pi 1, Zero, Zero W, Pi 2, Pi 3, 3+ and
Zero 2 W. Video goes straight through the VideoCore IV (OpenGL ES 2 scaling,
filters, Dispmanx composition, vertical sync), with no Linux driver in
between. The Pi 4 and Pi 5 use a different GPU (VideoCore VI and VII) and
are not supported.

### Predictable emulation, low input lag

Advice OS is designed to reduce the chances of random emulator behaviour
and of input lag. There is no operating system in the background: no
services, no scheduler, nothing that can steal time from the emulator at
the wrong moment. Each job has its own place:

- the emulator runs on core 0 and can follow the screen's vertical sync, so
  every frame takes the same path;
- sound is handed to the sound device on core 1, so a busy frame doesn't
  cause crackling;
- box art is read and decoded on cores 2 and 3, away from the emulator;
- gamepads are read by PicoDrive on every emulated frame, and the picture
  goes to the screen at the next vertical sync.

## Screenshots

| | |
|---|---|
| ![Mega Drive games](docs/megadrive.jpg) | ![Mega Drive games](docs/megadrive-2.jpg) |
| One column per console, with Skraper media | Scrolling through the games |
| ![Master System](docs/mastersystem.jpg) | ![Game Gear](docs/gamegear.jpg) |
| Master System | Game Gear |
| ![Settings](docs/settings.jpg) | ![Information](docs/info.jpg) |
| Settings | System information |
| ![PicoDrive menu](docs/picodrive-menu.jpg) | ![Display options](docs/picodrive-display.jpg) |
| In-game PicoDrive menu (Select + Start) | Display options: scaler, aspect ratio, Vsync |
| ![Controls](docs/picodrive-controls.jpg) | |
| Controls | |

*The games in these screenshots are fictional, made up for this page. The
screenshots come from a PC test bench that runs the same front end code.*

## Contents

1. [Building](#building)
2. [Preparing the SD card](#preparing-the-sd-card)
3. [With emuBoot](#with-emuboot)
4. [Using it](#using-it)
5. [Games, names and box art](#games-names-and-box-art)
6. [Display settings](#display-settings)
7. [config.txt and cmdline.txt](#configtxt-and-cmdlinetxt)
8. [How it works](#how-it-works)
9. [Troubleshooting](#troubleshooting)
10. [Repository layout](#repository-layout)
11. [Credits](#credits)

## Building

Requirements (Debian): `arm-none-eabi-gcc`, `make`, `git`, `texinfo`, and a
native `gcc`/`g++` (for the Cyclone generator).

```sh
git clone <repository-url>    # no --recursive: setup.sh only fetches what it needs
cd adviceOS
./setup.sh                    # asks for the action and the Pi model
```

Without options, it asks for the action (build; clean the objects and the
kernel; clean everything, including the built circle-stdlib, about 400 MB
per model), the Pi model and, for a build, the output folder (`AdviceOS` by
default).

With options, it asks nothing (except the model, if missing):

| Option | Effect |
|---|---|
| `-m N`, `--model N` | Model: `1` (Pi 1, Zero, Zero W), `2` (Pi 2), `3` (Pi 3, 3+, Zero 2 W), `all` (cleaning only) |
| `-a`, `--all` | All models (= `-m all`) |
| `-b`, `--build` | Build (default action); one model at a time |
| `-c`, `--clean` | Removes the objects and the kernel |
| `-d`, `--distclean` | `--clean` plus the built circle-stdlib; with all models, also PicoDrive's generated files (Cyclone, offsets) |
| `-e` | Build for an emuBoot card (see [With emuBoot](#with-emuboot)) |
| `-o NAME`, `--output NAME` | Folder ready for the SD card (default: `AdviceOS`, in the repository; an absolute path works too) |
| `-h`, `--help` | Help |

Examples: `./setup.sh -m 3`, `./setup.sh -m 1 -c`, `./setup.sh -a -d`,
`./setup.sh -m 2 -o MyOS`.

`setup.sh` does everything, and skips what is already done:

1. clones the useful submodules (Circle, newlib, hostap, PicoDrive and its
   own) and skips the others (lvgl, mbedtls, json...);
2. applies the 4 patches in `patches/` to PicoDrive;
3. for the chosen model:
   - copies circle-stdlib to `build/piN/`, configures it (the model's CPU,
     16 MB kernel at most, multi-core) and builds it;
   - builds Circle's vc4 addon (GPU);
   - builds PicoDrive and the front end, with the objects in
     `build/piN/obj/`.

One model at a time. The kernel produced in `src/` depends on the model:

| Kernel | Models | CPU (build options) |
|---|---|---|
| `kernel.img` | Pi 1, Zero, Zero W | ARM1176 (ARMv6), single core |
| `kernel7.img` | Pi 2 | Cortex-A7, NEON VFPv4 |
| `kernel8-32.img` | Pi 3, Pi 3+, Zero 2 W | Cortex-A53, NEON ARMv8 |

Models can be built one after the other: each keeps its own `build/piN/`
folder, and one SD card can hold several kernels (the firmware picks the
one for the Pi it boots on). The `circle-stdlib/` submodule stays
untouched: it is only the source for the copies. Each copy is about 400 MB
(ignored by the repository's `.gitignore`). A copy is redone if the
submodule changes version, and rebuilt if the configuration changes or if
the project folder is moved (Circle's configuration holds absolute paths).

Building by hand (after a first `./setup.sh` for that model):
`make -C src RASPPI=1`, `RASPPI=2` or `RASPPI=3`.

Pi 1: Cyclone (the 68000 core in assembly) is generated without the ARMv6T2
instructions, which the ARM1176 lacks. Sound and box art run on the single
core.

File access diagnostics: `make TRACE_IO=1 RASPPI=3` in `src/`.

## Preparing the SD card

After each build, `setup.sh` fills the `AdviceOS/` folder (or the one given
with `-o`) with everything needed at the root of the SD card: the contents
of `boot/`, the kernel, `frontend/` and empty `roms/` folders. Just copy its
**contents** to a FAT32 partition. Building several models into the same
folder puts several kernels there (the firmware picks the right one);
`--clean` removes the model's kernel. The repository's `.gitignore` ignores
`AdviceOS/` (add the name given to `-o` if you use another one).

If `bootcode.bin`, `start.elf` or `fixup.dat` are missing from `boot/`, the
script says so. They come from the
[raspberrypi/firmware](https://github.com/raspberrypi/firmware) repository.

The root of the SD card:

```
bootcode.bin, start.elf, fixup.dat   Pi firmware, in boot/ (from the
                                     raspberrypi/firmware repository; the same for Pi 1, 2, 3)
kernel.img, kernel7.img or           the built kernel (src/): Pi 1, Pi 2 or Pi 3
  kernel8-32.img
config.txt, cmdline.txt              the repository's boot/ folder
frontend/                            the repository's sdcard/frontend/ folder
picodrive/                           settings and saves (created automatically)
roms/megadrive/                      one folder per console (see below)
roms/gamegear/
...
```

This is the layout when Advice OS is alone on the card. With other systems
(emuBoot), everything goes into `os/AdviceOS/`: see
[With emuBoot](#with-emuboot).

By hand: copy the **contents** of `sdcard/` (the `frontend/` folder), not
`sdcard/` itself.

## With emuBoot

emuBoot (a separate repository) is a system selector: the Pi boots into it
and starts the chosen system. `setup.sh` prepares the card in one of two
ways:

- **this system alone** (choice 1, the default): everything goes at the
  root of the card, with the classic layout (firmware, `config.txt`, kernel,
  `frontend/`, `roms/`);
- **with other systems** (choice 2, or `./setup.sh -m 3 -e`): the kernel is
  built to look for its data in `/os/AdviceOS/` (`EMUBOOT=1`,
  `src/os_paths.h`). The `AdviceOS-emuBoot/` folder then only holds what
  this system adds to an emuBoot card:

```
os/AdviceOS/kernel8-32.img     the kernel (kernel7.img on Pi 2, kernel.img on Pi 1)
os/AdviceOS/os.cfg             description for emuBoot (emuboot/os.cfg + build date)
os/AdviceOS/frontend/          the theme
os/AdviceOS/picodrive/         settings and saves (created automatically)
roms/...                       the game folders
```

Copy its contents to the root of a card that already holds emuBoot. There
is no `config.txt`, `cmdline.txt` or firmware: emuBoot's are shared by all
systems. Several systems can target the same folder with `-o` (an absolute
path), to prepare the whole card in one go.

## Using it

| Where | Button | Action |
|---|---|---|
| Front end | Left / Right | Change column |
| Front end | Up / Down | Change entry |
| Front end | LB / RB | 10 entries at once |
| Front end | A or Start | Start the game, confirm |
| In game | Select + Start | PicoDrive menu (save states, options) |
| PicoDrive menu | *Exit* | Back to the front end |

Front end columns:

- **Settings**: PicoDrive options (display, sound, gamepads...),
  `gamelist.xml` on/off, refresh the game list, restart, power off;
- **Information**: system name and version (Advice OS), model, CPU, CPU,
  GPU and SDRAM clocks, temperature, memory (ARM / GPU), resolution,
  emulator version;
- **one column per console** that has games.

Gamepad mapping is set in *PicoDrive options* → *Controls*, and saved in
`/picodrive/` (`/os/AdviceOS/picodrive/` with emuBoot). By default: Mega
Drive layout on an Xbox-style pad, or SNES-style for generic pads.

At boot, the `/frontend/splash.png` screen appears as soon as the SD card is
read, until the front end shows up. At power-off, a "Shutdown" screen.

*Power off* stops the Pi completely, like `poweroff` on Linux
(CPU stopped, HDMI off). The red LED stays on: a Pi 3 can't cut its own
power. Connecting GPIO3 (pin 5) to ground restarts it (power button).

At each boot, the front end opens on the first column (Settings), first
entry. When you come back from a game, it stays on that game.
`/frontend/frontend.cfg` only keeps the `gamelist.xml` setting.

The system name and version shown in *Information* are set in
`src/pd_circle.h` (`OS_NAME`, `OS_VERSION`).

## Games, names and box art

| Console | Folder under `/roms/` | Also accepted | Extensions |
|---|---|---|---|
| Mega Drive | `megadrive` | `genesis` | `.md .bin .gen .smd .zip` |
| Master System | `mastersystem` | | `.sms .zip` |
| Game Gear | `gamegear` | | `.gg .zip` |
| Mega CD | `segacd` | `megacd` | `.cue .chd .iso` (+ BIOS) |
| SG-1000 / SC-3000 | `sg-1000` | `sg1000` | `.sg .sc .zip` |

These are EmulationStation's folder names (the ones Skraper uses), in any
case. A console without games has no column.

### Scraped games

Names and box art come from the **`gamelist.xml`** of each folder, in the
EmulationStation format that scrapers such as Skraper, Batocera or Recalbox
write. The scraper's name (`<name>`) replaces the file name on screen. The
image comes from `<image>`, or from `<thumbnail>` when there is no
`<image>`.

<p align="center">
  <img src="docs/skraper-mix.jpg" width="420" alt="Skraper mix: screenshot, box and logo">
  <br><em>A Skraper "mix" image: screenshot, box and logo in one picture</em>
</p>

### Scraping with Skraper

1. Download [Skraper](https://www.skraper.net/) (Windows, or Linux and
   macOS with Mono) and create a free
   [ScreenScraper](https://www.screenscraper.fr/) account.
2. Copy your games to a folder on your PC (or put the SD card in the PC),
   with the same layout as on the card: `roms/megadrive/`,
   `roms/mastersystem/`...
3. In Skraper, choose the **EmulationStation** front end, then add each
   console with its `roms/<console>/` folder.
4. In the media settings, set the main image to a **mix** (for example
   *Mix V1* or *Mix RBV2*) or to a **2D box**, in **PNG**. Keep the media in
   `./media/` and the `gamelist.xml` in each game folder.
5. Start scraping, then copy the `roms/` folders (with `gamelist.xml` and
   `media/`) to the SD card.

### Without a scraper

Without a `gamelist.xml`, the front end looks for these files, for
`Game (USA).md`:

```
media/box2dfront/Game (USA).png    media/images/Game (USA).png
images/Game (USA).png              images/Game (USA)-image.png
boxart/Game (USA).png              Named_Boxarts/Game (USA).png
```

**PNG** images only (no JPG). 768 pixels high at most is recommended:
larger images are downscaled when loaded, so they take longer to appear.

## Display settings

In *PicoDrive options* → *Display options*:

| Setting | Values |
|---|---|
| *Aspect ratio* | `game` (4:3, 10:9 for the Game Gear), `4:3`, `16:9`, `full` (the whole screen) |
| *Scaler type* | `nearest` (sharp pixels, integer height), `sharp` (sharp-bilinear: sharp at any size, the right choice in 16:9 or `full`), `bilinear` (smooth) |
| *Vsync* | Wait for the screen's vertical sync (without it there is no tearing either; PicoDrive keeps the speed with its own clock) |

Scaling is always `hardware`, through the GPU: the picture arrives at its
native size and the GPU scales it up. On composite (720x480 or 720x576), the
screen is treated as 4:3. PicoDrive's menu stays in 4:3, with sharp pixels.

If the picture overflows on a TV, turn off its overscan ("Just Scan",
"Screen Fit", "1:1"), or else use `overscan_left/right/top/bottom` in
`config.txt`.

## config.txt and cmdline.txt

`config.txt` (required):

```
arm_64bit=0              # 32-bit
gpu_mem=128              # GPU memory (1080p surface, textures)
[pi1]
kernel=kernel.img        # one kernel per CPU
[pi0]
kernel=kernel.img        # Zero, Zero W
[pi2]
kernel=kernel7.img
[pi3]
kernel=kernel8-32.img    # the firmware doesn't load it by itself
[pi02]
kernel=kernel8-32.img    # Zero 2 W: same CPU as the Pi 3
[all]
```

Useful: `hdmi_drive=2` (forces HDMI sound on screens seen as DVI). The clock
settings (`arm_freq`, `gpu_freq`, `sdram_freq`) show in the *Information*
column. Beware: `force_turbo=1` combined with `over_voltage` permanently
sets the Pi's warranty bit, and overclocking heats up the Pi (a heatsink is
recommended).

`cmdline.txt` (a single line):

| Option | Effect |
|---|---|
| `logdev=ttyS1` | Messages on the serial port (normal) |
| `logdev=tty1` | Messages on screen (diagnostics); the GPU picture shrinks to the top right corner |
| `gpu=0` | No GPU: software video, PicoDrive's menu instead of the front end |
| `snddevice=sndpwm` | Sound on the jack output instead of HDMI |
| `width=... height=...` | Size of the simple framebuffer (boot screen, no-GPU mode). Without it: the screen's resolution (640x480 in diagnostics mode) |

## How it works

- **A single program** (`kernel.img`, `kernel7.img` or `kernel8-32.img`):
  Circle kernel, PicoDrive and front end. No operating system; Circle
  provides the drivers (USB, SD card, sound, GPU through VCHIQ).
- **Video**: PicoDrive draws the game picture in software (RGB565). The GPU
  receives it as a texture and scales it up (OpenGL ES 2, sharp-bilinear
  shader), then composes it on screen (Dispmanx).
- **Cores** (Pi 2 / 3, Circle built with `ARM_ALLOW_MULTI_CORE`):

  | Core | Role |
  |---|---|
  | 0 | Emulation, front end, menus, sending pictures to the GPU, gamepads, SD card |
  | 1 | Sound: hands the emulator's samples to the sound device |
  | 2 | Box art of the selected game: reading and decoding the PNG |
  | 3 | Preloading neighbouring box art (next and previous game, +2 in the scrolling direction) |

  The front end keeps the last 6 box art images ready on the GPU: when
  scrolling, the next game's image is usually already there. Cores 1 to 3
  sleep (WFE) when they have nothing to do. Everything that touches the GPU
  stays on core 0 (VCHIQ depends on Circle's scheduler, which only runs
  there). On a Pi 1, everything runs on the single core.

## Troubleshooting

| Symptom | Likely cause |
|---|---|
| Rainbow screen, nothing boots | The model's kernel is missing from the SD card or from `config.txt` (`kernel.img`: Pi 1, `kernel7.img`: Pi 2, `kernel8-32.img`: Pi 3), or the kernel is too big (`--kernel-max-size`) |
| Screen stuck on one colour | Red: serial/timer; orange: SD card; yellow: USB; green: console; blue: GPU (try `gpu=0`) |
| PicoDrive's menu instead of the front end | `/frontend/font.ttf` not found (the reason shows for 2 s at the bottom of the menu) |
| Black screen | Set `logdev=tty1` and read the last messages |
| `Data abort` on screen | Crash: translate the `PC` and `LR` addresses with `arm-none-eabi-addr2line -f -C -e src/kernel8-32.elf <address>` (`kernel7.elf` on Pi 2, `kernel.elf` on Pi 1) |
| No sound on a screen | `hdmi_drive=2`, or a screen without speakers (try `snddevice=sndpwm`) |
| Missing box art | JPG image, or wrong `<image>` path in `gamelist.xml` |

## Repository layout

| Path | Contents |
|---|---|
| `circle-stdlib/` | Submodule: Circle + C library (newlib), source only |
| `build/pi1/`, `build/pi2/`, `build/pi3/` | Created by `setup.sh`: built circle-stdlib and objects, per model (ignored by git) |
| `picodrive/` | Submodule: PicoDrive (irixxxx), unmodified in the repository |
| `patches/` | The 4 changes to PicoDrive for Circle (applied by `setup.sh`) |
| `src/kernel.cpp` | Circle kernel: boot, gamepads, sound, GPU, hardware information, power-off |
| `src/plat_circle.c`, `in_circle.c`, `sndout_circle.c` | Circle platform for PicoDrive (video, input, sound) |
| `src/vc4_video.c` | Game video through the GPU |
| `src/fe_main.c` | Main loop: front end, game, PicoDrive menu |
| `src/frontend.c` | The XMB front end |
| `src/ui.c` | 2D drawing through the GPU for the front end (PNG, text) |
| `src/bgload.c` | Box art loaded in the background (core 2) and preloaded (core 3) |
| `src/splash.c` | Boot screen |
| `src/os_paths.h` | Folders on the card: classic, or `/os/AdviceOS/` for emuBoot (`EMUBOOT=1`) |
| `src/sound_core.cpp` | Secondary cores: sound (core 1), box art (cores 2 and 3) |
| `src/circle_menu.c` | Circle-specific menu entries (aspect ratio, filter, Vsync) |
| `src/stb/` | stb_image and stb_truetype |
| `sdcard/frontend/` | Font, background and icons (RetroArch's Systematic theme), to copy to the SD card |
| `emuboot/os.cfg` | Description for the emuBoot selector (copied to `os/AdviceOS/`) |
| `boot/` | `config.txt` and `cmdline.txt` |
| `docs/` | Images for this README |

## Credits

PicoDrive (notaz, irixxxx and contributors), Cyclone 68000 and DrZ80 (Dave,
notaz, Reesy), Circle (Rene Stange), circle-stdlib (Stephan Mühlstrasser and
contributors), stb_image and stb_truetype (Sean Barrett, public domain).
Icons: RetroArch's Systematic theme (libretro, CC-BY 4.0 licence); font: M+
FONTS. Details of the front end files: `sdcard/frontend/CREDITS.txt`.
