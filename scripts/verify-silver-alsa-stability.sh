#!/bin/bash
# Bounded measurements, no audio archive, no playback, no Blackmagic changes.
set -euo pipefail
export LD_LIBRARY_PATH="$HOME/fcis-audio/lib"
export ALSA_CONFIG_DIR="$HOME/fcis-audio/alsa"
export ALSA_CONFIG_PATH="$HOME/fcis-audio/alsa/alsa.conf"
p="$HOME/fcis-audio/alsa_probe"
am="$HOME/fcis-audio/amixer"
out="$HOME/fcis-audio/measurements"
mkdir -p "$out"
stamp=$(date -u +%Y%m%dT%H%M%SZ)
log="$out/$stamp-capture-stability.txt"
exec > >(tee "$log") 2>&1
echo "date=$(date -Is) hostname=$(hostname) kernel=$(uname -r)"
echo "measurement_file=$log"
echo "mode=ALSA-capture-only data=metrics-only raw_audio_saved=0 playback=disabled blackmagic=untouched"
echo "initial_capture_mixer:"
"$am" -c 1 sget Capture
if ! "$am" -c 1 sget Capture | grep -Fq 'Capture 0 [0%] [-51.00dB] [off]'; then
  echo "ERROR unexpected Cirrus capture state; refusing to alter it"
  exit 12
fi
reset() {
  set +e
  echo "RESTORE: Capture 0% nocap"
  "$am" -c 1 sset Capture 0% nocap
  echo "RESTORE_VERIFY:"
  "$am" -c 1 sget Capture
}
trap reset EXIT HUP INT TERM
echo "phase=usb_48k_20s"
timeout -k 2s 27s "$p" hw:0,0 capture 20 48000
echo "phase=cirrus_enabled_temporary"
"$am" -c 1 sset Capture 50% cap
echo "phase=cirrus_96k_20s"
timeout -k 2s 27s "$p" hw:1,0 capture 20 96000
echo "phase=concurrent_usb_cirrus_48k_20s"
timeout -k 2s 27s "$p" hw:0,0 capture 20 48000 &
usb_pid=$!
timeout -k 2s 27s "$p" hw:1,0 capture 20 48000 &
cirrus_pid=$!
set +e
wait "$usb_pid"
usb_rc=$?
wait "$cirrus_pid"
cirrus_rc=$?
set -e
echo "concurrent_usb_exit=$usb_rc concurrent_cirrus_exit=$cirrus_rc"
test "$usb_rc" -eq 0 && test "$cirrus_rc" -eq 0
echo "TESTS_COMPLETED no_pcm_files_created=1"
