---
title: "PiDroid Quick Start Guide"
subtitle: "Version 3.0.3 — YSF and DMR digital voice for the Raspberry Pi and Linux"
author: "K5GDE and N5RWK"
---

# Before you start

You need all of these:

- A Raspberry Pi (4, 400, 5 or 500) running Raspberry Pi OS with the desktop, or a PC running Ubuntu or another Linux system with a desktop (see the Users Manual, Chapter 2).
- A **DVStick30** plugged into a USB port. PiDroid uses it to turn your voice into digital audio and back.
- A **USB headset** (or a USB sound card with a microphone).
- An internet connection, Wi-Fi or Ethernet.
- PiDroid installed. If it is not, follow the **README.txt** that came with it first.
- Your **amateur radio licence**. PiDroid sends your voice over the air network under your callsign.

For **DMR** you also need:

- A **DMR ID** registered for your callsign at RadioID.net.
- A **BrandMeister account** and its **hotspot security password**.

If you do not have these yet, section 2.1 of the Users Manual shows how to get them. Start a day or two ahead, because people check each step.

For **YSF** you need nothing more.

> **Please read.** PiDroid is amateur radio software written by hams for hams. It is **not** a certified or warranted emergency communications system. Have another way to communicate, and check that it meets your agency's requirements before you rely on it for served-agency work.

# Step 1 — Start PiDroid

Open the menu and search for **PiDroid**. You can also type this in a terminal:

```
~/dev/pidroid/v3.0.3/run_pidroid.sh
```

If the installer told you to log out and back in, do that first.

The first time PiDroid starts, the **Settings** window opens by itself. Nothing is filled in for you: PiDroid has no built-in callsign, reflector or password.

![Figure 1. The PiDroid window in YSF mode. The numbers are the steps below.](images/main_quickstart.png){width=5.0in}

| # | Where to look | Step |
|:-:|:--------------|:-----|
| 1 | **Settings** button | Step 2: enter your callsign |
| 2 | **Reflector** box | Step 3: choose where to link (YSF) |
| 3 | **Link** button | Step 4: connect |
| 4 | **PTT** button | Step 5: talk |
| 5 | **Status lights** | Check they are green |

# Step 2 — Enter your callsign

1. In **Settings**, on the **General** tab, type your callsign in the **Callsign** box.
2. Next to **Start in**, choose the mode PiDroid opens in: **YSF**, **DMR**, or **Ask me each time**.
3. Click **OK**.

![Figure 2. Settings, General tab. Type your callsign in box 2. Box 1 sets the mode PiDroid opens in.](images/set_general.png){width=2.9in}

You can switch between YSF and DMR at any time with the **YSF** and **DMR** buttons at the bottom of the main window.

# Step 3 — Choose where to link

Pick your mode and follow the matching part.

## YSF: choose a reflector

A *reflector* is a server on the internet that passes voice between everyone linked to it.

Click the **Reflector** box and pick one. You can also click in the box and **type part of a name** to search the list. The first time, PiDroid downloads the list, which can take a few seconds.

**For your first test, choose the Parrot.** Type `Parrot` and pick **US-PA Parrot (22022)**. The Parrot plays your voice back to you, so you can check everything without bothering anyone.

## DMR: enter your details, then choose a talkgroup

1. Click **Settings**, then the **DMR** tab.
2. Enter your **DMR ID**.
3. Enter your **BrandMeister hotspot security password**. PiDroid keeps it in its settings file as plain text, so keep your computer's account private. Clear the box to remove it.
4. Check the **Master Host**. The one shown, 3102, is **only an example**: choose the BrandMeister master for your region.
5. Click **OK**, then click the **DMR** button at the bottom of the main window.

In the **TG** box, pick a talkgroup, or **type its number or part of its name** and press Enter.

**For your first test, use the Parrot.** Pick **9990 Parrot (private call)**. The Parrot plays your voice back to you.

> **Talkgroup 0** means "no talkgroup": you only hear the static talkgroups set on your BrandMeister account, and PTT is refused until you pick a real talkgroup.

