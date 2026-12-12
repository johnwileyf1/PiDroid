# PiDroid

**A YSF and DMR digital voice client for the Raspberry Pi.**
By K5GDE and N5RWK.

PiDroid lets you talk on Yaesu System Fusion (YSF) reflectors and on BrandMeister DMR talkgroups over the internet from a Raspberry Pi, using a USB headset and a DVStick30 vocoder. It is a simple desktop program: pick a mode, pick a reflector or talkgroup, click Link, hold PTT (or the space bar) to talk.

![PiDroid main window](docs/images/pidroid_main.png)

## Features

- **YSF:** searchable, sorted list of reflectors, refreshed automatically (at most once a day)
- **DMR (BrandMeister):** searchable talkgroup box with names, any talkgroup number can be typed; the Parrot (9990) for testing your own audio
- Switch between YSF and DMR from the main window; choose which mode PiDroid opens in under Settings
- Large PTT button, or hold the space bar
- Dial meter for transmit and receive levels, with automatic level control
- Last Heard list with callsign and name for DMR IDs; click a callsign for QRZ.com, to log a QSO, or to see previous contacts
- QSO log in ADIF format (YSF as C4FM, DMR as DMR). PiDroid asks "Log QSO with ...?" and you decide; nothing is logged without your Yes
- DMR receive over a lossy link: short gaps in the audio are filled in
- Built-in Quick Start Guide and Users Manual (Help button)
- No accounts and no telemetry (see [Privacy](#privacy))

## What you need

- Raspberry Pi 4, 400, 5 or 500 running Raspberry Pi OS with the desktop (Debian 12 or 13); Ubuntu 22.04 and 24.04 also work
- A DVStick30 in a USB port
- A USB headset with a microphone
- An internet connection and your amateur radio callsign
- For DMR as well: a DMR ID registered for your callsign at [RadioID.net](https://radioid.net) and a BrandMeister account with its **hotspot security password** (entered under Settings, DMR tab). The Users Manual (section 2.1) explains how to get both

## Install

Download the release package from the [Releases](../../releases) page, then:

```
tar xzf pidroid_v3.0.1_package.tar.gz
cd pidroid_v3.0.1_package
sha256sum -c SHA256SUMS
./pidroid_setup.sh
```

The installer adds the packages PiDroid needs, builds it, and adds a menu entry. It takes 5 to 15 minutes on a Raspberry Pi. See `docs/README.txt` for details, and the guides in `docs/` for first use.

To build from source yourself, see [For developers](#for-developers).

## Documentation

- Quick Start Guide: `docs/PiDroid_Quick_Start_Guide_v3.0.1.docx`
- Users Manual: `docs/PiDroid_Users_Manual_v3.0.1.docx`

Both are also available inside PiDroid under **Help**.

## Good to know

- **DMR audio depends on your internet path.** If packets are lost on the way to you, PiDroid fills short gaps, but a lot of loss is still audible. Try a wired connection first.
- DMR uses BrandMeister's Open DMR Terminal protocol, meant for software with no radio of its own. BrandMeister's own rules apply to your use of the network.
- The DMR password is stored as plain text in `pidroid.ini` (`~/.config/pidroid.ini`, readable only by you). It is never written to the log.
- FCS rooms and D-STAR are not supported.

## Important notice

PiDroid is amateur radio software written by hams for hams. It is **not** a certified, tested or warranted emergency communications system, and it comes with **no warranty**. If you use it for emergency or served-agency work, you are responsible for checking that it meets your agency's requirements and for having another way to communicate. You must hold a valid amateur radio licence to transmit.

## Privacy

PiDroid sends no telemetry and has no accounts of its own. Your callsign, settings and QSO log stay on your Pi. It connects only to:

- your chosen YSF reflector (the radio traffic itself)
- the BrandMeister master you set under DMR (the radio traffic itself); it receives your DMR ID and callsign, and your password is proved with a hash-based reply, not sent
- `www.pistar.uk` over https, for the public YSF reflector list (at most every 24 hours)
- `api.brandmeister.network` over https, for talkgroup names (kept 7 days; a copy is built in)
- `database.radioid.net` over https, to show the callsign and name for a DMR ID heard (only the ID is sent; turn off with "Look up callsigns online")
- Cloudflare DNS over https (`cloudflare-dns.com`), only when a reflector is given as a host name
- `qrz.com`, only when you click a callsign (it opens in your browser)

## For developers

PiDroid is C++ with Qt 5. To build:

```
./build.sh
build/pidroid
```

`src/` and `include/` hold the code (folders `app`, `core`, `dmr`, `gui`, `utils`, `vocoder`, `ysf`), `tests/` the unit tests (`tests/run_tests.sh`), `gui/` the Qt Designer files `release/` the packaging scripts, and `docs/` the guides (Markdown sources in `docs/src/`). The GUI Programmer's Guide describes how the program is organised.

## Contact

- Bugs and questions: [GitHub Issues](https://github.com/johnwileyf1/PiDroid/issues)
- Email: john.wileyf1@gmail.com
- QRZ: [K5GDE](https://www.qrz.com/db/K5GDE)

## Trademarks

Raspberry Pi is a trademark of Raspberry Pi Ltd. Yaesu and System Fusion are trademarks of Yaesu Musen Co., Ltd. DMR is a trademark of ETSI. BrandMeister and RadioID.net are services run by others. AMBE and DVStick are trademarks of their respective owners. All other names are the property of their owners. PiDroid is not affiliated with or endorsed by any of them.

## Licence and credits

PiDroid is free software, distributed under the **GNU General Public License, version 2 or (at your option) any later version**. It comes with no warranty. See `COPYING`.

It includes code from G4KLX's YSFClients (YSFFICH, YSFConvolution, CRCenc and Golay24128, with contributions by CA6JAU; Golay24128 also carries a 2002 notice by Robert H. Morelos-Zaragoza). It uses the Qt 5 toolkit (LGPL) from your system. The DMR part follows BrandMeister's published Open DMR Terminal protocol; only protocol facts were taken from its GPL v3 example client, and no code was copied. See `NOTICE.txt` for the full credits.

73 de K5GDE and N5RWK
