---
title: "PiDroid Users Manual"
subtitle: "Version 1.0 — YSF digital voice for the Raspberry Pi"
author: "K5GDE and N5RWK"
---

# About this manual

This manual describes every part of PiDroid and how to use it. If you only want to get on the air, the **Quick Start Guide** is shorter. Come back here when you want the detail.

| Chapter | What it covers |
|:--------|:---------------|
| 1 | What PiDroid is, what it is not, and the safety notice |
| 2 | What you need |
| 3 | Installing and updating |
| 4 | First start |
| 5 | A tour of the main window |
| 6 | Linking to a reflector |
| 7 | Transmitting |
| 8 | Receiving |
| 9 | The QSO Log |
| 10 | Settings |
| 11 | Messages and status lights |
| 12 | Troubleshooting |
| 13 | Files, logs and getting help |
| 14 | Advanced settings |
| 15 | Removing PiDroid |
| 16 | Licence and credits |
| A | Keyboard and mouse summary |
| B | Glossary |

# 1. About PiDroid

## 1.1 What PiDroid does

PiDroid is a **YSF (Yaesu System Fusion) digital voice client** for the Raspberry Pi. It lets you talk with other amateur radio operators over the internet, using your own headset.

It connects to a **reflector**, an internet server that passes voice between everyone linked to it. Stations on the same reflector hear each other, whether they are on a PC, a phone, or a radio through a hotspot or repeater.

PiDroid uses a **DVStick30** (a small USB device) to convert your voice to the digital form that YSF uses, and to convert received audio back to sound.

## 1.2 What PiDroid is not

- It is **not a radio.** It does not transmit on the air by itself. It puts your voice on the internet.
- It supports **YSF only.** There is no DMR, D-STAR or FCS room support in this version.
- It needs the **DVStick30**. There is no software voice encoder.
- It is **not a certified emergency communications system**.

## 1.3 Safety and emergency-use notice

> PiDroid is amateur radio software written by hams for hams. It is **not** a certified, tested or warranted emergency communications system. If you use it for emergency or served-agency work, you are responsible for checking that it meets your agency's own requirements, and for having another way to communicate. It comes with **no warranty of any kind**.

You must hold a valid amateur radio licence to transmit with PiDroid. You are responsible for following the rules of your licence and of the reflector you use.

# 2. What you need

| You need | Notes |
|:---------|:------|
| A computer | A Raspberry Pi 4, 400, 5 or 500 running Raspberry Pi OS with the desktop (Debian 12 or 13). A PC running Ubuntu 22.04 or 24.04 also works. A desktop session is required. |
| A DVStick30 | Plugged into a USB port before you start PiDroid. |
| A headset | A USB headset with a microphone, or a USB sound card with a microphone and speaker. |
| An internet connection | Wi-Fi or Ethernet. PiDroid uses ordinary outgoing internet traffic, so you normally do not need to change your router. |
| Your callsign | Entered in Settings. |

# 3. Installing and updating

## 3.1 Installing

PiDroid comes as a package containing an installer script. The **README.txt** in the package has the exact steps. In short:

1. Unpack the package.
2. Open a terminal in the unpacked folder and run `./pidroid_setup.sh`.
3. Answer the questions. The installer asks for your callsign and for your password (to install the programs PiDroid needs).
4. Wait while it builds PiDroid. This takes about 5 to 15 minutes on a Raspberry Pi.
5. If the installer says to log out and back in, do so. This gives you permission to use the DVStick30.

The installer puts PiDroid in `~/dev/pidroid/v1.0` and adds a **PiDroid** entry to your menu.

## 3.2 Updating

Run the installer from the newer package. If PiDroid is already installed, the installer asks whether to **move the old copy aside**. Answer **y**. Your old copy is kept with a name ending in `.bak.<date>`, and your settings are kept.

# 4. First start

Start PiDroid from the menu (search for **PiDroid**), or in a terminal:

```
~/dev/pidroid/v1.0/run_pidroid.sh
```

1. Click **Settings** and enter your callsign on the **General** tab. PiDroid will not link until a callsign is set.
2. On the **Audio** tab, leave both devices on **(system default)**, or choose your headset.
3. Click **OK**.
4. Choose a reflector and click **Link**. Chapter 6 explains how.

The Quick Start Guide walks through a first test on the Parrot reflector.

# 5. A tour of the main window

