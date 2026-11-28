---
title: "PiDroid Quick Start Guide"
subtitle: "Version 1.0 — YSF digital voice for the Raspberry Pi"
author: "K5GDE and N5RWK"
---

# Before you start

You need all of these:

- A Raspberry Pi (4, 400, 5 or 500) running Raspberry Pi OS with the desktop, or a PC running Ubuntu.
- A **DVStick30** plugged into a USB port. PiDroid uses it to turn your voice into digital audio and back.
- A **USB headset** (or a USB sound card with a microphone).
- An internet connection, Wi-Fi or Ethernet.
- PiDroid installed. If it is not, follow the **README.txt** that came with it first.
- Your **amateur radio licence**. PiDroid sends your voice over the air network under your callsign.

> **Please read.** PiDroid is amateur radio software written by hams for hams. It is **not** a certified or warranted emergency communications system. Have another way to communicate, and check that it meets your agency's requirements before you rely on it for served-agency work.

# Step 1 — Start PiDroid

Open the menu and search for **PiDroid**. You can also type this in a terminal:

```
~/dev/pidroid/v1.0/run_pidroid.sh
```

If the installer told you to log out and back in, do that first.

![Figure 1. The PiDroid window when you first start it. The numbers are the steps below.](images/main_quickstart.png){width=5.0in}

| # | Where to look | Step |
|:-:|:--------------|:-----|
| 1 | **Settings** button | Step 2: enter your callsign |
| 2 | **Reflector** box | Step 3: choose where to link |
| 3 | **Link** button | Step 4: connect |
| 4 | **PTT** button | Step 5: talk |
| 5 | **Status lights** | Check they are green |

# Step 2 — Enter your callsign

PiDroid has no built-in callsign. It will not link until you set yours.

1. Click **Settings** (1).
2. On the **General** tab, type your callsign in the **Callsign** box.
3. Click **OK**.

![Figure 2. Settings, General tab. Type your callsign in box 1.](images/set_general.png){width=2.9in}

# Step 3 — Choose a reflector

A *reflector* is a server on the internet that passes voice between everyone linked to it.

Click the **Reflector** box (2) and pick one. You can also click in the box and **type part of a name** to search the list. The first time, PiDroid downloads the list, which can take a few seconds.

**For your first test, choose the Parrot.** Type `Parrot` and pick **US-PA Parrot (22022)**. The Parrot plays your voice back to you, so you can check everything without bothering anyone.

# Step 4 — Link

Click **Link** (3). The top status light changes to **Connecting...** and then to green **Connected**. The bottom light should read **DVStick30 ready**.

![Figure 3. Linked. 1: both lights are green. 2: Link is greyed out and Unlink is ready. 3: your own transmission appears in Last Heard in red. 4: RX and TX status.](images/main_linked.png){width=5.0in}

# Step 5 — Test with the Parrot

1. Keep your headset volume low to start.
2. **Press and hold** the **PTT** button (4), or **hold the space bar**.
3. Wait for the short **beep**, then speak for a few seconds: *"This is K5GDE testing."*
4. **Release.** A moment later the Parrot plays your voice back. That is the **Parrot replay**.

If you hear yourself, PiDroid is working in both directions. The dial shows your voice level while you talk: normal speech should reach the middle to upper part of the dial and should not stay in the red.

# Step 6 — Go on the air

1. Click **Unlink**.
2. Choose a real reflector. **US-XLX979** is the default.
3. Click **Link**.
4. **Listen first.** Stations that are heard appear in the **Last Heard** list on the right.
5. When the channel is quiet, hold **PTT** (or the space bar), wait for the beep, and say your callsign.

PiDroid has no transmit time limit, so release PTT when you finish.

# Step 7 — Finish

Click **Unlink**, then close the window.

# Handy things to know

| To do this | Do this |
|:-----------|:--------|
| Talk without the mouse | Hold the **space bar** |
| Silence the speaker | Tick **Mute speaker** (talking still works) |
| Look up a station | Click its **callsign** in Last Heard: its QRZ.com page opens |
| See who you heard | Click **QSO Log** |
| See program messages | Click **Show log** |
| Change the headset or microphone | **Settings**, then the **Audio** tab |

# If something does not work

| What you see | What to do |
|:-------------|:-----------|
| "Callsign needed" | Enter your callsign in Settings (Step 2). |
| Link stays on "Connecting..." then says "No reply from reflector" | Check your internet. Try another reflector. |
| Bottom light says "Vocoder not found" | Plug in the DVStick30 and click Unlink, then Link. If it still fails, see the Users Manual, Troubleshooting. |
| No sound | Check the Audio tab, and that **Mute speaker** is off. |
| PTT does nothing | You must be linked (the top light green). |

PiDroid keeps a log at `~/.local/share/pidroid/pidroid.log`. If you need help, open an issue at github.com/johnwileyf1/PiDroid/issues, or send that file to john.wileyf1@gmail.com (K5GDE), and say what you were doing.

73 de K5GDE and N5RWK
