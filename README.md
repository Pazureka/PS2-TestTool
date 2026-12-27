# PS2 TestTool

Diagnostic tool for the PlayStation 2. It checks the picture, sound, controllers, accessories, 
memory cards, and shows what the console reports about itself.

<img src="docs/menu.png" alt="Main menu" width="560">

## Screenshots

<table>
<tr>
<td align="center"><img src="docs/geometry.png" alt="Geometry" width="270"><br>Geometry</td>
<td align="center"><img src="docs/colour-bars.png" alt="Colour bars" width="270"><br>Colour bars</td>
<td align="center"><img src="docs/gamma.png" alt="Gamma" width="270"><br>Gamma</td>
</tr>
<tr>
<td align="center"><img src="docs/video.png" alt="Video tests" width="270"><br>Video tests</td>
<td align="center"><img src="docs/sound.png" alt="Sound" width="270"><br>Sound</td>
<td align="center"><img src="docs/console-info.png" alt="Console info" width="270"><br>Console info</td>
</tr>
<tr>
<td align="center"><img src="docs/buttons.png" alt="Buttons" width="270"><br>Buttons</td>
<td align="center"><img src="docs/sticks.png" alt="Analog sticks" width="270"><br>Analog sticks</td>
<td align="center"><img src="docs/taiko.png" alt="Taiko drum" width="270"><br>Taiko drum</td>
</tr>
<tr>
<td align="center"><img src="docs/light-gun.png" alt="Light gun" width="270"><br>Light gun</td>
<td align="center"><img src="docs/eyetoy.png" alt="EyeToy" width="270"><br>EyeToy</td>
<td align="center"><img src="docs/buzz.png" alt="Buzz! buzzers" width="270"><br>Buzz! buzzers</td>
</tr>
<tr>
<td align="center"><img src="docs/singstar.png" alt="SingStar microphones" width="270"><br>SingStar microphones</td>
<td align="center"><img src="docs/memory-cards.png" alt="Memory cards" width="270"><br>Memory cards</td>
</tr>
</table>

*Taken in an emulator with simulated devices.*

## Features

**Video**
- 12 test pictures: geometry, screen edges (overscan), colour bars, colour fades, grey steps, black and white
  level, gamma, solid colours, sharpness, finest detail, convergence, movement
- 6 signals: NTSC 480i and 240p, PAL 576i and 288p, 480p, 1080i
- 480p and 1080i go back to the normal picture after 10 seconds unless you confirm that you can see them

**Sound**
- Left, right, both, taking turns, and both with one side reversed (finds swapped speaker wires)
- Tones at 60, 440, 1000 and 10000 Hz, a sweep from 20 to 20000 Hz, and noise

**Console info**
- Model, region, ROM version and date, clock, disc in the drive, console ID and i.LINK ID
- Versions of the browser, PlayStation driver, DVD player and drive controller
- Processor and graphics chip revisions, memory sizes
- Current signal, picture size, measured refresh rate, and the console's picture, sound, language and time settings

**Controllers**
- Live view of all 16 buttons, with a counter of how many you have tested
- Name and press count of the last button, to spot buttons that double-press
- Pressure of the 12 pressure-sensitive buttons (0-255), with the hardest press marked
- Rumble test for both motors; the strong one follows how hard you press L2
- Detects the controller type in both ports and shows whichever one you are using

**Analog sticks**
- Round plots showing the full range each stick reached
- Circularity and average error in percent, measured in 72 directions
- Furthest reach, live distance from centre, and worst drift at rest

**Taiko drum (TaTaCon)**
- Hits per zone (left/right rim and face) and longest contact time
- Time between hits, fastest roll, and a count of double triggers

**Light guns**
- GunCon (controller port) and GunCon 2 (USB)
- Live aim, numbered shots, distance to the nearest target, all buttons
- Two-shot calibration, and a warning when the gun sees no light

**EyeToy**
- Live 320x240 picture with pictures per second, picture size, lost and damaged pictures
- USB product ID, image sensor type, and camera light on/off

**Buzz! buzzers**
- Wired (wireless not tested), up to two sets (8 players)
- All 20 buttons of a set, press counts, who buzzed first, and a light test

**SingStar and USB microphones**
- Both SingStar microphones at once, or any standard 16-bit USB microphone
- Live waveform, level, background noise, overload count, and pitch with the note name
- Optional sound on the TV, so you can hear the microphones

**Memory cards**
- Both slots, updated when you insert or remove a card
- Size in MB, and whether the card is formatted
- MagicGate test: the console's own check, then an encryption test on the card
- Reads the first and last page to confirm they work; never writes to a card

## Hardware status

