# LunaTouch

**A clean, modern touchscreen for your Klipper printer. And when the printer rests, the solar system comes out.**

LunaTouch is a mod for [HelixScreen](https://github.com/prestonbrown/helixscreen): a full visual redesign with a layout inspired by recent Bambu Lab printers, plus a screensaver that shows the real planets as if they were 3D printed.

<p align="center"><img src="docs/images/home.png" width="49%" alt="Home page while printing"> <img src="docs/images/screensaver.gif" width="49%" alt="Saturn turning in the screensaver"></p>

## The interface

- Big touch targets, readable numbers, one clear thing per card
- Redrawn two-tone icons, dark theme, consistent spacing on every page
- Everything HelixScreen does is still there: only the look changes

| Controls | Filament | Settings |
|---|---|---|
| ![Controls](docs/images/controls.png) | ![Filament](docs/images/filament.png) | ![Settings](docs/images/settings.png) |

## The screensaver

![The eight planets](docs/images/planets.jpg)

- **Eight planets with real maps**, drawn layer by layer like a print
- **Real sky for today:** positions on the orbits, axial tilt and the phase of the Moon are computed for the current date
- **A planet for each day:** Monday Earth and Moon, Tuesday Mars, Wednesday Mercury, Thursday Jupiter, Friday Venus, Saturday Saturn, Sunday Uranus or Neptune
- **Turn it with a finger.** Tap anywhere else to go back to the printer
- **Its own settings page** (gear icon): how often the planet changes, camera view, real-time or sped-up spin
- **8 languages**, following HelixScreen: English, Italian, German, French, Spanish, Portuguese, Polish, Russian
- **Light:** about 15% of one core at rest on a Sovol SV08, at the lowest priority, so Klipper always comes first. While you drag, it uses most of one core

Honest note: the orbits are to scale, the sizes are not. The planets keep their real order, but the differences are softened: the real Jupiter is 11 times as wide as Earth, here it is twice. The Sun and the distant planets are enlarged so you can see them, and the Moon is closer than in reality.

## Requirements

| | |
|---|---|
| Interface | HelixScreen **v1.1.5**, 800×480 screen |
| Screensaver | HelixScreen running as the `helixscreen` systemd service, 800×480 screen on `/dev/dri/card0`, `gcc` |
| Tested on | Sovol SV08 with mainline Klipper. Nothing else yet: reports are welcome |

Screen rotation of 0 and 180 degrees is supported, read from the HelixScreen settings. Only 180 has been tried on a real printer.

## Install

On the printer, as your normal user, with no print running:

```bash
git clone https://github.com/stichlola/lunatouch.git
cd lunatouch
./install.sh
```

Only one half: `./install.sh --ui` or `./install.sh --screensaver`.

The installer refuses to run during a print, checks the HelixScreen version, and saves the original files in `~/lunatouch-backup`. It restarts HelixScreen, not Klipper. It replaces the widgets on your home page; the old ones come back when you uninstall.

A HelixScreen update can put the original interface back. Do not reinstall LunaTouch on a newer version unless this page says it is supported.

## Uninstall

```bash
./install.sh --uninstall
```

## Something wrong?

- **The planets never appear:** in HelixScreen, Settings > Display, the screensaver must not be off. LunaTouch follows it.
- **See them now:** `sudo systemctl kill --kill-who=main -s USR1 lunatouch-saver`
- **Log:** `journalctl -u lunatouch-saver -n 30`

This is a hobby project, provided without warranty. Please open an issue with your printer model, screen and log.

## Support

☕ LunaTouch is 100% free and always will be. If you'd like to support my work: https://paypal.me/mymusicminis

Donations are entirely optional and don't unlock anything.

## Credits and licence

LunaTouch is free software under the [GPL v3 or later](LICENSE), like HelixScreen.

- Interface based on [HelixScreen](https://github.com/prestonbrown/helixscreen) 1.1.5, © 2025-2026 356C LLC (Preston Brown). Files in `ui/` are modified versions, changed in December 2026
- Planet, Moon, Sun and ring maps by [Solar System Scope](https://www.solarsystemscope.com/textures/), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), based on NASA data; recoloured and reduced for this project. `screensaver/maps.bin` is shared under the same CC BY 4.0
- Text drawn from Ubuntu Sans, [Ubuntu Font Licence](licenses/UBUNTU-FONT-LICENCE.txt), converted to bitmap fonts
- Orbits and rotations from JPL and IAU published values
- Developed with the help of Claude (Anthropic)

LunaTouch is an independent project. It is not affiliated with or endorsed by HelixScreen, Bambu Lab, Sovol, Klipper or Solar System Scope.
