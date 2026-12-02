Emerald NX for Switch 2 (kaiHEN) - experimental, unofficial

Layout on the SD card:

    sdmc:/switch/emerald-nx/
        emerald-nx.nro     the whole game (no separate loader on Switch 2)
        emerald3ds.pak     game data, generated from the pret decompilation
        data/              small engine files
        README.txt
        licences/

Start it from hbmenu: hold R while starting a game, then pick Emerald NX.

If a Switch 1 Emerald NX was installed here before, delete its
emerald-game.nro: on Switch 2 it is not used.

Logs, recreated on every launch (kaiHEN gives no crash reports, so these are
the only record of a failed start):

    lowmem.log         memory layout and the below-4-GiB checks (Switch 2)
    boot.log           early start-up breadcrumbs
    emerald-nx.log     the game's log (emerald-nx-prev.log: the run before)

Create an empty debug.txt in this folder for verbose logs.

The data files contain game content: do not redistribute them.
