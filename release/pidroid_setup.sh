#!/bin/bash
# =============================================================================
# pidroid_setup.sh - PiDroid v3.0.1 installer
# K5GDE | PiDroid Project
#
# Checks and installs dependencies, installs the source, builds, verifies.
#
# Usage:
#   bash pidroid_setup.sh           interactive install
#   bash pidroid_setup.sh --check   report only, change nothing
#   bash pidroid_setup.sh --no-dialout   testing: do not add you to dialout
#   bash pidroid_setup.sh --yes     answer yes to install prompts; set
#                                   PIDROID_CALLSIGN too
#
# Supports Raspberry Pi OS (Debian 11/12/13), Ubuntu 22.04/24.04, other apt systems.
# =============================================================================

set -uo pipefail

PIDROID_VER="3.0.1"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
INSTALL_BASE="$HOME/dev/pidroid"
TARGET="$INSTALL_BASE/v$PIDROID_VER"
TARBALL="$SCRIPT_DIR/pidroid_v$PIDROID_VER.tar.gz"
STAMP="$(date +%Y%m%d-%H%M%S)"
LOG="$HOME/pidroid_install_$STAMP.log"
CHECK_ONLY=false
ASSUME_YES=false
WARNINGS=0
ERRORS=0
WARN_LIST=()
ERR_LIST=()
NEED=()
DIALOUT_CHANGED=false
SKIP_DIALOUT=false

for arg in "$@"; do
    case "$arg" in
        --check)   CHECK_ONLY=true ;;
        --yes|-y)  ASSUME_YES=true ;;
        --no-dialout) SKIP_DIALOUT=true ;;
        --help|-h) sed -n '2,17p' "$0"; exit 0 ;;
        *) echo "Unknown option: $arg (try --help)"; exit 1 ;;
    esac
done

if [ -t 1 ]; then
    RED=$'\033[0;31m'; GREEN=$'\033[0;32m'; YELLOW=$'\033[1;33m'
    CYAN=$'\033[0;36m'; BOLD=$'\033[1m'; NC=$'\033[0m'
else
    RED=""; GREEN=""; YELLOW=""; CYAN=""; BOLD=""; NC=""
fi

# ---------------------------------------------------------------------------
# Output helpers (everything is also appended to the install log)
# ---------------------------------------------------------------------------
out() {
    printf '%b\n' "$1"
    printf '%b\n' "$1" | sed 's/\x1b\[[0-9;]*m//g' >> "$LOG"
}
header() {
    out ""
    out "${BOLD}${CYAN}=== $1 ===${NC}"
}
ok()   { out "  ${GREEN}[ OK ]${NC} $1"; }
info() { out "  ${CYAN}[ .. ]${NC} $1"; }
warn() { out "  ${YELLOW}[WARN]${NC} $1"; WARNINGS=$((WARNINGS+1)); WARN_LIST+=("$1"); }
err()  { out "  ${RED}[FAIL]${NC} $1"; ERRORS=$((ERRORS+1)); ERR_LIST+=("$1"); }

die() {
    out ""
    out "  ${RED}${BOLD}STOPPED: $1${NC}"
    out ""
    out "  Install log: $LOG"
    out "  If you need help, send that log file to K5GDE."
    exit 1
}

ask_yn() {
    $ASSUME_YES && return 0
    local a
    while true; do
        printf '  %s [y/n]: ' "$1"
        read -r a || return 1
        case "${a,,}" in
            y|yes) return 0 ;;
            n|no)  return 1 ;;
            *) echo "  Please answer y or n." ;;
        esac
    done
}

pkg_installed() {
    dpkg-query -W -f='${Status}' "$1" 2>/dev/null | grep -q "install ok installed"
}
pkg_version() {
    dpkg-query -W -f='${Version}' "$1" 2>/dev/null || echo "?"
}

APT_OPTS=(-o DPkg::Lock::Timeout=180 -o Acquire::Retries=3)
apt_run() {
    sudo env DEBIAN_FRONTEND=noninteractive apt-get "${APT_OPTS[@]}" "$@"
}

trap 'out ""; out "  Interrupted by user."; exit 130' INT

print_banner() {
    out ""
    out "${BOLD}${CYAN}  PiDroid v$PIDROID_VER - installer${NC}"
    out "  K5GDE | PiDroid Project"
    $CHECK_ONLY && out "  ${YELLOW}${BOLD}CHECK MODE - nothing will be changed${NC}"
    out "  Log: $LOG"
}

