Descent and Descent II for the New Nintendo 3DS: rendered on the GPU through [NovaGL](https://github.com/efimandreev0/NovaGL), with stereoscopic 3D on the top screen and a touch panel on the bottom screen. A work in progress, built on [RossMeikleham/DXX-3DS](https://github.com/RossMeikleham/DXX-3DS) (DXX-Rebirth 0.58). **No game data is included.**

You need a New 3DS, New 3DS XL or New 2DS XL with custom firmware and the Homebrew Launcher, and `/3ds/dspfirm.cdc` for sound (dumped with DSP1). The original 3DS / 2DS has not been tested.

**Descent** (`d1x-3ds.3dsx`): put it in `/3ds/D1/` on the SD card with `descent.hog` and `descent.pig` from your copy of the game (Steam or GOG).

**Descent II** (`d2x-3ds.3dsx`): put it in `/3ds/D2/` with `descent2.ham`, `descent2.hog`, `descent2.s11`, `descent2.s22` and all the `*.pig` files from your copy of the game (Steam or GOG).

Start them from the Homebrew Launcher. Only the `.3dsx` builds are published; there are no CIAs.

**Music** (optional): the 3DS can't play the games' MIDI music.
- Descent: MP3s in `/3ds/D1/mp3/`, listed in `/3ds/D1/dxx-r.sng` (names of 15 characters or fewer, in the original song order), plus an empty `/3ds/D1/midi/` folder.
- Descent II only finds WAV files: `/3ds/D2/wav/<song>.wav` for `descent`, `briefing`, `credits` and `game01` to `game04`. MP3s don't work for Descent II.

**Controls:** circle pad turns, C-stick slides, A / B fire primary / secondary, R / L accelerate / reverse, ZL / ZR bank, D-pad picks weapons (left/right primaries, up/down secondaries), X flare, Y bomb, SELECT opens a game menu (save, load, options, abort). The 3D slider sets the depth; turned down, the game renders once, in 2D. Optional tuning: `stereo3d.cfg` next to the game data with `Separation=0.25`, `Convergence=14` or `Enabled=0`.

**Tested on a New 3DS:** Descent with stereo 3D, the automap, the end-of-level exit sequence and closing from the HOME Menu; Descent II with stereo 3D. In Descent with the 3D slider up, the FPS counter showed 20 to 55 fps depending on the scene. Descent II's icon touch panel (weapon icons, Guide-Bot commands) was checked in the Azahar emulator; its taps haven't been confirmed on the console.

Source and build scripts: [KClough/DXX-3DS, branch n3ds](https://github.com/KClough/DXX-3DS/tree/n3ds).
