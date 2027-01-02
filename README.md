# Fable: The Lost Chapters on Xbox One

Tools and code that turn **your own copy** of the PC version of **Fable: The Lost Chapters** (Lionhead Studios, 2005) into a native 64-bit app for an **Xbox One in Dev Mode**, in full HD and with the control scheme and screen layout of the original Xbox game. It isn't an emulator: the game's 32-bit programs are converted to C and compiled again, and the parts of Windows they need (Direct3D 9, DirectSound, DirectInput, films, windows, files) are written new.

![Village](screenshots/village.jpg)

| | |
|---|---|
| ![Road](screenshots/road.jpg) | ![Aiming](screenshots/aim.jpg) |

*Village and aiming: taken on an Xbox One S. Road: taken from the Windows test build.*

**There is no game in here.** No game files and no converted game code. You need the game yourself: the PC version is enough, **no Xbox disc or ISO**. The original Xbox controls and screen layout are still in the PC version's own files, and this port only switches them on.

## State

The first village runs at 43 to 60 pictures a second on an Xbox One S, with a build tuned by measuring; this repository makes a normal build, which can be a good deal slower.

Tested on the console: opening films, title menu, loading a game, walking, talking, fighting stance and aiming in the first village. Tested only on Windows: starting a new game, saving, pause menu, inventory and the way down to the training in the Guild. **Not tested: the rest of the story.**

### Changes since the first version

- The game no longer closes in the Guild on the way down to the training.
- The camera turns evenly, also when the speed goes up and down.
- LT locks on at once and for as long as you hold it, as on the first Xbox, so blows land while you target.

## Aeon Edition

This port was made and tested with **[Fable: Aeon Edition](https://www.nexusmods.com/fablethelostchapters/mods/454) 5.0** by Alexander The Alright installed, an overhaul mod that rebalances the game and adds items, characters and restored content. The screenshots show the game with it.

![New heroes](screenshots/aeon-heroes.jpg)
*Four of the new heroes*

| | |
|---|---|
| ![Banker](screenshots/aeon-bank.jpg) The banker in Oakvale keeps your things for you | ![Golden beetle](screenshots/aeon-beetle.jpg) Golden beetles come out at night and are worth a lot of gold, if you can catch one |
| ![Signpost](screenshots/aeon-sign.jpg) The signpost at the start tells you that the mod is set up properly | ![Menu](screenshots/aeon-menu.jpg) So does the title menu |

*Taken from the Windows test build of the same code. The heroes and the beetle were brought together in the Picnic Area for their picture; in the game you meet them in other places and at certain times.*

Some of what else it brings, from the mod's own notes: enemies and encounters that only appear at night, guards who help you outside the towns, notice boards, small new areas behind some Demon Doors, pickpocketing, bombs, guard hats, and many new weapons, outfits and expressions.

- **With the mod:** install it on your PC first, following its own readme, and start the game there once to check it. Then run `setup.sh` and `build.sh`: they pack your game folder as it is, mod included. The mod needs a new game; old saves miss much of its content.
- **Without the mod:** the program is the same, so it should work, but this hasn't been tried.
- The mod isn't included here. Please get it from its own page, and don't report problems with this port to its author.

## What you need

- the **Steam version** of Fable: The Lost Chapters, installed on your PC. `setup.sh` checks the files; no other version works
- Windows 10 or 11, and about 15 GB of free space
- Visual Studio 2022 or newer (or its Build Tools) with *Desktop development with C++* and a Windows 11 SDK, and PowerShell 7
- [Git for Windows](https://git-scm.com) (run the scripts in Git Bash), Python 3.11 or newer
- an Xbox One in Dev Mode and a USB drive with 4 GB free

## Build

```bash
bash setup.sh "C:/Program Files (x86)/Steam/steamapps/common/Fable The Lost Chapters"
bash build.sh
```

The game is big: converting and compiling takes a while.

To try it on Windows: `mkdir -p t/save; echo "600 quit 0" > t/s.txt; ./fable_pc.exe t/s.txt t/save`

## Install

1. Copy the `usb/Fable` folder to the top level of the USB drive and plug it into the Xbox.
2. Open the Xbox Device Portal in a browser and install `xbox/out/fable.msix`. The first build makes its own signing certificate (`CN=HomeDev`) in your Windows account.
3. Start it from Dev Home.

## Controls

The PC game still contains the original Xbox controls and screen layout; this port switches them on. Every button does what it did on the first Xbox, with RB for the black button and LB for the white one. In the title menu the left stick moves the pointer and A chooses. A skips films.

## Licence and credits

This repository is under the [GNU GPL version 3](LICENSE), because it changes GPL code.

- [xboxrecomp](https://github.com/phobos665/xboxrecomp) by its contributors (GPL-3, partly MIT and LGPL): the conversion toolkit, in the copy that [turok-evolution-recomp](https://github.com/danfreitas97/turok-evolution-recomp) (GPL-3) carries
- [Fable: Aeon Edition](https://www.nexusmods.com/fablethelostchapters/mods/454) by Alexander The Alright: the mod this port was tested with (not included)
- [minimp3](https://github.com/lieff/minimp3) (CC0), [stb_truetype and stb_vorbis](https://github.com/nothings/stb) (public domain)

Made with a lot of help from Claude, an AI by Anthropic.

**Please don't share the finished app, the `img`, `mods`, `gen` and `genf` folders or the `.pak` files**: they contain the game. Fable belongs to its owners. This is an unofficial fan project, not connected to or approved by them. The screenshots show the original game's artwork.
