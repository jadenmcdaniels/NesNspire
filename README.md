## NesNspire
> Now you can once again play NES in physics class
<p align="center">
<img src="images/mario.jpg" width="50%">
</p>
NesNspire is a port of InfoNES for the TI Nspire CX II graphing calculator. This project was conceived because the previously working port, Nespire, was written in Assembly and has been dead for a long time.


## Compiling
To compile, you'll need to setup the [Ndless SDK and Toolchain](https://www.hackspire.org/C_and_assembly_development_introduction/)

Fetch the latest code from github:
```
git clone https://github.com/mihkeymouse/nesnspire
cd nesnspire
```
Build the project
```
make
```
Copy the generated _NesNspire.tns file over to your calculator, and place your ROMS in the same directory as the emulator (the `_` makes it the first file there). Enjoy!


## Downloading from Releases
Alternatively, head on over to [RELEASES](https://github.com/mihkeymouse/NesNspire/releases/) and download the latest build.
Simply copy over the `.tns` file to your calculator, and place your ROMS in the same directory as the emulator. Enjoy!

## Games
A game is a `.nes` file with `.tns` added to its name (`Game.nes.tns`), or the `.zip` it was downloaded in, renamed
the same way (`Game.zip.tns`): the first `.nes` file in the zip is the game. A zip's battery save and save states
are its own files (`Game.zip.srm`, `Game.zip.st1.tns` ...), apart from those of an unzipped `Game.nes.tns`
(`Game.nes.srm`, `Game.nes.st1.tns` ...): to go on with a save after zipping or unzipping a game, rename it.
Encrypted zips, zip64 zips and zips in several parts are not read.

The games are listed from the folder the program is in.

### Famicom Disk System
A Disk System game is a `.fds` disk image, named as the other games are: `Game.fds.tns`, in a zip, or `Game.fds` on
a USB drive. Images with or without the 16-byte `FDS` header and of one or more sides are read. No BIOS file is
needed, and none is used: NesNspire has its own version of the Disk System's BIOS, written from what its routines
are documented to do and compared with the real one's results on a PC. When a game asks for another side and
only one side of the disk is the one asked for, that side goes in by itself; otherwise Settings > Disk in the menu
puts the next side in, or takes the disk out (a game that waits for the disk to come out sees it come out). What a
game writes to its disk is kept in `Game.fds.srm` in the files folder (below) and read back the next time; the `.fds` file itself is never changed. Save states keep the disk too. The Disk
System's own sound channel plays too (its wave, volume envelope and pitch modulator, written from the NESdev wiki's
description), unlike the cartridges' sound chips (see Mappers). No commercial disk has been tried: the disk
system has been checked with test disks made for it.

### USB flash drive
With a USB flash drive plugged in (through an OTG adapter), the list has a "USB drive" row at the top: Enter opens
the drive and its folders. A game on the drive keeps the name it has on a PC (`Game.nes`, `Game.zip`); `.tns`
names are read too. FAT12/16/32 and exFAT drives are read, never written: a drive game's battery save and states go
in the files folder on the calculator, shared with a copy of the game there. The drive can be pulled out while a game runs (the game is in memory).
Folders of more than 4096 files are not listed, and letters outside ASCII show as `?`.

### Files
NesNspire keeps its files in one folder, My Documents/`zNesNspire_files` (like gpSP's `zgpSP_files`): every game's
battery or disk save (`Game.nes.srm`) and save states (`Game.nes.st1.tns` ...), the log (`InfoNES.log`), the USB
and Bluetooth logs, and `bt/`, which holds the Bluetooth dongle's firmware (`rtl8761bu_fw.bin.tns`,
`rtl8761bu_config.bin.tns`) and the pairings. The folder is made when NesNspire starts; the files of earlier builds
(beside the games and the program, and in `nesnspire_files`) are moved into it. Bluetooth needs the firmware: if
`bt/` has none and gpSP's `zgpSP_files/bt` has it, it is copied from there; otherwise put the two files there.

A save is written to a new file first, and the one before it goes only when that is whole: if the calculator is full
or resets in the middle, the old save is still there.

Two different games with the same file name (in two folders, or one on a USB drive) keep their files apart: the
second one's have a number in the name (`Game.nes-1a2b3c4d.srm`). If a battery save under the game's name was made by
another game, or by another version of the same game, NesNspire asks whether to use it or to start a new one.