![Figure 5.1. The main window, with each part numbered.](images/main_tour.png){width=5.2in}

| # | Part | What it does |
|:-:|:-----|:-------------|
| 1 | **Connection** line | Shows the reflector address, and the local port PiDroid is using, once you are linked. Shows `Connection: --` when you are not. |
| 2 | **Status lights** | The top light shows the link to the reflector. The bottom light shows the DVStick30. See Chapter 11. |
| 3 | **Reflector** box | Choose a reflector, or type to search the list. It is locked while you are linked. |
| 4 | **Link** | Connects to the chosen reflector. |
| 5 | **Unlink** | Disconnects. It is only available while you are linked. |
| 6 | **Audio Level** dial | Shows how loud your voice is while you transmit, and how loud the received audio is while you listen. The **CLIP** light comes on when the level is too high. |
| 7 | **TX / RX / ALC** line | `TX:` is *active* while you transmit. `RX:` is *active* while you receive. `ALC:` shows the automatic gain (for example `3.2x`) while you transmit. |
| 8 | **Mute speaker** | Silences received audio. It does not affect transmit or the dial. |
| 9 | **Current Call** | Shows who is talking and to whom, for example `Call: N5RWK → ALL (Group)`. |
| 10 | **PTT** | Hold it to transmit. Release it to listen. |
| 11 | **Last Heard (UTC)** | A list of recent stations: time, callsign, who they called, and how long they talked. |
| 12 | **Show log** | Shows or hides a panel of program messages under the window. The button then reads **Hide log**. |
| 13 | **Settings** | Opens the Settings window (Chapter 10). |
| 14 | **Help** | Shows information about PiDroid and this manual. |
| 15 | **QSO Log** | Opens the list of stations PiDroid has heard (Chapter 9). |

If PiDroid has a problem with your microphone or speaker, a red or amber message appears along the bottom of the window. Chapter 11 lists the messages.

# 6. Linking to a reflector

## 6.1 Choosing a reflector

PiDroid keeps a list of YSF reflectors. It downloads the list from the internet and keeps a copy, so it is available even when you are offline. The box shows **Downloading reflector list...** until the list is ready.

- Click the arrow to scroll the list, or
- Click in the box and **type part of a name or number**. The list narrows as you type.

When you pick one, PiDroid remembers it for next time.

> **Test first.** The **Parrot** reflector (US-PA Parrot, 22022) plays your own voice back to you. Use it to check your headset without calling anyone.

The default reflector is **US-XLX979 (87708)**.

## 6.2 Linking

Click **Link**. The top status light shows **Connecting...** and then green **Connected**. If the reflector does not answer within about 8 seconds, it shows **No reply from reflector**.

## 6.3 Changing reflector

The Reflector box is locked while you are linked. To change: click **Unlink**, choose the new reflector, then click **Link**.

## 6.4 Entering a reflector by hand

If the reflector you want is not in the list, open **Settings**, **General** tab. Type its address in **Reflector Host** and its number in **Port**. YSF reflectors normally use port 42000.

## 6.5 Linking automatically at start

On the **YSF** tab in Settings, tick **Enable at Start**. PiDroid then links to the **Default Reflector Host** and **Default Port** each time it starts.

# 7. Transmitting

![Figure 7.1. Linked and ready.](images/main_linked.png){width=4.8in}

## 7.1 Keying up

Hold down **PTT** with the mouse, or **hold the space bar**. Speak after you hear the short **beep**. Release to stop.

- **PTT only works while you are linked.**
- While you transmit you do not hear other stations.
- Your transmission shows in **Last Heard** in red, with `TX` in the **To** column.
- PiDroid has **no transmit time limit**. Release PTT when you finish.

## 7.2 The space bar

The space bar works as PTT whenever the PiDroid window is active, except while you are typing in a text box (such as the callsign). If the PiDroid window loses focus while you are holding the space bar, PiDroid stops transmitting so it is never left keyed.

## 7.3 Your voice level

While you transmit, the **Audio Level** dial shows your microphone level in dBFS (the scale runs from -60 to 0).

- **Good:** normal speech reaches the middle to upper part of the dial, roughly -24 to -12.
- **Too quiet:** the needle hardly moves above -48. Received audio will sound grainy. Raise **Input Volume** in Settings, or the microphone volume in the system Sound settings.
- **Too loud:** the needle sits in the red and the **CLIP** light flashes. Turn the microphone volume down a little.

