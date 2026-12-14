#!/bin/sh
# BMW DRIVE PRO V1.0 Full — Safe atomic installer/uninstaller for HU_ENTRYNAV2 (Q2051B1R Build 51).
# Adapted from EntryNav-Apps setup.sh (MIT License, Copyright (c) 2026 ID6 Apps contributors).
#
# Commands (run on the head unit as root over SSH, parked, ignition on):
#   sh setup.sh check                Read-only pre-flight check (writes nothing)
#   sh setup.sh install              Runs all checks, then installs atomically if every check passes
#   sh setup.sh status               Reports installation state, file integrity, logs, and kill switch
#   sh setup.sh disable              Creates /var/local/data/BMWDrivePro/app.disable (no / remount)
#   sh setup.sh enable               Removes /var/local/data/BMWDrivePro/app.disable and clears guard
#   sh setup.sh uninstall [--purge]  Removes plugin folder cleanly; --purge also clears logs/data
#   sh setup.sh tidy                 Removes deferred .old folder after an iDrive restart
#
# Safety guarantees:
#   - Zero modifications to HmiMain3D, firewall, coding, or any OEM binary/config file.
#   - Only adds /opt/hmi/data/ro/Plugins/BMWDrivePro (creating /opt/hmi/data/ro/Plugins if absent).
#   - Root partition is remounted rw only for the atomic swap, then immediately remounted ro.
#   - Always verifies libAppFramework.A.so & libCoreFramework.A.so MD5 and ld-linux symbol closure first.

PATH=/usr/sbin:/usr/bin:/sbin:/bin
export PATH
umask 022

ID=bmw-drive-pro
APP=BMWDrivePro
NAME="BMW DRIVE PRO"
PARENT=/opt/hmi/data/ro
PLUGINS=$PARENT/Plugins
TARGET=$PLUGINS/$APP
NEW=/opt/.$ID.new
OLD=/opt/.$ID.old
SOURCE=opt/hmi/data/ro/Plugins/$APP
MARK=.installed-by-bmw-drive-pro
DATA=/var/local/data/$APP
LOG=/tmp/bmw-drive-pro-setup.log
KEPT_COPY=$DATA/setup.sh
LOADER=/lib/ld-linux-armhf.so.3
LIBS=/opt/hmi/lib:/usr/local/lib:/usr/lib:/lib
MARGIN_KB=2048
NEEDED_COMMANDS="cat cp date df du grep id ls md5sum mkdir mount mv rm sed sync"
SAFE_FILESYSTEMS="ext3 ext4 ubifs jffs2 yaffs yaffs2 f2fs btrfs xfs"

STOPS=0
WRITABLE=0

say() {
    printf '%s\n' "$*" 2>/dev/null
    printf '%s\n' "$*" >>"$LOG" 2>/dev/null
}
ok()   { say "  ok    $*"; }
info() { say "  info  $*"; }
stop() {
    say "  STOP  $*"
    STOPS=$((STOPS + 1))
}

usage() {
    cat <<'EOF'
Usage:
  sh setup.sh check                Read-only pre-flight check (writes nothing)
  sh setup.sh install              Check, then atomically install if all checks pass
  sh setup.sh status               Show installation state and framework match
  sh setup.sh disable              Activate app.disable kill switch (no root remount)
  sh setup.sh enable               Remove app.disable kill switch & reset crash counter
  sh setup.sh uninstall [--purge]  Remove BMW DRIVE PRO cleanly
  sh setup.sh tidy                 Delete leftover .old directory after restart
EOF
}

firmware() {
    _fw=
    if [ -r /etc/version ]; then
        read -r _fw _rest </etc/version
    fi
    printf '%s\n' "${_fw:-unknown}"
}