### Coming from v1.1
Leave everything where it is and replace the program.
- **Save states** (`Game.nes.sta`, beside the game): the menu shows it as "v1.1 save", and L loads it while the game
  has no newer state. Saving makes a state of the new kind. The old file is never changed, moved or deleted, so v1.1
  can still load it. v1.1 did not store everything about a cartridge's bank switching: what is missing is worked out
  from the rest, and as in v1.1 it is best to let the game start before loading.
- **Battery saves** (`Game.nes.srm`): moved into `zNesNspire_files`. To go back to v1.1, copy
  the file back beside the game: v1.1 reads it.

## Controls

| Calculator Key | NES Button |
|---|---|
| Arrow keys / 8/4/2/6 | D-Pad |
| Ctrl | A |
| Shift | B |
| Enter | Start |
| Esc | Select |
| Q / On | Quit |

A USB controller, or a Bluetooth one through a USB Bluetooth adapter, plays player 1 together with the keypad;
a second one plays player 2. Sound plays through a USB audio adapter, USB headphones, or Bluetooth headphones.
Bluetooth is on unless you switch it off in Settings > Bluetooth, where you pair, connect and forget devices.

### Hotkeys
| Key | Action |
|---|---|
| Menu (controller: Home) | The menu: resume, save and load states, settings, quit |
| S (controller: R1) | Save state into slot 1 |
| L (controller: L1) | Load the newest state (a v1.1 save while the game has no other) |
| P | Palette: NTSC or default |
| H | FPS counter on or off |
| F / Tab | Fast forward on, and off again (Settings > More > Fast forward: only while held) |

### Changing the keys
Every key and button above can be changed in Settings > Keys, along with Turbo A and Turbo B (15 presses a
second), which have no key at first. Pick a line, press enter, then the new key. Tab then a key
adds a second key, D clears the line. A key that already does something else is asked about first. With a
controller plugged in, the right arrow shows its buttons, set the same way (they apply to both players'
controllers). Reset keys at the bottom puts everything back. The Menu line always keeps a calculator key.

The touchpad counts as keys too. Clicking a corner presses both arrows next to it, so diagonals work without setting
anything. In Settings > Keys you can also give a corner its own job, or use a swipe: up, down, left or right. A swipe
lasts until you lift your finger. To move by swiping, turn on Settings > More > Swipe. It works alongside your other
keys, diagonals included.

The menu and the game list use your keys too: whatever you set for Up, Down, Left and Right moves, A selects and B
goes back. The arrows, enter and esc also work, unless you set them to something else. In the menu, S saves over a
state and D deletes it. If you use S or D to move, other keys take over, and the bottom of the screen shows which.

> [!CAUTION]
NesNspire is a free, open-source project and is not affiliated with, nor endorsed by, Nintendo. All trademarks are the property of their respective owners.
This software is provided "as-is." I cannot be held responsible for any copyright infringement committed by the end-user. It is the user's sole responsibility to ensure they have the legal right to use the ROM files they load into the software.

## Mappers
240 of the iNES mapper numbers 0 to 255 are there. Number 20 is the Famicom Disk System: its games are `.fds`
disk images (see Games), not `.nes` files. The ones that are not there:

| Number | Why not |
|---|---|
| 53, 124, 127 | no description of the board to build from |
| 54, 84, 98, 102, 220, 239, 247 | no board behind the number (unused, withdrawn, or an emulator's own) |
| 168 | Racermate Challenge II: needs its exercise bike |
| 169, 170, 171, 175, 186 | not written: little or nothing to build from, or hardware other than a cartridge |

Numbers above 255 (NES 2.0) are not there. The sound chips some cartridges carry (VRC6, VRC7, Sunsoft 5B,
Namco 163, MMC5) are silent: such games play with the console's own five channels. Most of the less common
boards were written from the [NESdev wiki](https://www.nesdev.org/wiki/Mapper)'s descriptions and have been
checked against those, not played with their cartridges.

## Contributing
This project is still a work-in-progress, as such, expect bugs to popup from time to time. Feel free to contribute to this project by submitting a pull request!



## Credits
[Jay Kumogata](https://github.com/jay-kumogata/InfoNES) — original InfoNES emulator   
The [Ndless team](https://github.com/Ndless-Nspire) - for the fantastic jailbreak and SDK   
[zlib](https://zlib.net) (Jean-loup Gailly, Mark Adler) - unpacks zipped games   
My aunt - for gifting me my Nspire.