# ---------------------------------------------------------------------------
# Step 1: platform
# ---------------------------------------------------------------------------
step_platform() {
    header "Step 1 of 8 - Platform"

    if [ "$(id -u)" -eq 0 ]; then
        die "Do not run this as root or with sudo. Run it as your normal user."
    fi
    command -v apt-get >/dev/null 2>&1 \
        || die "apt-get not found. This installer needs Raspberry Pi OS or Debian."
    ok "Running as user $USER"

    local model="unknown"
    [ -r /proc/device-tree/model ] && model="$(tr -d '\0' < /proc/device-tree/model)"
    case "$model" in
        *Raspberry*) ok "Hardware: $model" ;;
        *) info "Not a Raspberry Pi (model: $model) - that is fine." ;;
    esac

    local os_id os_ver os_code
    read -r os_id os_ver os_code < <( . /etc/os-release 2>/dev/null
        echo "${ID:-?} ${VERSION_ID:-?} ${VERSION_CODENAME:-?}" )
    ok "OS: $os_id $os_ver ($os_code)"
    case "$os_code" in
        bookworm|trixie|jammy|noble) ;;
        bullseye) warn "Raspberry Pi OS Bullseye is old; Bookworm or Trixie is recommended." ;;
        *) warn "Untested OS release '$os_code'. Qt5 5.15 packages are required." ;;
    esac

    local arch; arch="$(dpkg --print-architecture 2>/dev/null || uname -m)"
    case "$arch" in
        arm64) ok "Architecture: arm64 (64-bit)" ;;
        armhf) warn "32-bit OS (armhf). It should build, but 64-bit Raspberry Pi OS is recommended." ;;
        amd64) ok "Architecture: amd64 (64-bit PC)" ;;
        *) warn "Architecture $arch is untested." ;;
    esac

    local mem_kb free_kb
    mem_kb="$(awk '/MemTotal/{print $2}' /proc/meminfo 2>/dev/null || echo 0)"
    free_kb="$(df -Pk "$HOME" | awk 'NR==2{print $4}')"
    MEM_KB="${mem_kb:-0}"
    ok "Memory: $((MEM_KB / 1024)) MB"
    [ "$MEM_KB" -lt 1500000 ] && warn "Under 1.5 GB RAM: build will be slow; add swap if it fails."
    if [ "${free_kb:-0}" -lt 1500000 ]; then
        err "Only $(( ${free_kb:-0} / 1024 )) MB free in $HOME; at least 1500 MB is needed."
    else
        ok "Free disk space: $(( free_kb / 1024 )) MB"
    fi

    if [ -z "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ]; then
        warn "No desktop session detected. The build works, but PiDroid needs a desktop to run."
    else
        ok "Desktop session detected"
    fi

    if [ ! -f "$TARBALL" ]; then
        err "Source package not found: $TARBALL (keep it in the same folder as this script)"
    elif [ -f "$SCRIPT_DIR/SHA256SUMS" ]; then
        if (cd "$SCRIPT_DIR" && sha256sum -c --quiet SHA256SUMS >/dev/null 2>&1); then
            ok "Source package checksum verified"
        else
            err "Source package checksum MISMATCH - the download is corrupt. Copy it again."
        fi
    else
        warn "SHA256SUMS missing - cannot verify the source package"
    fi
    [ "$ERRORS" -gt 0 ] && ! $CHECK_ONLY && die "Fix the problems above, then run this script again."
}

# ---------------------------------------------------------------------------
# Step 2: network and package lists
# ---------------------------------------------------------------------------
step_network() {
    header "Step 2 of 8 - Network and package lists"

    if ping -c1 -W3 1.1.1.1 >/dev/null 2>&1; then
        ok "Internet reachable"
    else
        warn "Cannot ping 1.1.1.1 (ICMP may be blocked). Continuing."
    fi
    if getent hosts deb.debian.org >/dev/null 2>&1; then
        ok "DNS works"
    else
        warn "DNS lookup failed - package installs will fail if the network is down."
    fi
    local ntp; ntp="$(timedatectl show -p NTPSynchronized --value 2>/dev/null || echo unknown)"
    if [ "$ntp" = "no" ]; then
        warn "System clock is not synchronized; apt may reject packages. Check Date and Time."
    fi

    $CHECK_ONLY && return
    sudo -v || die "sudo is required to install packages."
    info "Updating package lists (apt-get update)..."
    if apt_run update >/dev/null 2>&1; then
        ok "Package lists updated"
    elif apt_run update; then
        ok "Package lists updated"
    else
        die "apt-get update failed. Check network, clock, and that no other apt is running."
    fi
}