mount_of() {
    _best=/
    while read -r _dev _mnt _rest; do
        case $1 in
            "$_mnt" | "$_mnt"/*)
                if [ ${#_mnt} -gt ${#_best} ]; then
                    _best=$_mnt
                fi
                ;;
        esac
    done </proc/mounts
    printf '%s\n' "$_best"
}

root_field() {
    _value=
    while read -r _dev _mnt _type _o _rest; do
        if [ "$_mnt" = / ]; then
            if [ "$1" = type ]; then _value=$_type; else _value=$_o; fi
        fi
    done </proc/mounts
    printf '%s\n' "$_value"
}

root_read_only() {
    case ,$(root_field options), in
        *,ro,*) return 0 ;;
    esac
    return 1
}

data_mounted() {
    [ "$(mount_of /var/local/data)" = /var/local ]
}

installed() {
    [ -d "$TARGET" ] && [ ! -L "$TARGET" ] && [ -f "$TARGET/$MARK" ]
}

ours_or_missing() {
    if [ ! -e "$1" ] && [ ! -L "$1" ]; then
        return 0
    fi
    [ -d "$1" ] && [ ! -L "$1" ] && [ -f "$1/$MARK" ]
}

in_use() {
    for _map in /proc/[0-9]*/maps; do
        if [ -r "$_map" ] && grep -qF "$1/" "$_map" 2>/dev/null; then
            return 0
        fi
    done
    for _fds in /proc/[0-9]*/fd; do
        if [ -d "$_fds" ] && ls -l "$_fds" 2>/dev/null | grep -qF -- "-> $1/"; then
            return 0
        fi
    done
    return 1
}

leftovers() {
    for _d in "$NEW" "$OLD"; do
        if [ -e "$_d" ] || [ -L "$_d" ]; then
            printf '%s\n' "$_d"
        fi
    done
}

verify_dir() {
    _list=/tmp/$ID-sums.$$
    sed -n "s#^\([0-9a-f]\{32\}\)  $2/#\1  #p" "$1" >"$_list" 2>/dev/null
    if [ ! -s "$_list" ]; then
        rm -f "$_list"
        return 1
    fi
    (cd "$3" && md5sum -c "$_list" >/dev/null 2>>"$LOG")
    _rc=$?
    rm -f "$_list"
    return $_rc
}

connector() {
    sed -n 's#^.*<id>\([0-9][0-9]*\)</id>.*$#\1#p' "$1"
}

check_basics() {
    if [ "$(id -u 2>/dev/null)" != 0 ]; then
        stop "must run as root"
    fi
    _missing=
    for _c in $NEEDED_COMMANDS; do
        command -v "$_c" >/dev/null 2>&1 || _missing="$_missing $_c"
    done
    if [ -n "$_missing" ]; then
        stop "missing commands:$_missing"
    fi
}

check_archive() {
    for _f in VERSION MD5SUMS frameworks.md5 setup.sh; do
        if [ ! -f "$SRC/$_f" ]; then
            stop "incomplete package: $_f is missing"
            return 1
        fi
    done
    if [ ! -d "$SRC/$SOURCE" ]; then
        stop "incomplete package: $SOURCE is missing"
        return 1
    fi
    if (cd "$SRC" && md5sum -c MD5SUMS >/dev/null 2>>"$LOG"); then
        ok "$NAME $(cat "$SRC/VERSION"): all package files & assets match MD5SUMS"
    else
        stop "package integrity check failed (MD5SUMS mismatch)"
        return 1
    fi
    return 0
}

check_layout() {
    if root_read_only; then
        ok "system partition (/) is read-only"
    else
        stop "system partition (/) is currently writable ($(root_field options)): reboot head unit first"
    fi
    _type=$(root_field type)
    case " $SAFE_FILESYSTEMS " in
        *" $_type "*) ok "system partition filesystem is $_type (atomic rename safe)" ;;
        *) stop "unsupported root filesystem type: ${_type:-unknown}" ;;
    esac
    for _p in /opt "$PARENT"; do
        if [ ! -d "$_p" ]; then
            stop "$_p is missing: not an expected EntryNav2 layout"
        elif [ "$(mount_of "$_p")" != / ]; then
            stop "$_p is not on root partition (/)"
        fi
    done
    if [ -d "$PLUGINS" ]; then
        if [ "$(mount_of "$PLUGINS")" != / ]; then
            stop "$PLUGINS is not on root partition (/)"
        else
            ok "$PLUGINS exists on /"
        fi
    elif [ -e "$PLUGINS" ] || [ -L "$PLUGINS" ]; then
        stop "$PLUGINS exists but is not a directory"
    else
        info "$PLUGINS does not exist yet; install will create it"
    fi
    if data_mounted; then
        ok "data partition (/var/local) is mounted"
    else
        stop "data partition (/var/local) is not mounted"
    fi
}

