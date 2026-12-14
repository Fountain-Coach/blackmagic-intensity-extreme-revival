#!/bin/bash
# Repeat capture under identical gain without changing any output.
set -euo pipefail
export LD_LIBRARY_PATH="$HOME/fcis-audio/lib"
export ALSA_CONFIG_DIR="$HOME/fcis-audio/alsa"
export ALSA_CONFIG_PATH="$HOME/fcis-audio/alsa/alsa.conf"
p="$HOME/fcis-audio/alsa_probe"
am="$HOME/fcis-audio/amixer"
out="$HOME/fcis-audio/measurements"
log="$out/$(date -u +%Y%m%dT%H%M%SZ)-spike-retest.txt"
exec > >(tee "$log") 2>&1
echo "date=$(date -Is) hostname=$(hostname) status=SPIKE_RETEST_NON_PLAYBACK"
"$am" -c 1 sget Capture
if ! "$am" -c 1 sget Capture | grep -Fq 'Capture 0 [0%] [-51.00dB] [off]'; then echo "ABORT unexpected original capture mixer state"; exit 2; fi
restore() {
 set +e
 "$am" -c 1 sset Capture 0% nocap >/dev/null
 echo "RESTORED_CIRRUS_CAPTURE:"
 "$am" -c 1 sget Capture | tail -n 2
}
trap restore EXIT
"$am" -c 1 sset Capture 50% cap >/dev/null
echo "test_1=cirrus_solo_48k_15s"
timeout -k 2s 22s "$p" hw:1,0 capture 15 48000
echo "test_2=cirrus_concurrent_usb_48k_15s"
timeout -k 2s 22s "$p" hw:1,0 capture 15 48000 &
c_pid=$!
timeout -k 2s 22s "$p" hw:0,0 capture 15 48000 &
u_pid=$!
set +e
wait "$c_pid"; c_rc=$?
wait "$u_pid"; u_rc=$?
set -e
echo "exit_cirrus=$c_rc exit_usb=$u_rc"
test "$c_rc" -eq 0 && test "$u_rc" -eq 0
echo "all_tests_completed=1 audio_saved=0 playback_attempted=0"
