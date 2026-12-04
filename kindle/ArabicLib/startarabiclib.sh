#!/bin/sh
# ArabicLib launcher (debug version): writes what the program sees into arabiclib.log
APP_DIR=/mnt/us/ArabicLib

alert() {
    T=$(printf '%s' "$1" | sed 's/"/\\"/g'); X=$(printf '%s' "$2" | sed 's/"/\\"/g')
    lipc-set-prop com.lab126.pillow pillowAlert '{ "clientParams":{ "alertId":"appAlert1", "show":true, "customStrings":[ { "matchStr":"alertTitle", "replaceStr":"'"$T"'" }, { "matchStr":"alertText", "replaceStr":"'"$X"'" } ] } }' 2>/dev/null
}

cd "$APP_DIR" || exit 1
export ARABICLIB_DIR="$APP_DIR"
# Window title the Kindle window manager must see to treat this as an app window.
# The program has a built-in default; uncomment to try another format without rebuilding:
# export ARABICLIB_TITLE="L:A_N:application_PC:N_ID:com.arabiclib"
LOG="$APP_DIR/arabiclib.log"
[ -f "$LOG" ] && [ "$(wc -c < "$LOG")" -gt 200000 ] && rm -f "$LOG"

if [ ! -f ./arabiclib ]; then
    alert "Arabic Library" "The program file 'arabiclib' is missing from $APP_DIR"
    exit 1
fi

# GTK needs the X display; use the usual Kindle one when the launcher did not pass it
[ -z "$DISPLAY" ] && export DISPLAY=:0

{
    echo "=== $(date) start"
    echo "user: $(id 2>&1)"
    echo "DISPLAY=$DISPLAY  HOME=$HOME  LANG=$LANG"
    echo "pwd: $(pwd)"
    ls -l ./arabiclib ./catalog 2>&1
    echo "libc:"; ls -l /lib/libc.so.6 /lib/libc-* /lib/libc.so* 2>&1; echo "libs:"; ls /usr/lib/libgtk-x11-2.0* /usr/lib/libgdk-x11-2.0* /usr/lib/libpango-1.0* 2>&1
    echo "x server:"; (ps 2>/dev/null | grep -i "[X]org\|[X]fbdev\|[X]server\| X " | head -3)
} >> "$LOG" 2>&1

./arabiclib >> "$LOG" 2>&1
code=$?
echo "=== exit code $code" >> "$LOG"
if [ $code -ne 0 ]; then
    alert "Arabic Library" "Stopped with error $code. See arabiclib.log in $APP_DIR"
fi
exit $code