# ---------------------------------------------------------------------------
# Step 3: dependencies
# ---------------------------------------------------------------------------
check_group() {
    local label="$1"; shift
    local p
    info "$label"
    for p in "$@"; do
        if pkg_installed "$p"; then
            ok "$p $(pkg_version "$p")"
        else
            out "  ${YELLOW}[MISS]${NC} $p"
            NEED+=("$p")
        fi
    done
}

ssl_pkg() {
    if apt-cache show libssl3t64 >/dev/null 2>&1; then echo libssl3t64; else echo libssl3; fi
}

step_deps() {
    header "Step 3 of 8 - Dependencies"
    NEED=()

    check_group "Build tools" build-essential cmake pkg-config
    check_group "Qt5" qtbase5-dev qtmultimedia5-dev libqt5multimedia5-plugins
    check_group "Audio tools" alsa-utils
    if pkg_installed pipewire || command -v pipewire >/dev/null 2>&1; then
        check_group "Audio server (PipeWire)" pipewire-pulse wireplumber pulseaudio-utils
    else
        check_group "Audio server (PulseAudio)" pulseaudio pulseaudio-utils
    fi
    check_group "Network and TLS" curl ca-certificates "$(ssl_pkg)"
    check_group "USB tools" usbutils

    if [ "${#NEED[@]}" -gt 0 ]; then
        if $CHECK_ONLY; then
            local p
            for p in "${NEED[@]}"; do err "Missing package: $p"; done
        else
            info "Missing: ${NEED[*]}"
            if ask_yn "Install the missing packages now?"; then
                info "Installing (this can take several minutes)..."
                if ! apt_run install -y "${NEED[@]}"; then
                    warn "First attempt failed; refreshing lists and retrying"
                    apt_run update >/dev/null 2>&1
                    apt_run install -y "${NEED[@]}" || err "apt install failed - see messages above"
                fi
                ok "apt install step finished (verified below)"
            else
                err "Required packages not installed: ${NEED[*]}"
            fi
        fi
    fi
    verify_deps
}

verify_deps() {
    local p missing=()
    for p in "${NEED[@]}"; do
        pkg_installed "$p" || missing+=("$p")
    done
    if ! $CHECK_ONLY; then
        if [ "${#missing[@]}" -gt 0 ]; then
            err "Still missing after install: ${missing[*]}"
        elif [ "${#NEED[@]}" -gt 0 ]; then
            ok "All required packages are now installed"
        fi
    fi

    local ma; ma="$(gcc -dumpmachine 2>/dev/null || true)"
    local cfgdir="/usr/lib/$ma/cmake"
    for m in Qt5Multimedia Qt5Widgets Qt5Network; do
        if [ -f "$cfgdir/$m/${m}Config.cmake" ]; then
            ok "CMake config found: $m"
        elif ! $CHECK_ONLY || pkg_installed qtbase5-dev; then
            err "CMake config missing: $cfgdir/$m"
        fi
    done
    if command -v cmake >/dev/null 2>&1; then
        local cv; cv="$(cmake --version | head -1 | grep -oE '[0-9]+\.[0-9]+' | head -1)"
        [ -n "$cv" ] && ok "cmake $cv"
        local cmaj="${cv%%.*}" cmin="${cv##*.}"
        if [ "${cmaj:-0}" -lt 3 ] || { [ "${cmaj:-0}" -eq 3 ] && [ "${cmin:-0}" -lt 16 ]; }; then
            err "cmake $cv is too old; 3.16 or newer is required."
        fi
    fi
    if command -v g++ >/dev/null 2>&1; then
        local gv; gv="$(g++ -dumpversion | cut -d. -f1)"
        ok "g++ $gv"
        [ "${gv:-0}" -lt 8 ] && err "g++ $gv is too old for C++17; GCC 8 or newer is required."
    fi
}

