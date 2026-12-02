Emerald NX for Switch 2 (kaiHEN) - experimental, unofficial
=============================================================

Pokemon Emerald running natively on a Nintendo Switch 2 homebrew setup: the
Emerald NX port (github.com/eonlynx/emerald-nx, itself built on Emerald 3DS
and Emerald Android) rebuilt for Switch 2 with ounce-devkit (libounce,
OunceVK). Voxel 3D overworld, HD battle interface, follower Pokemon, day and
night, and the rest of Emerald NX's features.

This download does NOT contain the game. You make the game data yourself,
on your computer, from your own Pokemon Emerald cartridge's ROM.


What you need
-------------
- A Switch 2 running kaiHEN with hbmenu (tested: firmware 23.0.1,
  kaiHEN 20261117.1, hbmenu 3.6.1).
- Your own ROM of Pokemon Emerald (USA, Europe), dumped from your cartridge.
  SHA-1 f3ae088181bf583e55daf962a92bb46f4f1d07b7. Other versions are refused.
- A computer with Python 3.11 or newer and Pillow:
      python3 -m pip install Pillow
  (Windows: install Python from python.org, then use "py" instead of
  "python3" below.)
- An internet connection while making the data: the builder downloads the
  follower Pokemon sprites from pret's pokeheartgold project on GitHub.
- About 80 MB free on the SD card.


1. Make the game data (once per release that changes it)
--------------------------------------------------------
Unzip this download. In a terminal, from the unzipped folder:

    python3 data-builder/make_switch_data.py --rom "/path/to/Pokemon Emerald.gba"

It takes a minute or two and writes switch/emerald-nx/emerald3ds.pak.


2. Copy it to the Switch 2
--------------------------
Copy the switch/ folder to the root of the SD card, so that you have:

    sdmc:/switch/emerald-nx/emerald-nx.nro
    sdmc:/switch/emerald-nx/emerald3ds.pak
    sdmc:/switch/emerald-nx/data/          (15 small files)


3. Play
-------
Hold R while starting a game from the HOME menu to open hbmenu, then pick
Emerald NX. Controls are Emerald NX's: A/B/X as printed, + is Start, - is
Select, Y switches the voxel 3D view, hold ZL or ZR for max speed. The touch
screen works in handheld mode.


Saves and updating
------------------
Your save and clock live next to the game: emerald3ds.sav,
emerald3ds.clock, plates.bin and settings.txt in sdmc:/switch/emerald-nx/.
Back them up now and then, and never delete them when updating.

To update, replace emerald-nx.nro and the data/ folder. The game and its
data are made together: when the release notes say the data changed, make
emerald3ds.pak again (step 1) and replace it too. If the game stops at start
with a message about the data bundle, the pack and the game do not match.


If something goes wrong
-----------------------
The game writes its logs to sdmc:/switch/emerald-nx/ on every launch:
lowmem.log (memory layout), boot.log and emerald-nx.log. kaiHEN gives no
crash reports, so these are the only record. Create an empty file named
debug.txt there for more detail.

A black screen with HOME still working usually means the game stopped with
an error: close it from the HOME menu and read emerald-nx.log.


Status
------
Tested by one person on one console, played for several hours without
problems. Local wireless (link cable, trades, battles) is not available, as
on Switch 1. This is a fan project in progress: expect rough edges.


Credits and licences
--------------------
Emerald NX by eonlynx; Emerald 3DS by ZallaxDev and contributors; Emerald
Android by Cer0-D and contributors; the pret/pokeemerald decompilation;
kaiHEN, libounce and OunceVK by ouncebrew; devkitPro. The Switch 2 changes:
WolfThatMoos. The port's code is CC BY-NC-SA 4.0 (LICENSE-PORT.txt); the
libraries keep their own licences (switch/emerald-nx/licences/).

Pokemon Emerald, its code, graphics, audio, text and characters belong to
Nintendo, Game Freak and Creatures. This project is not affiliated with or
endorsed by them. Do not share your emerald3ds.pak: it is made from the game.
