---
title: "PiDroid Users Manual"
subtitle: "Version 3.0.3 — YSF and DMR digital voice for the Raspberry Pi and Linux"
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
| 6 | Linking: YSF reflectors and DMR talkgroups |
| 7 | Transmitting |
| 8 | Receiving and Last Heard |
| 9 | Logging contacts and the QSO Log |
| 10 | Settings |
| 11 | Messages and status lights |
| 12 | Troubleshooting |
| 13 | Files, logs and getting help |
| 14 | Advanced settings |
| 15 | Removing PiDroid |
| 16 | Licence, credits and privacy |
| A | Keyboard and mouse summary |
| B | Glossary |

# 1. About PiDroid

## 1.1 What PiDroid does

PiDroid is a **YSF (Yaesu System Fusion) and DMR (BrandMeister) digital voice client** for the Raspberry Pi and other Linux computers. It lets you talk with other amateur radio operators over the internet, using your own headset.

- In **YSF** mode it connects to a **reflector**, an internet server that passes voice between everyone linked to it. Stations on the same reflector hear each other, whether they are on a PC, a phone, or a radio through a hotspot or repeater.
- In **DMR** mode it logs in to a **BrandMeister master server** and listens to and talks on a **talkgroup**, the same way a DMR radio does through a hotspot or repeater.

PiDroid uses a **DVStick30** (a small USB device) to convert your voice to the digital form that YSF and DMR use, and to convert received audio back to sound.

## 1.2 What PiDroid is not

- It is **not a radio.** It does not transmit on the air by itself. It puts your voice on the internet.
- It supports **YSF and DMR (BrandMeister)**. **D-STAR** and **FCS rooms** are **not yet available in PiDroid v3.0.3**. The D-STAR button is greyed out.
- It is **not a hotspot.** PiDroid uses BrandMeister's terminal protocol, which is meant for software with no radio of its own. BrandMeister's own rules apply to your use of the network.
- It needs the **DVStick30**. There is no software voice encoder.
- It is **not a certified emergency communications system**.

## 1.3 Safety and emergency-use notice

> PiDroid is amateur radio software written by hams for hams. It is **not** a certified, tested or warranted emergency communications system. If you use it for emergency or served-agency work, you are responsible for checking that it meets your agency's own requirements, and for having another way to communicate. It comes with **no warranty of any kind**.

You must hold a valid amateur radio licence to transmit with PiDroid. You are responsible for following the rules of your licence, of the reflector or talkgroup you use, and of BrandMeister.

# 2. What you need

| You need | Notes |
|:---------|:------|
| A computer | PiDroid was built for the Raspberry Pi (4, 400, 5 or 500) running Raspberry Pi OS with the desktop (Debian 12 or 13), and it also runs on a PC running Ubuntu 22.04 or 24.04. Those are the systems it has been tested on. Other Debian-based Linux systems should work with the installer. On any other Linux system you can build PiDroid from the source: it needs Qt 5 and CMake. A desktop session is required. |
| A screen | At least 1024 × 600 pixels, which is the size of the common 7-inch Raspberry Pi display, or larger. PiDroid opens inside the screen and you can enlarge the window. Smaller screens are not supported yet. |
| A DVStick30 | Plugged into a USB port before you start PiDroid. |
| A headset | A USB headset with a microphone, or a USB sound card with a microphone and speaker. |
| An internet connection | Wi-Fi or Ethernet. PiDroid uses ordinary outgoing internet traffic, so you normally do not need to change your router. A wired connection gives the best DMR audio. |
| Your callsign | Entered in Settings. |
| For DMR: a DMR ID | Registered for your callsign at RadioID.net (section 2.1). |
| For DMR: a BrandMeister password | The **hotspot security password** of your BrandMeister account (section 2.1). |

## 2.1 Getting a DMR ID and a BrandMeister password

You need this only for DMR. YSF needs none of it. You do it once, from any web browser, and it is best to start a day or two ahead, because a person checks each step.

**Step A. Get a DMR ID at RadioID.net**

1. Go to **radioid.net** and create an account (**Register**).
2. Apply for a DMR ID with your callsign. RadioID.net checks that your amateur licence is genuine, and may ask for a copy of it. A person does the check, so it is not instant.
3. When it is approved, your RadioID.net account shows your DMR ID, a seven-digit number. In the United States it starts with **3**. If you have an older US ID that starts with **1**, ask RadioID.net support to replace it with one that starts with **3**.
4. Keep the email address on your RadioID.net account up to date. RadioID.net now emails you once a year to ask you to confirm your ID. If you do not answer, the ID is turned off.

