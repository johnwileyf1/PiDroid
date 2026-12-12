PiDroid v3.0.2
YSF and DMR digital voice client for the Raspberry Pi
By K5GDE and N5RWK
=====================================================================

WHAT IS PIDROID?

PiDroid lets you talk on Yaesu System Fusion (YSF) reflectors and on
BrandMeister DMR talkgroups over the internet, using a USB headset and
a DVStick30 (a small USB device that converts voice to and from digital
voice). For DMR you also need a DMR ID (from RadioID.net) and your
BrandMeister hotspot security password. The Users Manual (section 2.1)
shows how to get both.

NOTICE: PiDroid is amateur radio software written by hams for hams. It
is NOT a certified, tested or warranted emergency communications
system, and it comes with NO WARRANTY. If you use it for emergency or
served-agency work, you are responsible for checking that it meets
your agency's requirements and for having another way to communicate.
You must hold a valid amateur radio licence to transmit.


WHAT YOU NEED

  * A Raspberry Pi 4, 400, 5 or 500 running Raspberry Pi OS with the
    desktop (Debian 12 or 13). Ubuntu 22.04 or 24.04 also works.
  * A DVStick30, plugged into a USB port.
  * A USB headset with a microphone.
  * An internet connection (Wi-Fi or Ethernet).
  * Your amateur radio callsign.


WHAT IS IN THIS PACKAGE

  pidroid_setup.sh       The installer. This is the only thing you run.
  pidroid_v3.0.tar.gz   PiDroid source code (the installer uses it).
  README.txt             This file.
  NOTICE.txt             Credits and licence notices.
  COPYING                The GNU General Public License.
  SHA256SUMS             Checksums to check the files arrived intact.


INSTALLING

1. Unpack the package. In a terminal, in the folder holding the
   package file:

       tar xzf pidroid_v3.0.2_package.tar.gz
       cd pidroid_v3.0.2_package

   (Your file may have a slightly different name. Use the name you
   were given.)

2. Optional: check the files.

       sha256sum -c SHA256SUMS

   Every line should say OK.

3. Run the installer:

       ./pidroid_setup.sh

   It installs the programs PiDroid needs (it will ask for your
   password), builds PiDroid, and adds PiDroid to your menu. This
   takes about 5 to 15 minutes on a Raspberry Pi. It asks before it
   changes anything important.

   If a copy of PiDroid is already installed, the installer asks
   whether to move it aside. Answer y. The old copy is kept, and your
   settings are kept.

4. If the installer says to log out and back in, do so. This gives
   you permission to use the DVStick30.

PiDroid is installed in ~/dev/pidroid/v3.0.2

The installer writes a log of what it did to ~/pidroid_install_<date>.log
Please send that file if the installation fails.


STARTING PIDROID

  * Open the menu and search for "PiDroid", or
  * In a terminal:   ~/dev/pidroid/v3.0.2/run_pidroid.sh


FIRST USE (FIVE MINUTES)

1. The first time PiDroid starts, Settings opens by itself. (Later, click
   Settings.) On the General tab type your callsign. Click OK.
   PiDroid will not link until a callsign is set.
2. Click in the Reflector box, type "Parrot", and pick
   "US-PA Parrot (22022)". The Parrot plays your own voice back so
   you can test without calling anyone.
3. Click Link. The left light should turn green (Connected) and the
   right light should read "DVStick30 ready".
4. Hold the PTT button (or hold the space bar). Wait for the beep,
   say "This is <your callsign> testing", and release.
5. You should hear your voice played back.
6. Click Unlink, choose a real reflector (for example US-XLX979),
   click Link, listen first, then call.

DMR: in Settings open the DMR tab and enter your DMR ID and
BrandMeister password (the password is stored as plain text in
pidroid.ini, so keep that file private). The master shown, 3102, is
only an example: choose the master for your region. Then click the DMR
button at the bottom of the main window, pick a talkgroup and Link.
To hear your own audio first, use the Parrot (talkgroup 9990).

LOGGING: PiDroid never logs a contact by itself. After you have
talked with a station it asks "Log QSO with ...?" in a bar under the
Last Heard list. You decide: Yes logs it, No does not.

The Quick Start Guide and the Users Manual have pictures and explain
everything in detail. The Help button in PiDroid will show them.


IF SOMETHING GOES WRONG

  "Callsign needed"      Enter your callsign in Settings.
  "Vocoder not found"    Check the DVStick30 is plugged in:
                             lsusb | grep 0403:6015
                         Check you are in the dialout group:
                             groups
                         If not:  sudo usermod -aG dialout $USER
                         then log out and back in.
  No sound               Check the Audio tab in Settings, and that
                         "Mute speaker" is not ticked.
  "No reply from reflector"
                         Check your internet. Try another reflector.

PiDroid keeps a log at:
    ~/.local/share/pidroid/pidroid.log
If you need help, send that file to K5GDE and say what you were doing.

CONTACT

  Project: github.com/johnwileyf1/PiDroid
  Issues:  github.com/johnwileyf1/PiDroid/issues
  Email:   john.wileyf1@gmail.com
  QRZ:     K5GDE (qrz.com/db/K5GDE)

PRIVACY: WHAT PIDROID CONNECTS TO

PiDroid sends no telemetry and has no accounts. It connects only to:
  - Your chosen YSF reflector (this is the radio traffic itself).
  - The BrandMeister master you set on the DMR tab (the radio traffic
    itself). It receives your DMR ID and callsign. Your password is
    proved with a hash-based reply, so the password itself is not sent.
  - api.brandmeister.network, over https, for the list of talkgroup
    names (kept for 7 days; a copy is built into PiDroid).
  - database.radioid.net, over https, to show the callsign and name for
    a DMR ID you hear. Only the DMR ID is sent. Turn it off with
    "Look up callsigns online" in Settings.
  - www.pistar.uk, over https, to fetch the public list of YSF
    reflectors. At most once every 24 hours; a copy is kept in
    ~/.config/pidroid/YSFHosts.txt.
  - Cloudflare DNS over https (cloudflare-dns.com), only when a
    reflector is given as a host name that must be looked up.
  - qrz.com, only when you click a callsign in Last Heard. It opens
    in your web browser.
Your callsign, settings and QSO log stay on your Pi.

FOR DEVELOPERS

The source code is in the src/ folder. The Programmer's Guide in the
project repository describes how it is organised.


FILES PIDROID USES

  ~/.config/pidroid.ini                 Your settings
  ~/.local/share/pidroid/pidroid.log    Program log
  ~/.local/share/pidroid/qso.adi        Your QSO log (ADIF)


REMOVING PIDROID

    rm -rf ~/dev/pidroid/v3.0.2
    rm -f  ~/.local/share/applications/pidroid.desktop
    rm -f  ~/.config/pidroid.ini
    rm -rf ~/.local/share/pidroid

(The last line also deletes your QSO log. Copy qso.adi first if you
want to keep it.)


LICENCE AND CREDITS

PiDroid includes code from G4KLX's YSFClients (YSFFICH,
YSFConvolution, CRCenc and Golay24128, with contributions by CA6JAU;
Golay24128 also carries a 2002 notice by Robert H. Morelos-Zaragoza)
and is distributed under the GNU General Public License, version 2 or
(at your option) any later version. See NOTICE.txt and COPYING.

73 de K5GDE and N5RWK