check_frameworks() {
    if md5sum -c "$SRC/frameworks.md5" >/dev/null 2>>"$LOG"; then
        ok "libAppFramework.A.so & libCoreFramework.A.so match Q2051B1R Build 51 byte-for-byte"
    else
        stop "framework MD5 mismatch on firmware $(firmware) — refusing to install"
    fi
}

check_connector() {
    _conn=$(connector "$SRC/$SOURCE/$APP.manifest")
    case $_conn in
        ''|*[!0-9]*) stop "manifest connector ID missing or invalid"; return ;;
    esac
    if [ -d "$PLUGINS" ]; then
        for _m in "$PLUGINS"/*/*.manifest; do
            [ -f "$_m" ] || continue
            case $_m in "$TARGET"/*) continue ;; esac
            if [ "$(connector "$_m")" = "$_conn" ]; then
                stop "connector ID $_conn already used by $_m"
            fi
        done
    fi
    ok "connector ID $_conn has no conflict"
}

check_existing() {
    if ! ours_or_missing "$TARGET"; then
        stop "$TARGET exists and was not installed by this installer"
    fi
    for _d in "$NEW" "$OLD"; do
        if ! ours_or_missing "$_d"; then
            stop "$_d exists and was not created by this installer"
        elif [ -e "$_d" ]; then
            if in_use "$_d"; then
                stop "$_d is still mapped by HmiMain3D: reboot first, then retry"
            else
                info "$_d leftover will be cleaned during install"
            fi
        fi
    done
}

check_space() {
    _need=$(du -sk "$SRC/$SOURCE" 2>/dev/null | { read -r _kb _rest; echo "$_kb"; })
    _free=$(df -k / 2>/dev/null | sed -n '$p' | { read -r _a _b _c _avail _rest; echo "$_avail"; })
    case $_need$_free in
        ''|*[!0-9]*) stop "could not determine free disk space on /"; return ;;
    esac
    if [ "$_free" -ge $((_need * 2 + MARGIN_KB)) ]; then
        ok "disk space on /: ${_free} KB free, ${_need} KB needed"
    else
        stop "insufficient free space on /: ${_free} KB free (need >= $((_need * 2 + MARGIN_KB)) KB)"
    fi
}

check_libraries() {
    if [ ! -x "$LOADER" ]; then
        stop "$LOADER missing"
        return
    fi
    _lib="$SRC/$SOURCE/lib$APP.so"
    _out=$(LD_TRACE_LOADED_OBJECTS=1 LD_WARN=yes LD_BIND_NOW=yes LD_LIBRARY_PATH=$LIBS "$LOADER" "$_lib" 2>&1 |
        grep -E 'not found|undefined symbol|not defined in file')
    if [ -n "$_out" ]; then
        stop "lib$APP.so has unresolved dependencies on this head unit:"
        printf '%s\n' "$_out" | while read -r _line; do say "        $_line"; done
    else
        ok "lib$APP.so resolves 100% cleanly via $LOADER (LD_BIND_NOW=yes)"
    fi
}

do_checks() {
    STOPS=0
    say "$NAME pre-flight check, $(date '+%Y-%m-%d %H:%M:%S' 2>/dev/null), firmware $(firmware)"
    check_basics
    check_archive || return 1
    check_layout
    check_frameworks
    check_connector
    check_existing
    check_space
    if [ "$STOPS" = 0 ]; then
        check_libraries
    fi
    [ "$STOPS" = 0 ]
}

begin_write() {
    trap '' HUP INT QUIT TERM PIPE
    trap end_write EXIT
    sync
    if ! mount -o remount,rw / 2>>"$LOG"; then
        say "ERROR: could not remount / rw; nothing changed."
        return 1
    fi
    WRITABLE=1
    if root_read_only; then
        say "ERROR: / is still read-only; nothing changed."
        return 1
    fi
    return 0
}

end_write() {
    if [ "$WRITABLE" = 1 ]; then
        sync
        if mount -o remount,ro / 2>>"$LOG" && root_read_only; then
            WRITABLE=0
            say "System partition (/) remounted read-only."
        else
            say "WARNING: / is still writable. Reboot the head unit now (it boots read-only)."
        fi
    fi
    trap - EXIT HUP INT QUIT TERM PIPE
}

remove_leftover() {
    if [ ! -e "$1" ] && [ ! -L "$1" ]; then
        return 0
    fi
    if in_use "$1"; then
        say "Deferred until restart (still mapped): $1"
        return 1
    fi
    rm -rf "$1" 2>>"$LOG"
    [ ! -e "$1" ] && [ ! -L "$1" ]
}

stage() {
    if [ ! -d "$PLUGINS" ]; then
        mkdir -p "$PLUGINS" 2>>"$LOG" || return 1
        chmod 755 "$PLUGINS" 2>>"$LOG"
    fi
    mkdir "$NEW" 2>>"$LOG" || return 1
    : >"$NEW/$MARK" || return 1
    cp -R "$SRC/$SOURCE/." "$NEW/" 2>>"$LOG" || return 1
    cp "$SRC/VERSION" "$SRC/MD5SUMS" "$SRC/frameworks.md5" "$SRC/setup.sh" "$NEW/" 2>>"$LOG" || return 1
    chmod 755 "$NEW/lib$APP.so" "$NEW/setup.sh" 2>>"$LOG"
    verify_dir "$SRC/MD5SUMS" "$SOURCE" "$NEW" || return 1
    sync
}

swap_in() {
    if [ -e "$TARGET" ]; then
        mv "$TARGET" "$OLD" 2>>"$LOG" || return 1
    fi
    if ! mv "$NEW" "$TARGET" 2>>"$LOG"; then
        if [ -d "$OLD" ] && [ ! -e "$TARGET" ]; then
            mv "$OLD" "$TARGET" 2>>"$LOG"
        fi
        return 1
    fi
    sync
}

do_install() {
    if ! do_checks; then
        say "ABORTED: $STOPS check(s) failed. Nothing was written."
        exit 1
    fi
    begin_write || exit 1
    _failed=
    for _d in $(leftovers); do
        remove_leftover "$_d" || _failed="previous version still in use"
    done
    if [ -z "$_failed" ] && ! stage; then
        _failed="failed to stage and verify files"
    fi
    if [ -z "$_failed" ] && ! swap_in; then
        _failed="failed atomic directory swap"
    fi
    _kept=
    for _d in $(leftovers); do
        remove_leftover "$_d" || _kept=1
    done
    end_write
    if [ -n "$_failed" ]; then
        say "INSTALL FAILED: $_failed (see $LOG)."
        exit 1
    fi
    mkdir -p "$DATA" 2>>"$LOG"
    rm -f "$DATA/starts.txt" "$KEPT_COPY"
    say "SUCCESS: $NAME $(cat "$TARGET/VERSION") installed to $TARGET."
    if [ -n "$_kept" ]; then
        say "Run 'sh $TARGET/setup.sh tidy' after restart to remove $OLD."
    fi
    say "Next: hold the iDrive volume knob for ~30 seconds to restart iDrive, then open My Vehicle -> BMW DRIVE PRO."
}

do_uninstall() {
    STOPS=0
    check_basics
    if ! root_read_only; then
        stop "/ is currently writable: reboot first"
    fi
    for _d in "$TARGET" "$NEW" "$OLD"; do
        if ! ours_or_missing "$_d"; then
            stop "$_d was not installed by this installer"
        fi
    done
    if [ -e "$TARGET" ] && [ -e "$OLD" ] && in_use "$OLD"; then
        stop "$OLD is still in use: reboot first"
    fi
    if [ "$STOPS" != 0 ]; then
        say "Nothing removed."
        exit 1
    fi
    _kept=
    if [ -e "$TARGET" ] || [ -n "$(leftovers)" ]; then
        begin_write || exit 1
        if [ -e "$TARGET" ]; then
            remove_leftover "$OLD" && mv "$TARGET" "$OLD" 2>>"$LOG"
        fi
        for _d in $(leftovers); do
            remove_leftover "$_d" || _kept=1
        done
        end_write
    fi
    if [ "$PURGE" = 1 ]; then
        rm -rf "$DATA"
        say "Cleared runtime data and logs ($DATA)."
    fi
    if [ -n "$_kept" ]; then
        mkdir -p "$DATA" 2>>"$LOG" && cp "$SELF" "$KEPT_COPY" 2>>"$LOG"
        say "$NAME removed from Plugins. Reboot iDrive, then run 'sh $KEPT_COPY tidy' to delete $OLD."
    else
        rm -f "$KEPT_COPY"
        say "$NAME completely uninstalled. Restart iDrive to remove menu entry."
    fi
}

do_tidy() {
    check_basics
    if ! root_read_only; then
        say "/ is currently writable: reboot first."
        exit 1
    fi
    _list=$(leftovers)
    if [ -z "$_list" ]; then
        say "Nothing to tidy."
        return 0
    fi
    for _d in $_list; do
        if ! ours_or_missing "$_d"; then
            say "$_d does not belong to this installer."
            exit 1
        fi
    done
    begin_write || exit 1
    _pending=
    for _d in $_list; do
        remove_leftover "$_d" || _pending=1
    done
    end_write
    if [ -n "$_pending" ]; then
        say "Still mapped by HmiMain3D: reboot first, then run tidy again."
        exit 1
    fi
    if ! installed; then
        rm -f "$KEPT_COPY"
    fi
    say "Tidied."
}

do_status() {
    say "$NAME status (firmware $(firmware))"
    if ! installed; then
        say "installed: no"
    else
        say "installed: $(cat "$TARGET/VERSION" 2>/dev/null)"
        if verify_dir "$TARGET/MD5SUMS" "$SOURCE" "$TARGET"; then
            say "files: intact"
        else
            say "files: DAMAGED"
        fi
        if md5sum -c "$TARGET/frameworks.md5" >/dev/null 2>>"$LOG"; then
            say "frameworks: Q2051B1R exact match"
        else
            say "frameworks: MISMATCH"
        fi
    fi
    if [ -f "$DATA/app.disable" ] || [ -f "$TARGET/app.disable" ]; then
        say "kill switch: ACTIVE (app.disable present)"
    else
        say "kill switch: off"
    fi
    if [ -r "$DATA/drivepro.log" ]; then
        say "--- recent log ($DATA/drivepro.log) ---"
        tail -n 20 "$DATA/drivepro.log" 2>/dev/null || cat "$DATA/drivepro.log"
    fi
}

SELF=$0
case $SELF in
    /*) ;;
    *) SELF=$(pwd)/$SELF ;;
esac
SRC=${SELF%/*}

command=${1:-}
[ $# -gt 0 ] && shift
PURGE=0

case $command in
    check)     do_checks ;;
    install)   do_install ;;
    status)    do_status ;;
    disable)   mkdir -p "$DATA" && : >"$DATA/app.disable" && sync && say "Kill switch enabled: $DATA/app.disable" ;;
    enable)    rm -f "$DATA/app.disable" "$DATA/starts.txt" && sync && say "Kill switch cleared." ;;
    uninstall)
        [ "${1:-}" = "--purge" ] && PURGE=1
        do_uninstall
        ;;
    tidy)      do_tidy ;;
    *)         usage; exit 2 ;;
esac