## 7.4 Automatic Level Control (ALC)

PiDroid has an **Automatic Level Control**. It raises quiet voices and lowers loud ones so that you sound at a steady level to everyone. It is on by default. The number next to **ALC:** is the gain it is applying. If that number stays high (above about 10x) while you speak normally, your microphone is too quiet: turn it up.

You can switch it off with **Use Automatic Level Control** on the **Audio** tab.

# 8. Receiving

Received voice plays through your headset or speaker. While someone is talking:

- **RX:** reads *active*.
- **Current Call** shows who is talking, who they called, and whether the call is to a *Group* or an *Individual*.
- The station is added to **Last Heard** in green.
- The dial shows the level of the received audio.

**Mute speaker** silences the audio without leaving the reflector.

PiDroid holds a small amount of audio in reserve to smooth out irregular internet delivery. This adds a small delay, about a fifth of a second. If your internet connection is poor (for example weak Wi-Fi) the audio can still break up. A wired connection helps.

## 8.1 Last Heard

The **Last Heard** list shows the newest station at the top. Columns are **Time** (UTC), **Callsign**, **To** and **Dur** (minutes:seconds). Green is a station you heard. Red is you.

**Click a callsign** to open that station's page on QRZ.com in your web browser. Move the mouse over a callsign to see a tip.

# 9. The QSO Log

![Figure 9.1. The QSO Log window.](images/qso_log.png){width=5.2in}

Click **QSO Log** to see the stations PiDroid has heard.

| # | Part | What it does |
|:-:|:-----|:-------------|
| 1 | Notice | A reminder: these are stations PiDroid **heard**, not confirmed two-way contacts. |
| 2 | List | One row per station heard, newest first. |
| 3 | Column headings | Date (UTC), Start, Dur (s), Callsign, To, Reflector and Mode. |
| 4 | Summary line | How many records there are, and where the file is kept. |
| 5 | **Remove selected** | Deletes the rows you have selected from the file, after asking you to confirm. Select several rows with the Ctrl or Shift key. |
| 6 | **Show file location** | Opens the folder that holds the file. |
| 7 | **Close** | Closes the window. |

## 9.1 What is recorded

PiDroid adds a record each time a station finishes talking and it was heard for at least half a second. It does **not** record your own transmissions. Each record has the callsign, date and start and end time (UTC), the reflector, who it was called to, and the mode (`DIGITALVOICE` / `C4FM`).

## 9.2 The log file

The log is a standard **ADIF** file at:

```
~/.local/share/pidroid/qso.adi
```

Most logging programs can import ADIF.

## 9.3 Before you use it for awards or LoTW

PiDroid records stations it **heard**. It does not know whether you worked them. Before you submit anything to LoTW or another award programme:

- Remove every row for a station you did not actually work. Use **Remove selected**.
- A reflector link has no radio band, so **no band is recorded**. Add the band in the TQSL editor or in your logging program before you sign.

## 9.4 Turning logging off

To stop PiDroid writing the log, see Chapter 14.

# 10. Settings

Click **Settings** and use the three tabs. Click **OK** when you are done.

## 10.1 General tab

![Figure 10.1. General tab.](images/set_general.png){width=2.9in}

| # | Setting | What it does |
|:-:|:--------|:-------------|
| 1 | **Callsign** | Your callsign. Required. PiDroid will not link without it. |
| 2 | **Reflector List** | The same searchable list as on the main window. |
| 3 | **Reflector Host** | The address of the reflector. Filled in when you pick one from the list. You can type an address by hand. |
| 4 | **Port** | The reflector's port number. Normally 42000. |

## 10.2 Audio tab

![Figure 10.2. Audio tab.](images/set_audio.png){width=2.9in}

| # | Setting | What it does |
|:-:|:--------|:-------------|
| 1 | **Microphone** | Which microphone to use. **(system default)** follows your system Sound settings. |
| 2 | **Speaker / Headset** | Which output to use. **(system default)** follows your system Sound settings. |
| 3 | **Advanced...** | Shows every audio device on the computer so you can choose one by name. |
| 4 | **Use Automatic Level Control** | Keeps your transmitted level steady. Recommended. |
| 5 | **Input Volume** | Microphone level inside PiDroid. |
| 6 | **Output Volume** | Playback level inside PiDroid. If this slider does not change how loud the headset is, use the volume control in the system taskbar. |