# ---------------------------------------------------------------------------
# Step 4: serial port access, interfering services, audio devices
# ---------------------------------------------------------------------------
step_system() {
    header "Step 4 of 8 - DVStick30, serial access and audio"

    if getent group dialout | grep -qw "$USER"; then
        ok "$USER is in the dialout group"
        if ! id -nG | grep -qw dialout; then
            warn "dialout not active in this session yet: log out and back in (or reboot) first."
        fi
    else
        if $SKIP_DIALOUT; then
            warn "$USER is not in the dialout group (--no-dialout: not adding it; PiDroid will say how to fix this)"
        else
            err "$USER is not in the dialout group - the DVStick30 cannot be opened"
        fi
        if ! $SKIP_DIALOUT && ! $CHECK_ONLY && ask_yn "Add $USER to the dialout group?"; then
            if sudo usermod -aG dialout "$USER"; then
                ok "Added to dialout"
                DIALOUT_CHANGED=true
                ERRORS=$((ERRORS-1))
                warn "Log out and back in (or reboot) so the dialout change takes effect."
            else
                err "usermod failed"
            fi
        fi
    fi

    if command -v systemctl >/dev/null 2>&1 && systemctl is-active --quiet ModemManager 2>/dev/null; then
        warn "ModemManager is running; it grabs /dev/ttyUSB* and disrupts the DVStick30."
        if ! $CHECK_ONLY && ask_yn "Stop and disable ModemManager?"; then
            sudo systemctl stop ModemManager && sudo systemctl mask ModemManager \
                && ok "ModemManager stopped and masked" || err "Could not disable ModemManager"
        fi
    else
        ok "ModemManager not running"
    fi

    if pkg_installed brltty; then
        warn "brltty (Braille support) is installed; it can claim USB serial devices such as the DVStick30."
        if ! $CHECK_ONLY && ask_yn "Remove brltty? (safe unless you use a Braille display)"; then
            apt_run remove -y brltty >/dev/null 2>&1 && ok "brltty removed" || err "Could not remove brltty"
        fi
    else
        ok "brltty not installed"
    fi

    local tty_list; tty_list="$(ls /dev/ttyUSB* 2>/dev/null | tr '\n' ' ')"
    if [ -n "$tty_list" ]; then
        ok "Serial device(s) found: $tty_list"
    else
        warn "No /dev/ttyUSB* device found. Plug in the DVStick30 before starting PiDroid."
    fi

    if command -v lsusb >/dev/null 2>&1; then
        if [ -n "$(lsusb -d 0403:6015 2>/dev/null)" ]; then
            ok "DVStick30 seen on USB (0403:6015)"
        else
            warn "No DVStick30 (USB 0403:6015) seen. Plug it in before starting PiDroid."
        fi
    fi

    local nplay=0 ncap=0
    command -v aplay >/dev/null 2>&1 && nplay="$(aplay -l 2>/dev/null | grep -c '^card')"
    command -v arecord >/dev/null 2>&1 && ncap="$(arecord -l 2>/dev/null | grep -c '^card')"
    if [ "$nplay" -gt 0 ]; then ok "Audio playback devices: $nplay"
    else warn "No ALSA playback device found."; fi
    if [ "$ncap" -gt 0 ]; then ok "Audio capture devices: $ncap"
    else warn "No ALSA capture (microphone) device found. Plug in a USB headset."; fi
}

