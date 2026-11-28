# PiDroid

**A YSF digital voice client for the Raspberry Pi.**
By K5GDE and N5RWK.

PiDroid lets you talk on Yaesu System Fusion (YSF) reflectors over the internet from a Raspberry Pi, using a USB headset and a DVStick30 vocoder. It is a simple desktop program: pick a reflector, click Link, hold PTT (or the space bar) to talk.

![PiDroid main window](docs/images/pidroid_main.png)

## Features

- Searchable, sorted list of YSF reflectors, refreshed automatically (at most once a day)
- Large PTT button, or hold the space bar
- Dial meter for transmit and receive levels, with automatic level control
- Last Heard list; click a callsign to open its QRZ.com page
- QSO log in ADIF format, ready for review before LoTW
- Built-in Quick Start Guide and Users Manual (Help button)
- No accounts and no telemetry (see [Privacy](#privacy))

## What you need

- Raspberry Pi 4, 400, 5 or 500 running Raspberry Pi OS with the desktop (Debian 12 or 13); Ubuntu 22.04 and 24.04 also work
- A DVStick30 in a USB port
- A USB headset with a microphone
- An internet connection and your amateur radio callsign

## Install

Download the release package from the [Releases](../../releases) page, then:

```
tar xzf pidroid_v1.0_package.tar.gz
cd pidroid_v1.0_package
sha256sum -c SHA256SUMS
./pidroid_setup.sh
```

The installer adds the packages PiDroid needs, builds it, and adds a menu entry. It takes 5 to 15 minutes on a Raspberry Pi. See `docs/README.txt` for details, and the guides in `docs/` for first use.

To build from source yourself, see [For developers](#for-developers).

## Documentation

- Quick Start Guide: `docs/PiDroid_Quick_Start_Guide_v1.0.docx`
- Users Manual: `docs/PiDroid_Users_Manual_v1.0.docx`

Both are also available inside PiDroid under **Help**.

## Important notice

PiDroid is amateur radio software written by hams for hams. It is **not** a certified, tested or warranted emergency communications system, and it comes with **no warranty**. If you use it for emergency or served-agency work, you are responsible for checking that it meets your agency's requirements and for having another way to communicate. You must hold a valid amateur radio licence to transmit.

## Privacy

PiDroid sends no telemetry and has no accounts. Your callsign, settings and QSO log stay on your Pi. It connects only to:

- your chosen YSF reflector (the radio traffic itself)
- `www.pistar.uk` over https, for the public reflector list (at most every 24 hours)
- Cloudflare DNS over https (`cloudflare-dns.com`), only when a reflector is given as a host name
- `qrz.com`, only when you click a callsign (it opens in your browser)

## For developers

PiDroid is C++ with Qt 5. To build:

```
./build.sh
build/pidroid
```

`src/` holds the code, `gui/` the Qt Designer files, `include/` the headers, `release/` the packaging scripts, and `docs/` the guides (Markdown sources in `docs/src/`). The GUI Programmer's Guide describes how the program is organised.

## Contact

- Bugs and questions: [GitHub Issues](https://github.com/johnwileyf1/PiDroid/issues)
- Email: john.wileyf1@gmail.com
- QRZ: [K5GDE](https://www.qrz.com/db/K5GDE)

## Trademarks

Raspberry Pi is a trademark of Raspberry Pi Ltd. Yaesu and System Fusion are trademarks of Yaesu Musen Co., Ltd. AMBE and DVStick are trademarks of their respective owners. All other names are the property of their owners. PiDroid is not affiliated with or endorsed by any of them.

## Licence and credits

PiDroid is free software, distributed under the **GNU General Public License, version 2 or (at your option) any later version**. It comes with no warranty. See `COPYING`.

It includes code from G4KLX's YSFClients (YSFFICH, YSFConvolution, CRCenc and Golay24128, with contributions by CA6JAU; Golay24128 also carries a 2002 notice by Robert H. Morelos-Zaragoza). It uses the Qt 5 toolkit (LGPL) from your system. See `NOTICE.txt` for the full credits.

73 de K5GDE and N5RWK