**Step B. Create a BrandMeister account**

1. Wait a few minutes after your DMR ID is issued, so that BrandMeister can receive it.
2. Go to **brandmeister.network** and click **Register** at the top right. Choose a personal user account and fill in the form with your callsign, your DMR ID and your email address.
3. Click the link in the confirmation email. A BrandMeister volunteer then reviews your account and switches it on. This can take a day or two, and you are told by email.

**Step C. Set your hotspot security password**

1. Log in at **brandmeister.network**.
2. Click your **callsign** at the top right, then **SelfCare**.
3. At the bottom of the page, tick **Hotspot Security**. A password box appears. Type a password of your own choosing and click **Save**.
4. Enter your DMR ID and this password on PiDroid's DMR tab (section 10.4).

Three things to know:

- The hotspot security password is **not** the password you log in to the BrandMeister website with. PiDroid needs the hotspot one. It is case sensitive.
- If you have more than one DMR ID, the password is set for each ID separately.
- PiDroid keeps the password in its settings file as plain text (section 10.4), so choose one you use nowhere else.

The web sites change their screens from time to time. If what you see differs, the BrandMeister help pages at **help.brandmeister.network** and the RadioID.net support page have the current steps.

# 3. Installing and updating

## 3.1 Installing

PiDroid comes as a package containing an installer script. The **README.txt** in the package has the exact steps. In short:

1. Unpack the package.
2. Open a terminal in the unpacked folder and run `./pidroid_setup.sh`.
3. Answer the questions. The installer asks for your callsign and for your password (to install the programs PiDroid needs).
4. Wait while it builds PiDroid. This takes about 5 to 15 minutes on a Raspberry Pi, and less on a faster PC.
5. If the installer says to log out and back in, do so. This gives you permission to use the DVStick30.

The installer puts PiDroid in `~/dev/pidroid/v3.0.3` and adds a **PiDroid** entry to your menu.

## 3.2 Updating

Run the installer from the newer package. If PiDroid is already installed, the installer asks whether to **move the old copy aside**. Answer **y**. Your old copy is kept with a name ending in `.bak.<date>`. Your settings and your QSO log are kept, because they live in your home folder and not in the program folder.

If you used PiDroid 1.0, 2.0, 3.0, 3.0.1 or 3.0.2, version 3.0.3 installs beside it in its own folder and uses the same settings file and the same QSO log, so your callsign, your YSF and DMR settings and your logged contacts carry over. Contacts that version 1.0 logged appear in the QSO Log marked **heard**.

# 4. First start

Start PiDroid from the menu (search for **PiDroid**), or in a terminal:

```
~/dev/pidroid/v3.0.3/run_pidroid.sh
```

The first time, the **Settings** window opens by itself. PiDroid has no built-in callsign, reflector, DMR ID or password, so nothing is filled in.

1. On the **General** tab, enter your callsign. PiDroid will not link until a callsign is set.
2. Next to **Start in**, choose the mode PiDroid opens in (see section 10.1).
3. On the **Audio** tab, leave both devices on **(system default)**, or choose your headset.
4. For DMR, open the **DMR** tab and enter your DMR ID and password (section 10.4).
5. Click **OK**.
6. Choose a reflector or talkgroup and click **Link**. Chapter 6 explains how.

The Quick Start Guide walks through a first test on the Parrot.

# 5. A tour of the main window

PiDroid opens inside the screen it starts on. You can make the window larger, and the dial and the Last Heard list grow with it. The smallest size is about 940 × 400 pixels, so the window needs a screen of at least 1024 × 600.

![Figure 5.1. The main window in YSF mode, with each part numbered.](images/main_tour.png){width=5.2in}