Changes to the audio devices take effect the next time you **Link**.

## 10.3 YSF tab

![Figure 10.3. YSF tab.](images/set_ysf.png){width=2.9in}

| # | Setting | What it does |
|:-:|:--------|:-------------|
| 1 | **Default Reflector Host** | The reflector PiDroid links to at start, if **Enable at Start** is ticked. |
| 2 | **Default Port** | Its port number. Normally 42000. |
| 3 | **Enable at Start** | Link automatically when PiDroid starts. |

Settings are stored in `~/.config/pidroid.ini`.

# 11. Messages and status lights

## 11.1 The two status lights

| Light | Text | Meaning |
|:------|:-----|:--------|
| Top | **Disconnected** | You are not linked. |
| Top | **Connecting...** | PiDroid has asked the reflector to accept it and is waiting. |
| Top | **Connected** (green) | You are linked and the reflector is answering. |
| Top | **No reply from reflector** | The reflector did not answer within about 8 seconds. |
| Top | **No response (N s)** | You were linked, but the reflector has been silent for N seconds. Check your internet. |
| Bottom | **Vocoder: --** | Not linked, so the DVStick30 is not in use. |
| Bottom | **DVStick30 ready** (green) | The DVStick30 was found and started. |
| Bottom | **Vocoder not found** | PiDroid cannot use the DVStick30. See Chapter 12. |

## 11.2 Messages along the bottom of the window

A red message is a problem. An amber message is a warning. Several can show at once, separated by `|`. They clear when you Unlink.

| Message | Meaning and what to do |
|:--------|:-----------------------|
| `Audio output "..." not found - using system default` | The speaker you chose is not plugged in, so PiDroid used the default. Plug it in or choose another in Settings. |
| `Microphone "..." not found - using system default` | The same, for the microphone. |
| `Microphone would not open - using system default` | The chosen microphone was busy. PiDroid switched to the default. |
| `Microphone cannot be opened - device busy or unavailable` | PiDroid cannot use any microphone. Close other programs that use it, or check the headset. |
| `No usable microphone device` | No microphone was found. Plug in your headset. |

## 11.3 Other messages

| Message | Meaning and what to do |
|:--------|:-----------------------|
| **Callsign needed** | A box that appears when you click Link with no callsign. Enter it in Settings. |
| **List unavailable** (in the reflector box) | The reflector list could not be downloaded and there is no saved copy. Type the reflector address in Settings. |

# 12. Troubleshooting

| Problem | What to check |
|:--------|:--------------|
| **"Vocoder not found"** | 1. Is the DVStick30 plugged in? In a terminal, type `lsusb \| grep 0403:6015`. If nothing is printed, the system cannot see it. Try another USB port. 2. Type `ls /dev/ttyUSB*`. You should see a device such as `/dev/ttyUSB0`. 3. Type `groups`. The list must include **dialout**. If it does not, run `sudo usermod -aG dialout $USER`, then log out and back in. 4. Another program may be using the stick. The installer offers to turn off ModemManager and brltty, which are known to grab it. |
| **No sound when others talk** | Is **Mute speaker** ticked? Is the right output chosen on the Audio tab? Is the system volume up? In a terminal, `aplay -l` lists the playback devices. |
| **Others cannot hear me** | Does the dial move when you talk? If not, check the microphone on the Audio tab and in the system Sound settings. In a terminal, `arecord -l` lists the capture devices. |
| **Sound is too quiet or too loud** | See section 7.3. |
| **Audio breaks up** | Usually the internet. Try a wired connection, or get closer to the Wi-Fi. A different reflector may help. |
| **PTT does nothing** | You must be linked (top light green). |
| **The space bar types a space instead of keying** | You are typing in a text box. Click in the main window, away from the box. |
| **"No reply from reflector"** | Check the internet. The reflector may be down: try another. |
| **The beep is late** | Update to the newest package. Earlier builds could be slow on computers with many audio devices. |

# 13. Files, logs and getting help

| What | Where |
|:-----|:------|
| Settings | `~/.config/pidroid.ini` |
| PiDroid program log | `~/.local/share/pidroid/pidroid.log` |
| The previous run's log | `~/.local/share/pidroid/pidroid.log.1` |
| QSO log (ADIF) | `~/.local/share/pidroid/qso.adi` |
| Installer log | `~/pidroid_install_<date>.log` |

