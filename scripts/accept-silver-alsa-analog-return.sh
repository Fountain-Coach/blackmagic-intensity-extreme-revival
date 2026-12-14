#!/bin/bash
# Bounded A/B/C analog-return diagnosis: output-left, output-right, muted output-left.
# No audio files. No raw samples retained. Physical output is app -27 dBFS at most.
set -euo pipefail
export LD_LIBRARY_PATH="$HOME/fcis-audio/lib"
export ALSA_CONFIG_DIR="$HOME/fcis-audio/alsa"
export ALSA_CONFIG_PATH="$HOME/fcis-audio/alsa/alsa.conf"
am="$HOME/fcis-audio/amixer"
probe="$HOME/fcis-audio/analog_return_probe"
log="$HOME/fcis-audio/measurements/$(date -u +%Y%m%dT%H%M%SZ)-analog-return-abc.txt"
exec > >(tee "$log") 2>&1
echo "date=$(date -Is) host=$(hostname) experiment=analog_return_ABC"
echo "NOTE previous tool v1 erroneously checked left input only; this checks both."
echo "OUTER_BOUNDS 3x6s capture 2s tone each, maximum app PCM=1500/32768"
echo "JACK_PREFLIGHT"
for id in 18 19; do
  "$am" -c 1 cget numid="$id"
  "$am" -c 1 cget numid="$id" | grep -q '^  : values=on$' || { echo "ABORT jack disconnected"; exit 11; }
done
"$am" -c 1 sget 'Auto-Mute Mode' | grep -Fq "Item0: 'Enabled'" || { echo "ABORT automute off"; exit 12; }
echo "PRE_MIXER"
"$am" -c 1 sget Master
"$am" -c 1 sget Capture
"$am" -c 1 sget Master | grep -Fq 'Playback 0 [0%] [-63.50dB] [off]' || { echo "ABORT master unexpected";exit 13; }
"$am" -c 1 sget Capture | grep -Fq 'Capture 0 [0%] [-51.00dB] [off]' || { echo "ABORT capture unexpected";exit 14; }
restore(){
  set +e
  echo "RESTORING_AND_VERIFYING_ORIGINAL_CONTROLS"
  "$am" -c 1 sset Master 0% mute
  "$am" -c 1 sset Capture 0% nocap
  "$am" -c 1 sget Master
  "$am" -c 1 sget Capture
}
trap restore EXIT
trap 'exit 130' INT TERM
"$am" -c 1 sset Capture 50% cap
"$am" -c 1 sset Master 72% unmute
echo "RUN_A_QUIET_LEFT_OUTPUT_TO_BOTH_INPUTS"
timeout -k 2s 13s "$probe" left
echo "RUN_B_QUIET_RIGHT_OUTPUT_TO_BOTH_INPUTS"
timeout -k 2s 13s "$probe" right
echo "RUN_C_LEFT_OUTPUT_WITH_HARDWARE_MASTER_MUTED"
"$am" -c 1 sset Master 0% mute
timeout -k 2s 13s "$probe" left
echo "COMPLETED no_audio_stored=1 no_blackmagic_access=1"