| # | Part | What it does |
|:-:|:-----|:-------------|
| 1 | **Connection** line | Shows the reflector or master address, and the local port PiDroid is using, once you are linked. Shows `Connection: --` when you are not. |
| 2 | **Status lights** | The left light shows the link to the reflector or master. The right light shows the DVStick30. See Chapter 11. |
| 3 | **Reflector** box | Choose a reflector, or type to search the list. It is locked while you are linked. |
| 4 | **Link** | Connects to the chosen reflector. |
| 5 | **Unlink** | Disconnects. It is only available while you are linked. |
| 6 | **Audio Level** dial | Shows the level you are sending while you transmit (the amber mark is the level the Automatic Level Control aims for), and how loud the received audio is while you listen. The **CLIP** light comes on when a level is too high. |
| 7 | **TX / RX / ALC** line | `TX:` is *active* while you transmit. `RX:` is *active* while you receive. `ALC:` shows the automatic gain (for example `3.2x`) while you transmit. |
| 8 | **Mute speaker** | Silences received audio. It does not affect transmit or the dial. |
| 9 | **Current Call** | Shows who is talking and to whom, for example `Call: N5RWK → ALL (Group)`. |
| 10 | **PTT** | Hold it to transmit. Release it to listen. |
| 11 | **Last Heard (UTC)** | A list of recent stations: time, callsign, who they called, and how long they talked. |
| 12 | **Show log** | Shows or hides a panel of program messages under the window. The button then reads **Hide log**. |
| 13 | **Settings** | Opens the Settings window (Chapter 10). |
| 14 | **Help** | Shows information about PiDroid and this manual. |
| 15 | **QSO Log** | Opens your log of confirmed contacts (Chapter 9). |
| 16 | **Mode buttons** | **YSF** and **DMR** switch mode. **D-STAR** is greyed out: it is not yet available in PiDroid v3.0. The current mode is also shown as a badge at the top. |

## 5.1 The main window in DMR mode

![Figure 5.2. The main window in DMR mode.](images/main_dmr.png){width=5.2in}

In DMR mode the **Reflector** box is replaced by these:

| Part | What it does |
|:-----|:-------------|
| **Master** | The BrandMeister master you set in Settings. Change it there, not here. |
| **TG** box | The talkgroup. Pick one from the list, or type its number or part of its name (for example `Texas`) and press Enter. |
| **Update** button (the circular arrow) | Updates the list of talkgroup names from BrandMeister now. PiDroid also does this by itself about once a week. |
| **Link** / **Unlink** | Log in to the master, and log out. |

If PiDroid has a problem with your microphone or speaker, a red or amber message appears along the bottom of the window. Chapter 11 lists the messages.

# 6. Linking: YSF reflectors and DMR talkgroups

## 6.1 Switching mode

Click **YSF** or **DMR** at the bottom of the window. If you are linked, PiDroid asks **Unlink and switch?** first. To switch to DMR you need your DMR ID entered in Settings.

If you set **Start in** to **Ask me each time**, PiDroid asks which mode to use every time it starts. Tick **Don't ask again** in that box to make it remember your choice. The **Start in** setting brings the question back.

## 6.2 YSF: choosing a reflector

PiDroid keeps a list of YSF reflectors. It downloads the list from the internet and keeps a copy, so it is available even when you are offline. The box shows **Downloading reflector list...** until the list is ready.

- Click the arrow to scroll the list, or
- Click in the box and **type part of a name or number**. The list narrows as you type.

When you pick one, PiDroid remembers it for next time.

> **Test first.** The **Parrot** reflector (US-PA Parrot, 22022) plays your own voice back to you. Use it to check your headset without calling anyone.

Click **Link**. The left status light shows **Connecting...** and then green **Connected**. If the reflector does not answer within about 8 seconds, it shows **No reply from reflector**.

The Reflector box is locked while you are linked. To change: click **Unlink**, choose the new reflector, then click **Link**.

If the reflector you want is not in the list, open **Settings**, **General** tab. Type its address in **Reflector Host** and its number in **Port**. YSF reflectors normally use port 42000.

To link automatically at start, tick **Enable at Start** on the **YSF** tab in Settings. PiDroid then links to the **Default Reflector Host** and **Default Port** each time it starts in YSF mode.

## 6.3 DMR: logging in and choosing a talkgroup

Before you can log in, open **Settings**, **DMR** tab, and enter your **DMR ID** and your **BrandMeister password** (section 10.4). Choose the **master** for your region. The master shown in a new installation, 3102, is **only an example**.

Click **Link**. PiDroid logs in to the master. The left light shows **Connecting...** and then green **Connected**. If the master does not answer, it shows **No reply from master**.

The **TG** box offers a few favourites first (91 Worldwide, 93 North America, 3100 USA, 3148 Texas, 310 TAC 310, 9 Local and the Parrot), then the whole BrandMeister list. You can also type any talkgroup number.

- While you are logged in, changing the talkgroup logs out and back in on the new one.
- **Talkgroup 0** means no talkgroup. You hear only the **static talkgroups** set on your BrandMeister account, and PiDroid will not let you transmit (**Pick a talkgroup (not 0) in the TG box to transmit**).
- **9990 Parrot (private call)** plays your own voice back to you. Use it to test your audio without bothering anyone.