# Step 4 — Link

Click **Link**. The left status light changes to **Connecting...** and then to green **Connected**. The right light should read **DVStick30 ready**.

In DMR mode, Link logs in to the BrandMeister master, and **Unlink** logs out.

![Figure 3. Linked. 1: both lights are green. 2: Link is greyed out and Unlink is ready. 3: your own transmission appears in Last Heard in red, and stations you hear in green. 4: TX and RX status.](images/main_linked.png){width=5.0in}

# Step 5 — Test with the Parrot

1. Keep your headset volume low to start.
2. **Press and hold** the **PTT** button, or **hold the space bar**.
3. Wait for the short **beep**, then speak for a few seconds: *"This is K5GDE testing."*
4. **Release.** A moment later the Parrot plays your voice back.

If you hear yourself, PiDroid is working in both directions. The dial shows the level you are sending while you talk: normal speech should move the needle around the small amber mark, and it drops back between words.

# Step 6 — Go on the air

1. Click **Unlink**.
2. Choose a real reflector (YSF) or talkgroup (DMR).
3. Click **Link**.
4. **Listen first.** Stations that are heard appear in the **Last Heard** list on the right.
5. When the channel is quiet, hold **PTT** (or the space bar), wait for the beep, and say your callsign.

In DMR mode, PiDroid will not let you key up while another station is talking: it shows *The channel is busy*. A DMR transmission also stops by itself after **120 seconds**. Release PTT and key again to carry on.

# Step 7 — Log a contact

PiDroid never logs a contact by itself. After you have talked with a station, a bar appears under the window:

> **Log QSO with W5ABC (John)?**  **[Yes, log it]**  **[No]**

The bar glows amber and pulses for a few seconds, then stays until you answer. **Yes** writes the contact to your QSO log. **No** does not, and PiDroid will not ask about that station again today.

You can also click any callsign in **Last Heard** and choose **Log QSO with this station**. See the QSO Log with the **QSO Log** button.

# Step 8 — Finish

Click **Unlink**, then close the window.

# Handy things to know

| To do this | Do this |
|:-----------|:--------|
| Talk without the mouse | Hold the **space bar** |
| Silence the speaker | Tick **Mute speaker** (talking still works) |
| Switch between YSF and DMR | Click **YSF** or **DMR** at the bottom (PiDroid asks before it unlinks) |
| Look up a station, log it, or see past contacts | Click its **callsign** in Last Heard and choose from the menu |
| See your contacts | Click **QSO Log** |
| See program messages | Click **Show log** |
| Change the headset or microphone | **Settings**, then the **Audio** tab |

A small green check mark beside a callsign in Last Heard means you have worked that station before.

# If something does not work

| What you see | What to do |
|:-------------|:-----------|
| "Callsign needed" | Enter your callsign in Settings (Step 2). |
| "DMR ID needed" or "DMR password needed" | Fill in the **DMR** tab in Settings (Step 3). |
| Link stays on "Connecting..." then says "No reply from reflector" (YSF) or "No reply from master" (DMR) | Check your internet. Try another reflector, or check the master host on the DMR tab. |
| Bottom light says "Vocoder not found" | Plug in the DVStick30 and click Unlink, then Link. If it still fails, see the Users Manual, Troubleshooting. |
| "The channel is busy" | Another station is talking. Wait for them to finish. |
| "Pick a talkgroup (not 0)" | Choose a talkgroup in the TG box before you transmit. |
| No sound | Check the Audio tab, and that **Mute speaker** is off. |
| PTT does nothing | You must be linked (the left light green). |

PiDroid keeps a log at `~/.local/share/pidroid/pidroid.log`. It is in a hidden folder: in the file manager open your home folder and press Ctrl+H, or in a terminal type `ls ~/.local/share/pidroid/`. If you need help, open an issue at github.com/johnwileyf1/PiDroid/issues, or send that file to john.wileyf1@gmail.com (K5GDE), and say what you were doing. The log never contains your password.

73 de K5GDE and N5RWK