To report a problem, send **pidroid.log** (and **pidroid.log.1** if the problem happened on the run before) to K5GDE. Please also say what you were doing and what you saw. The **Show log** button shows the same messages as they happen.

## 13.1 Contact

| How | Where |
|:----|:------|
| Project page | github.com/johnwileyf1/PiDroid |
| Report a problem | github.com/johnwileyf1/PiDroid/issues |
| Email | john.wileyf1@gmail.com |
| QRZ | K5GDE (qrz.com/db/K5GDE) |

# 14. Advanced settings

These are for people who like to tune things. They may change in later versions. Start PiDroid from a terminal with the setting in front of the command. For example:

```
PIDROID_ALC_TARGET_DBFS=-22 ~/dev/pidroid/v1.0/run_pidroid.sh
```

| Setting | Default | What it does |
|:--------|:--------|:-------------|
| `PIDROID_ALC_TARGET_DBFS` | -20 | The level the ALC aims for on your voice, in dBFS. |
| `PIDROID_ALC_MAX_GAIN_DB` | 12 | The most boost the ALC may add, in dB. |
| `PIDROID_ALC_GATE_DBFS` | -48 | Below this microphone level the ALC holds its gain, so pauses do not bring up background noise. |
| `PIDROID_QSO_LOG` | on | Set to `0` to stop PiDroid writing the QSO log. |
| `PIDROID_QSO_LOG_ECHO` | off | Set to `1` to also log your own transmissions (for example when testing on the Parrot). |

# 15. Removing PiDroid

Delete these:

```
rm -rf ~/dev/pidroid/v1.0
rm -f  ~/.local/share/applications/pidroid.desktop
rm -f  ~/.config/pidroid.ini
rm -rf ~/.local/share/pidroid
```

The last line also deletes your QSO log, so copy `qso.adi` somewhere first if you want to keep it. The installer's other programs (such as the Qt libraries) are ordinary system packages and can stay.

# 16. Licence and credits

PiDroid was written by **K5GDE** and **N5RWK**.

It includes code from **G4KLX's YSFClients** (YSFFICH, YSFConvolution, CRCenc and Golay24128, with contributions by CA6JAU). Golay24128 also carries a 2002 notice by Robert H. Morelos-Zaragoza. PiDroid is distributed under the **GNU General Public License, version 2 or (at your option) any later version**, and comes with no warranty. It uses the Qt 5 toolkit (LGPL) from your system. The package contains the notice (`NOTICE.txt`) and the licence text (`COPYING`).

## 16.1 Privacy: what PiDroid connects to

PiDroid sends no telemetry and has no accounts. Your callsign, settings and QSO log stay on your Pi. It makes only these connections:

| To | Why | When |
|:---|:----|:-----|
| Your YSF reflector | The radio traffic itself | While linked |
| www.pistar.uk (https) | The public list of YSF reflectors | At most every 24 hours |
| cloudflare-dns.com (https) | Look up a reflector given as a host name | Only when needed |
| qrz.com | Show a station's page | Only when you click a callsign (opens in your browser) |

# Appendix A. Keyboard and mouse summary

| Action | How |
|:-------|:----|
| Transmit | Hold **PTT**, or hold the **space bar** |
| Stop transmitting | Release |
| Search the reflector list | Click in the Reflector box and type |
| Look up a station | Click its callsign in Last Heard |
| Select several QSO Log rows | Hold **Ctrl** or **Shift** while clicking |

# Appendix B. Glossary

| Term | Meaning |
|:-----|:--------|
| **ADIF** | Amateur Data Interchange Format. A standard file format for amateur radio logs. |
| **ALC** | Automatic Level Control. Keeps your transmitted level steady. |
| **AMBE** | The voice coding that YSF uses. The DVStick30 does the work. |
| **C4FM** | The radio modulation YSF uses. It is recorded in the QSO Log as the mode. |
| **dBFS** | Decibels relative to full scale. 0 is the loudest the system can carry. |
| **DVStick30** | A USB device that converts voice to and from AMBE digital voice. |
| **LoTW** | Logbook of The World. A confirmation service for contacts. |
| **Parrot** | A reflector that plays your own voice back to you. Used for testing. |
| **PTT** | Push to talk. |
| **QSO** | A contact between two stations. |
| **Reflector** | An internet server that passes voice between everyone linked to it. |
| **YSF** | Yaesu System Fusion. |