To log in automatically at start, tick **Connect at start** on the **DMR** tab. PiDroid then logs in as soon as it starts in DMR mode.

# 7. Transmitting

![Figure 7.1. Linked and ready.](images/main_linked.png){width=4.8in}

## 7.1 Keying up

Hold down **PTT** with the mouse, or **hold the space bar**. Speak after you hear the short **beep**. Release to stop.

- **PTT only works while you are linked** (logged in, for DMR).
- While you transmit you do not hear other stations.
- Your transmission shows in **Last Heard** in red, with `TX` in the **To** column.
- In **YSF** mode PiDroid has **no transmit time limit**. Release PTT when you finish.
- In **DMR** mode a transmission ends by itself after **120 seconds**, with the message *Transmit time-out (120 s). Release PTT and key again.*

## 7.2 When PiDroid will not key up

PiDroid shows a short message and does not transmit when:

| Message | Why |
|:--------|:----|
| **The channel is busy: W5ABC is transmitting.** | DMR only. Another station is talking on your talkgroup. Wait until they finish. |
| **Not logged in to the master yet.** | DMR only. Wait for the green **Connected** light. |
| **Pick a talkgroup (not 0) in the TG box to transmit.** | DMR only. Choose a talkgroup. |

## 7.3 The space bar

The space bar works as PTT whenever the PiDroid window is active, except while you are typing in a text box (such as the callsign). If the PiDroid window loses focus while you are holding the space bar, PiDroid stops transmitting so it is never left keyed. The buttons on the QSO question bar (section 9.1) do not take the keyboard, so the space bar keeps keying while that bar is showing.

## 7.4 Your voice level

While you transmit, the **Audio Level** dial shows the level PiDroid is sending, in dBFS (the scale runs from -60 to 0). It is measured after the Automatic Level Control (section 7.5), so it shows what the other stations get. A small **amber mark** on the dial at -20 shows the level the Automatic Level Control aims for.

- **Good:** while you speak, the needle moves around the amber mark. It drops back between words.
- **Needle stays far below the mark:** your microphone is too quiet for the Automatic Level Control to bring up. Raise **Input Volume** in Settings, or the microphone volume in the system Sound settings.
- **Needle stays well above the mark:** your microphone is too loud. Turn the microphone volume down a little.

The **ALC:** number next to the dial (section 7.5) tells you which way to adjust.

## 7.5 Automatic Level Control (ALC)

PiDroid has an **Automatic Level Control**. It raises quiet voices and lowers loud ones so that you sound at a steady level to everyone. It is on by default. The number next to **ALC:** is the gain it is applying. If that number stays near its top (above about 20x) while you speak normally, your microphone is too quiet: turn it up. If it stays very low (below about 1.5x), your microphone is too loud: turn it down.

Two things work with the level control to keep your audio clean. A **high-pass filter** at 100 Hz removes thumps, desk rumble and key clicks that carry no speech. A **peak limiter** lowers the level for a moment just before a loud peak, so no peak goes past -2 dBFS and nothing is clipped flat.

You can switch the level control off with **Use Automatic Level Control** on the **Audio** tab.

# 8. Receiving and Last Heard

Received voice plays through your headset or speaker. While someone is talking:

- **RX:** reads *active*.
- **Current Call** shows who is talking, who they called, and whether the call is to a *Group*, an *Individual* or, in DMR, a *Private* call.
- The station is added to **Last Heard** in green.
- The dial shows the level of the received audio.

**Mute speaker** silences the audio without leaving the reflector or talkgroup.

PiDroid holds a small amount of audio in reserve to smooth out irregular internet delivery. This adds a small delay, about a fifth of a second for YSF. For DMR the reserve is set by **Playback Buffer** (section 10.4).

## 8.1 DMR audio and your internet connection

Each DMR audio packet carries 60 milliseconds of speech. If packets are lost on the way to you (some home internet lines lose a few percent at busy times), PiDroid fills short gaps so the audio keeps its timing, but a lot of loss is still audible as choppy audio. If DMR sounds choppy, try a wired connection or a different time of day before changing settings. DMR audio is also carried in a more compressed form than YSF and can sound a little less crisp on some talkers. That is the codec, not a fault in PiDroid.

## 8.2 Last Heard

The **Last Heard** list shows the newest station at the top. Columns are **Time** (UTC), **Callsign**, **To** and **Dur** (minutes:seconds). Green is a station you heard. Red is you.