| Device | Status |
|---|---|
| GunCon | tested on real hardware |
| Taiko drum | tested on real hardware |
| EyeToy | tested on real hardware |
| Memory cards | original Sony PS2 card and PSxMemCard Gen2 tested; third-party PS1 cards are not found |
| Buzz!, SingStar | tested on real hardware |
| Video, Sound and Console info sections | tested on real hardware |
| Pressure, rumble | tested on real hardware |

## Running

Copy `PS2TESTTOOL.ELF` to a FAT32 USB stick and start it with uLaunchELF.
On a console you need a way to start homebrew, such as FreeMcBoot or a modchip.

Light guns need a CRT TV and their yellow composite video plug connected.

## Building

You need Linux. On Windows 10/11, use Ubuntu in WSL: run `wsl --install` in PowerShell as administrator,
restart, then open Ubuntu.

**1. Install the basic tools**

```bash
sudo apt update
sudo apt install make git wget
```

**2. Install the PS2 toolchain** (about 275 MB, ready-made by the ps2dev project)

```bash
cd ~
wget https://github.com/ps2dev/ps2dev/releases/download/latest/ps2dev-ubuntu-latest.tar.gz
tar xzf ps2dev-ubuntu-latest.tar.gz
```

This creates the folder `~/ps2dev`.

**3. Tell the system where it is**

```bash
cat >> ~/.bashrc <<'EOF'
export PS2DEV=$HOME/ps2dev
export PS2SDK=$PS2DEV/ps2sdk
export GSKIT=$PS2DEV/gsKit
export PATH=$PATH:$PS2DEV/bin:$PS2DEV/ee/bin:$PS2DEV/iop/bin:$PS2SDK/bin
EOF
source ~/.bashrc
```

**4. Get the source and build it**

```bash
git clone https://github.com/Pazureka/PS2-TestTool.git
cd PS2-TestTool
make
```

The result is `PS2TESTTOOL.ELF`, compressed with `ps2-packer-lite` (part of ps2dev); it unpacks itself at start.
`PS2TESTTOOL-unpacked.ELF` is the same program without compression. Use `make clean` to start over.

If the compiler reports a missing library such as `libmpfr.so.6`, run
`sudo apt install libgmp10 libmpfr6 libmpc3`.

**Changing the artwork (optional).** The program draws all its artwork with code when it starts: edit the shapes in
`art.c`. The outlines of the lettering are in `font.h`, which is already included. To change the font or its size:

```bash
sudo apt install python3-pip fonts-dejavu-core
pip install freetype-py
python3 tools/make_font.py
make
```

## Source files

| File | Contents |
|---|---|
| `main.c` | main menu, controller and memory card pages |
| `video.c` | test pictures and signals |
| `sound.c` | speaker tests |
| `info.c` | console information |
| `input.c` | controllers, sticks, drum, light guns |
| `camera.c` | EyeToy picture decoding |
| `jpeg_small.c` | leaves unused parts of the JPEG library out of the program |
| `gfx.c` | drawing |
| `art.c` | draws the artwork and lettering at startup |
| `iop/usbinput.c` | USB driver for GunCon 2 and EyeToy, runs on the I/O processor |
| `party.c` | Buzz! and microphones: levels, waveform, pitch |
| `iop-party/party.c` | USB driver for Buzz! and microphones, runs on the I/O processor |
| `iop-card/cardinfo.c` | memory card and MagicGate test, runs on the I/O processor |
| `iop-sys/sysinfo.c` | I/O processor details, runs on the I/O processor |
| `tools/make_font.py` | writes the outlines of the lettering into `font.h` |


## Credits

Built with [PS2SDK](https://github.com/ps2dev/ps2sdk), [gsKit](https://github.com/ps2dev/gsKit) and
[libjpeg-turbo](https://github.com/libjpeg-turbo/libjpeg-turbo). Lettering: DejaVu Sans Bold.

Device details came from [psx-spx](https://github.com/psx-spx/psx-spx.github.io) (GunCon, TaTaCon),
[beardypig/guncon2](https://github.com/beardypig/guncon2) and [PCSX2](https://github.com/PCSX2/pcsx2)
(GunCon 2, EyeToy, Buzz!, SingStar), the ps2cam and Linux gspca ov519 drivers (EyeToy), the Linux hid-sony driver (Buzz!), and
the PS2SDK mcman and secrman modules (memory cards), and [PS2Ident](https://github.com/ps2homebrew/PS2Ident) and
[OSDMenu](https://github.com/ps2homebrew/OSDMenu) (console information). The small lettering in the test pictures is
from PS2SDK.

Not affiliated with Sony or Namco. PlayStation, DualShock, EyeToy, SingStar and Buzz! are trademarks of Sony; GunCon and Taiko no Tatsujin
are trademarks of Bandai Namco.