# ---------------------------------------------------------------------------
# Step 5: install the source tree
# ---------------------------------------------------------------------------
step_extract() {
    header "Step 5 of 8 - Installing PiDroid source"
    info "Target: $TARGET"

    tar tzf "$TARBALL" >/dev/null 2>&1 || die "The source package is corrupt (tar cannot read it)."
    local top; top="$(tar tzf "$TARBALL" 2>/dev/null | head -1)"
    case "$top" in
        "v$PIDROID_VER"/*|"v$PIDROID_VER") ok "Package layout looks right ($top)" ;;
        *) die "Unexpected package layout (first entry: $top)." ;;
    esac

    mkdir -p "$INSTALL_BASE" || die "Cannot create $INSTALL_BASE"
    if [ -e "$TARGET" ]; then
        warn "$TARGET already exists."
        if ask_yn "Move it aside to v$PIDROID_VER.bak.$STAMP and install fresh?"; then
            mv "$TARGET" "$TARGET.bak.$STAMP" || die "Could not move the old install aside."
            ok "Old install kept at $TARGET.bak.$STAMP"
        else
            die "Installation cancelled; existing folder left untouched."
        fi
    fi

    tar xzf "$TARBALL" -C "$INSTALL_BASE" || die "Extraction failed."
    ok "Source extracted"

    local f nmiss=0 count=0
    while read -r f; do
        count=$((count+1))
        [ -f "$TARGET/$f" ] || { err "Missing in package: $f"; nmiss=$((nmiss+1)); }
    done < <( { echo CMakeLists.txt; echo build.sh
                grep -oE '(src|include|gui)/[A-Za-z0-9_./+-]+\.(cpp|h|ui)' "$TARGET/CMakeLists.txt"
              } | sort -u )
    [ "$nmiss" -gt 0 ] && die "$nmiss required files are missing from the package."
    ok "All $count files named in CMakeLists.txt are present"
    chmod +x "$TARGET/build.sh" 2>/dev/null

}

# ---------------------------------------------------------------------------
# Step 6: build
# ---------------------------------------------------------------------------
step_build() {
    header "Step 6 of 8 - Building PiDroid"
    local jobs mem_jobs
    jobs="$(nproc 2>/dev/null || echo 2)"
    mem_jobs=$(( MEM_KB / 1000000 )); [ "$mem_jobs" -lt 1 ] && mem_jobs=1
    [ "$mem_jobs" -lt "$jobs" ] && jobs="$mem_jobs"
    info "Using $jobs parallel job(s). This can take 5-15 minutes on a Raspberry Pi."

    rm -rf "$TARGET/build"
    mkdir -p "$TARGET/build" || die "Cannot create build directory"
    cd "$TARGET/build" || die "Cannot enter build directory"

    info "Configuring (cmake)..."
    if ! cmake .. > "$TARGET/build_cmake.log" 2>&1; then
        tail -25 "$TARGET/build_cmake.log" | while IFS= read -r l; do out "    $l"; done
        die "CMake configuration failed. Full output: $TARGET/build_cmake.log"
    fi
    ok "Configured"

    info "Compiling (make)..."
    make -j"$jobs" 2>&1 | tee "$TARGET/build_make.log" \
        | { grep --line-buffered -E '^\[ *[0-9]+%\].*(Linking|Built target)' || true; }
    local rc="${PIPESTATUS[0]}"
    if [ "$rc" -ne 0 ]; then
        out "  ${RED}Compiler messages:${NC}"
        grep -E 'error|Error' "$TARGET/build_make.log" | head -15 \
            | while IFS= read -r l; do out "    $l"; done
        out "  Hint: a killed compiler (Error 137 / 'Killed') means low memory. Add swap and re-run."
        die "Build failed. Full output: $TARGET/build_make.log"
    fi
    ok "Build finished"
    cd "$HOME" || true
}

# ---------------------------------------------------------------------------
# Step 7: station identity and launcher
# ---------------------------------------------------------------------------
step_identity() {
    header "Step 7 of 8 - Station identity and launcher"
    local ini="$HOME/.config/pidroid.ini"
    mkdir -p "$HOME/.config"

    if [ -f "$ini" ]; then
        local cur; cur="$(sed -n 's/^callsign=//p' "$ini" | head -1)"
        ok "Existing settings kept (callsign: ${cur:-not set})"
    else
        local call="${PIDROID_CALLSIGN:-}"
        if [ -z "$call" ] && ! $ASSUME_YES; then
            info "PiDroid must know YOUR callsign; it has no built-in default."
            while true; do
                printf '  Your callsign: '
                read -r call || break
                call="${call^^}"; call="${call// /}"
                [[ "$call" =~ ^[A-Z0-9/-]{3,10}$ ]] && break
                echo "  Enter 3-10 characters: letters, digits, / or -"
            done
        fi
        call="${call^^}"
        if [[ "$call" =~ ^[A-Z0-9/-]{3,10}$ ]]; then
            {
                echo "[Connection]"
                echo "callsign=$call"
                echo ""
                echo "[YSF]"
                echo "enableAtStart=false"
            } > "$ini"
            chmod 600 "$ini" 2>/dev/null
            ok "Wrote $ini (callsign $call; you choose your reflector or talkgroup in PiDroid)"
        else
            warn "No valid callsign given: PiDroid will open Settings the first time it starts."
            warn "Enter your callsign there BEFORE connecting."
        fi
    fi

    if [ -d "$TARGET" ]; then
        printf '#!/bin/bash\ncd "$(dirname "$0")/build" && exec ./pidroid "$@"\n' > "$TARGET/run_pidroid.sh"
        chmod +x "$TARGET/run_pidroid.sh"
        ok "Launcher script: $TARGET/run_pidroid.sh"
        local d="$HOME/.local/share/applications"
        mkdir -p "$d"
        {
            echo "[Desktop Entry]"
            echo "Type=Application"
            echo "Name=PiDroid"
            echo "Comment=YSF and DMR digital voice client"
            echo "Exec=$TARGET/run_pidroid.sh"
            echo "Path=$TARGET/build"
            echo "Terminal=false"
            echo "Icon=audio-headset"
            echo "Categories=HamRadio;AudioVideo;"
        } > "$d/pidroid.desktop"
        ok "Menu entry added (Applications > Hamradio, or search for PiDroid)"
    fi
}

# ---------------------------------------------------------------------------
# Step 8: verification and summary
# ---------------------------------------------------------------------------
step_verify() {
    header "Step 8 of 8 - Verification"
    local bin="$TARGET/build/pidroid"
    if [ -x "$bin" ]; then
        ok "Executable: $bin ($(du -h "$bin" | cut -f1))"
    else
        err "Executable not found after build: $bin"
        return
    fi
    local bad; bad="$(ldd "$bin" 2>/dev/null | grep 'not found' || true)"
    if [ -n "$bad" ]; then
        err "Missing runtime libraries:"
        echo "$bad" | while IFS= read -r l; do out "    $l"; done
    else
        ok "All runtime libraries resolve"
    fi
    if command -v curl >/dev/null 2>&1; then
        local url="https://www.pistar.uk/downloads/YSF_Hosts.txt"
        if curl -sIL --max-time 8 "$url" 2>/dev/null | grep -q '^HTTP.* 200'; then
            ok "Reflector list server reachable"
        else
            warn "Reflector list server not reachable; type the reflector host manually in Settings."
        fi
    fi
}

print_summary() {
    out ""
    out "${BOLD}${CYAN}=== Summary ===${NC}"
    out "  Warnings: $WARNINGS    Errors: $ERRORS"
    local i
    for i in "${!ERR_LIST[@]}"; do out "  ${RED}[FAIL]${NC} ${ERR_LIST[$i]}"; done
    for i in "${!WARN_LIST[@]}"; do out "  ${YELLOW}[WARN]${NC} ${WARN_LIST[$i]}"; done
    out ""
    if $CHECK_ONLY; then
        if [ "$ERRORS" -eq 0 ]; then
            out "  ${GREEN}${BOLD}Check passed. Run without --check to install.${NC}"
        else
            out "  ${RED}${BOLD}Problems found. Run without --check to fix what can be fixed.${NC}"
        fi
    elif [ "$ERRORS" -eq 0 ]; then
        out "  ${GREEN}${BOLD}PiDroid v$PIDROID_VER is installed and built.${NC}"
        out ""
        out "  Run it:   $TARGET/run_pidroid.sh   (or the PiDroid menu entry)"
        $DIALOUT_CHANGED && out "  ${YELLOW}FIRST log out and back in (or reboot).${NC}"
        out "  First run: click Settings, choose your headset (Audio tab) and the"
        out "  reflector (YSF) or fill in the DMR tab (DMR ID and BrandMeister"
        out "  password), then Link. Logs: $HOME/.local/share/pidroid/pidroid.log"
    else
        out "  ${RED}${BOLD}Installation finished with errors - see above.${NC}"
        out "  Send $LOG to K5GDE."
    fi
    out "  73 de K5GDE"
}

main() {
    : > "$LOG"
    print_banner
    step_platform
    step_network
    step_deps
    step_system
    if $CHECK_ONLY; then print_summary; exit 0; fi
    [ "$ERRORS" -gt 0 ] && die "Fix the errors above, then run this script again."
    step_extract
    step_build
    step_identity
    step_verify
    print_summary
    [ "$ERRORS" -eq 0 ]
}

if [ "${BASH_SOURCE[0]}" = "$0" ]; then
    main
fi