- In **DMR** mode, PiDroid looks up each DMR ID on RadioID.net and shows the **callsign and name**. Until the answer comes, the ID is shown. Turn the lookup off with **Look up callsigns online** on the DMR tab. Only the DMR ID is sent.
- **Move the mouse over a callsign** to see a tip: the DMR ID and the talker alias (the text some radios send), or a reminder that you can click.
- A small **green check mark** beside a callsign means you have worked that station before (it is in your QSO Log).

**Click a callsign** to open a small menu:

![Figure 8.1. The menu for a callsign in Last Heard (example callsigns).](images/lh_menu.png){width=3.2in}

| Menu item | What it does |
|:----------|:-------------|
| **Look up *CALL* on QRZ** | Opens that station's page on QRZ.com in your web browser. |
| **Log QSO with this station** | Logs a contact with that station (section 9.2). It is greyed out for your own station and shows **Already logged today** if you have already logged them. |
| **Previous contacts (n)** | Lists your earlier contacts with that station. It reads **No previous contacts in the log** when there are none. |

# 9. Logging contacts and the QSO Log

**The operator decides.** PiDroid never writes a contact to your log by itself. It asks you, and only **Yes** logs it.

## 9.1 The question bar

![Figure 9.1. The QSO question bar, above the buttons at the bottom of the window.](images/qso_strip.png){width=5.2in}

When you have talked on the air and another station then finishes speaking, an amber bar appears above the buttons at the bottom of the window:

> **Log QSO with W5ABC (John)?**  **[Yes, log it]**  **[No]**

- The bar **pulses for a few seconds** so you notice it, and then **stays on screen until you answer**. It does not time out.
- **Yes, log it** writes the contact to your QSO Log and the bar goes away.
- **No** does not log it. PiDroid will not ask about that station again today (UTC).
- PiDroid asks **at most once a day for each station**, so a station that calls you several times does not ask you each time.
- If a newer station comes along while a question is waiting, the newer one replaces it. You can still log the earlier station from the Last Heard menu (section 8.2).
- Switching mode clears a question that is waiting.

PiDroid asks only when it makes sense. It does **not** ask:

- if you have not transmitted in the last 10 minutes (you were only listening);
- about your own station;
- about the Parrot;
- about a station you have already logged today or already said No to today;
- when the callsign is not yet known (DMR waits for the RadioID answer).

The contact is logged under your callsign with the name (if known), the date, start time and length in UTC, the reflector or master and talkgroup, and the mode (C4FM for YSF, DMR for DMR).

## 9.2 Logging a contact by hand

Click a callsign in Last Heard and choose **Log QSO with this station**, or use **New...** in the QSO Log window to type a contact in yourself.

## 9.3 The QSO Log window

![Figure 9.2. The QSO Log window.](images/qso_log.png){width=5.2in}

Click **QSO Log** to see your contacts.

| # | Part | What it does |
|:-:|:-----|:-------------|
| 1 | Notice | A reminder that only contacts you confirm are logged, and that no band is recorded. |
| 2 | List | One row per contact, newest first. Double-click a row to edit it. |
| 3 | Column headings | Date (UTC), Start, Dur (s), Callsign, Name, To, Reflector, Mode and Kind. **Kind** reads **QSO** for a contact you confirmed and **heard** for a record made by PiDroid 1.0, which logged every station it heard. |
| 4 | Summary line | How many records there are, and where the file is kept. |
| 5 | **New...** | Opens a form to add a contact by hand. |
| 6 | **Edit...** | Opens the selected record in the same form. |
| 7 | **Remove selected** | Deletes the rows you have selected, after asking you to confirm. Select several with the Ctrl or Shift key. |
| 8 | **Select all** | Selects every row. |
| 9 | **Clear entire log...** | Empties the log, after asking you to confirm. PiDroid keeps one backup of the old log (`qso.adi.bak`). |
| 10 | **Show file location** | Opens the folder that holds the file. |
| 11 | **Close** | Closes the window. |

## 9.4 The log file

The log is a standard **ADIF** file at:

```
~/.local/share/pidroid/qso.adi
```

Most logging programs can import ADIF. PiDroid writes plain ASCII text, so accents in names are simplified.

If PiDroid finds the file damaged (for example it was edited by hand and cut off), it **sets the file aside** under a new name (`qso.adi.damaged_<date>_<time>`), starts a new log with every record it could read, and tells you in the question bar and in `pidroid.log`. It never overwrites an earlier set-aside file.

## 9.5 Before you use it for awards or LoTW

A reflector or talkgroup link has no radio band, so **no band is recorded**. Add the band in the TQSL editor or in your logging program before you sign. Also check that each contact really was a two-way contact before you submit it.

## 9.6 Turning logging off

To stop PiDroid asking about contacts, see Chapter 14. You can still add contacts by hand with **New...** in the QSO Log window.

# 10. Settings

Click **Settings** and use the four tabs. Click **OK** when you are done.

## 10.1 General tab

![Figure 10.1. General tab.](images/set_general.png){width=2.9in}

| # | Setting | What it does |
|:-:|:--------|:-------------|
| 1 | **Start in** | The mode PiDroid opens in: **YSF**, **DMR**, or **Ask me each time**. You can switch at any time with the mode buttons. |
| 2 | **Callsign** | Your callsign. Required. PiDroid will not link without it. |
| 3 | **Reflector List** | The same searchable list as on the main window (YSF). |
| 4 | **Reflector Host** | The address of the reflector. Filled in when you pick one from the list. You can type an address by hand. |
| 5 | **Port** | The reflector's port number. Normally 42000. |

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
| 3 | **Enable at Start** | Link automatically when PiDroid starts in YSF mode. |

## 10.4 DMR tab

![Figure 10.4. DMR tab.](images/set_dmr.png){width=2.9in}

| # | Setting | What it does |
|:-:|:--------|:-------------|
| 1 | **DMR ID** | Your DMR ID from RadioID.net. Required to log in. |
| 2 | **Password** | Your BrandMeister **hotspot security password**. Required to log in. |
| 3 | **Talkgroup** | The talkgroup to listen to, for example 91. **(none)** listens only to the static talkgroups set on your BrandMeister account. The TG box on the main window sets the same thing. |
| 4 | **Master Host** | The BrandMeister master server. A host name or an IP address. The one shown, 3102, is **only an example**: choose the master for your region. |
| 5 | **Port** | The master's port. BrandMeister masters use 54006. |
| 6 | **Playback Buffer** | How much received audio PiDroid queues before a DMR call starts playing, from 150 to 600 ms (350 ms is the default). A bigger value smooths out a poor internet path but delays the start of each call. |
| 7 | **Connect at start** | Log in to the master as soon as PiDroid starts in DMR mode. Needs your DMR ID and password. |
| 8 | **Look up callsigns online (RadioID.net)** | Show the callsign and name for each DMR ID heard. Only the DMR ID is sent. |

> **About the password.** PiDroid saves your BrandMeister password in the settings file, `~/.config/pidroid.ini`, as **plain text**, and the file can be read only by your own account. Anyone who can log in as you, or who copies that file, can read it. Do not share the file or send it to anyone when you ask for help (send `pidroid.log` instead: it never contains the password). Clear the Password box to remove it from the file.

Settings are stored in `~/.config/pidroid.ini`.

# 11. Messages and status lights

## 11.1 The two status lights

| Light | Text | Meaning |
|:------|:-----|:--------|
| Top | **Disconnected** | You are not linked (or not logged in). |
| Top | **Connecting...** | PiDroid has asked the reflector or master to accept it and is waiting. |
| Top | **Connected** (green) | You are linked and the reflector or master is answering. |
| Top | **No reply from reflector** / **No reply from master** | It did not answer within about 8 seconds. |
| Top | **No response (N s)** | You were linked, but the reflector or master has been silent for N seconds. Check your internet. |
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
| `The channel is busy`, `Not logged in to the master yet`, `Transmit time-out` | See section 7.2 and 7.1. |

## 11.3 Other messages

| Message | Meaning and what to do |
|:--------|:-----------------------|
| **Callsign needed** | A box that appears when you click Link with no callsign. Enter it in Settings. |
| **DMR ID needed** / **DMR password needed** | A box that appears when you try to link in DMR mode without them. Fill in the DMR tab in Settings. |
| **Reflector needed** | You clicked Link in YSF mode with no reflector chosen. Pick one from the box. |
| **List unavailable** (in the reflector box) | The reflector list could not be downloaded and there is no saved copy. Type the reflector address in Settings. |
| **The QSO log was damaged...** | PiDroid set a damaged log aside and started a new one. See section 9.4. |

# 12. Troubleshooting

| Problem | What to check |
|:--------|:--------------|
| **"Vocoder not found"** | 1. Is the DVStick30 plugged in? In a terminal, type `lsusb \| grep 0403:6015`. If nothing is printed, the system cannot see it. Try another USB port. 2. Type `ls /dev/ttyUSB*`. You should see a device such as `/dev/ttyUSB0`. 3. Type `groups`. The list must include **dialout**. If it does not, run `sudo usermod -aG dialout $USER`, then log out and back in. 4. Another program may be using the stick. The installer offers to turn off ModemManager and brltty, which are known to grab it. |
| **No sound when others talk** | Is **Mute speaker** ticked? Is the right output chosen on the Audio tab? Is the system volume up? In a terminal, `aplay -l` lists the playback devices. |
| **Others cannot hear me** | Does the dial move when you talk? If not, check the microphone on the Audio tab and in the system Sound settings. In a terminal, `arecord -l` lists the capture devices. |
| **Sound is too quiet or too loud** | See section 7.4. |
| **Audio breaks up** | Usually the internet. Try a wired connection, or get closer to the Wi-Fi. For YSF a different reflector may help. For DMR see section 8.1, and try a larger **Playback Buffer**. |
| **PTT does nothing** | You must be linked (left light green). In DMR you must also have a talkgroup other than 0. |
| **DMR will not log in** | Check your DMR ID and password on the DMR tab. The password is the BrandMeister **hotspot security password**, not your website password. If you have not set one yet, see section 2.1. Check the master host and port. Look at `pidroid.log` for the reason. |
| **The space bar types a space instead of keying** | You are typing in a text box. Click in the main window, away from the box. |
| **"No reply from reflector" / "No reply from master"** | Check the internet. The reflector may be down: try another. For DMR, check the master host. |
| **The question bar never appears** | PiDroid asks only after you have transmitted in the last 10 minutes and only once a day for each station (section 9.1). Logging may also be switched off (Chapter 14). Otherwise you can log a contact from the Last Heard menu. |
| **The beep is late** | Update to the newest package. Earlier builds could be slow on computers with many audio devices. |
| **Something else is wrong, or you need to send a log to K5GDE** | Find `pidroid.log`. In a terminal, type `ls -l ~/.local/share/pidroid/`. In the file manager, open your **home** folder and press **Ctrl+H** to show hidden folders, then open **.local**, **share**, **pidroid**. To see the end of the log, type `tail -50 ~/.local/share/pidroid/pidroid.log`. Send the whole file, and `pidroid.log.1` too if the problem happened on the run before. Never send `pidroid.ini`, because it holds your password. See Chapter 13. |

# 13. Files, logs and getting help

| What | Where |
|:-----|:------|
| Settings (includes your DMR password) | `~/.config/pidroid.ini` |
| PiDroid program log | `~/.local/share/pidroid/pidroid.log` |
| The previous run's log | `~/.local/share/pidroid/pidroid.log.1` |
| QSO log (ADIF) | `~/.local/share/pidroid/qso.adi` |
| One backup, after Clear entire log | `~/.local/share/pidroid/qso.adi.bak` |
| A damaged QSO log, set aside | `~/.local/share/pidroid/qso.adi.damaged_<date>_<time>` |
| Saved lists (reflectors, talkgroups, DMR users) | `~/.config/pidroid/` |
| Installer log | `~/pidroid_install_<date>.log` |

To report a problem, send **pidroid.log** from the folder `~/.local/share/pidroid/` (a hidden folder: press **Ctrl+H** in the file manager to show it) (and **pidroid.log.1** if the problem happened on the run before) to K5GDE. Please also say what you were doing and what you saw. The **Show log** button shows the same messages as they happen. Do **not** send `pidroid.ini`, because it holds your password.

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
PIDROID_ALC_TARGET_DBFS=-22 ~/dev/pidroid/v3.0.3/run_pidroid.sh
```

| Setting | Default | What it does |
|:--------|:--------|:-------------|
| `PIDROID_ALC_TARGET_DBFS` | -20 | The level the ALC aims for on your voice, in dBFS. |
| `PIDROID_ALC_MAX_GAIN_DB` | 18 | The most boost the ALC may add, in dB. |
| `PIDROID_ALC_GATE_DBFS` | -48 | Below this microphone level the ALC holds its gain, so pauses do not bring up background noise. |
| `PIDROID_TX_CEILING_DBFS` | -2 | The peak limiter's ceiling: no peak you send goes above this level, in dBFS. A lower number (for example -4) is a little quieter on peaks. |
| `PIDROID_TX_HPF_HZ` | 100 | The corner of the high-pass filter on your microphone, in Hz. `0` turns it off. |
| `PIDROID_TX_LEGACY` | off | Set to `1` for the version 3.0.2 transmit audio (no high-pass filter, peaks cut off at -1 dBFS). For comparing the two on the air. |
| `PIDROID_QSO_LOG` | on | Set to `0` to stop PiDroid asking about contacts. You can still add contacts by hand with **New...** in the QSO Log. |
| `PIDROID_AMBE_DEVICE` | automatic | The serial device of the DVStick30, for example `/dev/ttyUSB1`, if PiDroid does not find it by itself. |
| `PIDROID_HOME` | unset | A folder to keep PiDroid's settings (`config/`) and logs (`logs/`) in, instead of your home folder. Useful for trying PiDroid without touching your normal settings. |

# 15. Removing PiDroid

Delete these:

```
rm -rf ~/dev/pidroid/v3.0.3
rm -f  ~/.local/share/applications/pidroid.desktop
rm -f  ~/.config/pidroid.ini
rm -rf ~/.config/pidroid
rm -rf ~/.local/share/pidroid
```

The last line also deletes your QSO log, so copy `qso.adi` somewhere first if you want to keep it. The installer's other programs (such as the Qt libraries) are ordinary system packages and can stay.

# 16. Licence, credits and privacy

PiDroid was written by **K5GDE** and **N5RWK**.

It includes code from **G4KLX's YSFClients** (YSFFICH, YSFConvolution, CRCenc and Golay24128, with contributions by CA6JAU). Golay24128 also carries a 2002 notice by Robert H. Morelos-Zaragoza. PiDroid is distributed under the **GNU General Public License, version 2 or (at your option) any later version**, and comes with no warranty. It uses the Qt 5 toolkit (LGPL) from your system. The package contains the notice (`NOTICE.txt`) and the licence text (`COPYING`).

The DMR part follows BrandMeister's published Open DMR Terminal protocol. Only protocol facts were taken from BrandMeister's example client, which is licensed under the GNU GPL version 3, and no code was copied. Callsign and name lookups use the public RadioID.net database, and talkgroup names come from the BrandMeister public API. PiDroid is not affiliated with or endorsed by BrandMeister or RadioID.net.

## 16.1 Privacy: what PiDroid connects to

PiDroid sends no telemetry and has no accounts of its own. Your callsign, settings and QSO log stay on your Pi. It makes only these connections:

| To | Why | When |
|:---|:----|:-----|
| Your YSF reflector | The radio traffic itself | While linked in YSF mode |
| Your BrandMeister master | The radio traffic itself. It receives your DMR ID and callsign. Your password is proved with a hash-based reply, so the password itself is not sent. | While logged in, in DMR mode |
| www.pistar.uk (https) | The public list of YSF reflectors | At most every 24 hours |
| api.brandmeister.network (https) | The list of talkgroup names (a copy is built into PiDroid) | At most every 7 days, or when you click the update button |
| database.radioid.net (https) | The callsign and name for a DMR ID you hear. Only the DMR ID is sent. Answers are kept on your Pi for up to 14 days. | Only if **Look up callsigns online** is ticked |
| cloudflare-dns.com (https) | Look up a reflector or master given as a host name | Only when needed |
| qrz.com | Show a station's page | Only when you click a callsign and choose the QRZ item (opens in your browser) |

# Appendix A. Keyboard and mouse summary

| To do this | Do this |
|:-----------|:--------|
| Transmit | Hold **PTT**, or hold the **space bar** |
| Switch mode | Click **YSF** or **DMR** |
| Open the callsign menu | Click a callsign in Last Heard |
| Edit a QSO record | Double-click it in the QSO Log |
| Select several QSO records | Ctrl-click or Shift-click, or **Select all** |
| Find a reflector or talkgroup | Click in its box and type part of the name or number |

# Appendix B. Glossary

| Term | Meaning |
|:-----|:--------|
| **ADIF** | Amateur Data Interchange Format, the standard file format for amateur radio logs. |
| **ALC** | Automatic Level Control: keeps your voice at a steady level. |
| **BrandMeister** | A worldwide network of DMR servers (called masters) that PiDroid logs in to in DMR mode. |
| **C4FM** | The digital voice mode used by Yaesu System Fusion. |
| **DMR** | Digital Mobile Radio, a digital voice mode used on BrandMeister. |
| **DMR ID** | The number that identifies you on DMR. You register it at RadioID.net. |
| **DVStick30** | The USB device that converts voice to and from digital voice. |
| **LoTW** | Logbook of the World, the ARRL's confirmation service. |
| **Master** | A BrandMeister server you log in to. |
| **Parrot** | A test service that plays your voice back to you. |
| **PTT** | Push to talk. |
| **Reflector** | A YSF server that passes voice between everyone linked to it. |
| **Talkgroup (TG)** | A DMR "channel" that many stations listen to together. |
| **YSF** | Yaesu System Fusion. |
