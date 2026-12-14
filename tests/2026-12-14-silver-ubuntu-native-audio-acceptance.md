# Silver Mac native audio baseline — 2026-12-14

Scope: real ALSA device capability inventory and three-second capture measurements, executed on silvermac (Ubuntu 24.04.5, kernel 6.8.0-139-generic), reached via SSH from the existing Ubuntu workhorse. No audio was played, and no PCM payloads were persisted or transmitted. All numeric capture measurements are aggregate-only.

## Reproducible implementation
- Source: `alsa_probe.c` (owned native ALSA interface, linked against user-bundled libasound2).
- Executable: `alsa_probe`, SHA256 `dc9b342d29c0665bc4f8eb9ee84b8d8758603ce8e5bbe34e9cf67cebd22b8f89`.
- Silver installation: `/home/bene/fcis-audio/`; workhorse: `/home/benedikt/fcis-silver-audio-diagnostics-20261214/`.
- Invocation on Silver: `LD_LIBRARY_PATH=$HOME/fcis-audio/lib ALSA_CONFIG_DIR=$HOME/fcis-audio/alsa ALSA_CONFIG_PATH=$HOME/fcis-audio/alsa/alsa.conf $HOME/fcis-audio/alsa_probe hw:0,0 probe` and `... hw:0,0 capture 3`.
- `playprobe` opens output hardware read-only for format negotiation and NEVER starts a playback stream.
- `capture` starts the physical PCM stream and computes DC-corrected RMS, peaks, sample counts, clipping, zero-value counts, ALSA waits and xruns. No sample buffers are saved.
- First `2026-12-14-baseline.txt` was an instrument error (wait before capture start) and is retained for audit only, NOT evidence of a failed device. Source was corrected with `snd_pcm_start`; `baseline-fixed.txt` is the valid baseline.

## Proven format capabilities
| Device | Capture | Playback |
| --- | --- | --- |
| `hw:0,0` C-Media USB (0d8c:0021) | Stereo S16LE 44.1/48 kHz | Stereo S16LE or packed S24_3LE 44.1/48/88.2/96 kHz |
| `hw:1,0` Cirrus CS4206 analog | Stereo S16LE/S32LE 44.1/48/88.2/96 kHz | Stereo S16LE/S32LE 44.1/48/88.2/96/176.4/192 kHz |
| `hw:1,1` Cirrus CS4206 digital | Stereo S16LE/S32LE 44.1/48/96/192 kHz | Stereo S16LE/S32LE 44.1/48/88.2/96/176.4/192 kHz |

S32LE is a 32-bit sample-container format and is NOT proof of actual 32-bit converter precision.

## Physical capture at 48 kHz, stereo S16LE, 256-frame period / 1024-frame buffer
- C-Media USB at existing mixer gain: 143,904 sample frames during 3.001 s, 0 ALSA xruns, 0 wait timeouts; AC RMS L=-79.479 dBFS, R=-79.930 dBFS. This is measured input signal, NOT calibrated noise-floor, SNR, dynamic range, distortion or sound quality.
- Cirrus analog with capture at preexisting 0% and OFF: stream yielded PCM but nearly constant -1 values, NOT useful as noise measurement. Exact mixer state was confirmed.
- Cirrus analog with reversible 3 s capture-only mixer adjustment (set about 51%/-19 dB, ON): 144,145 sample frames during 3.005 s, 0 ALSA xruns/timeouts; AC RMS L=-78.967 dBFS, R=-75.494 dBFS. No reference signal, so no quality metric. Original 0%/-51 dB/OFF capture setting was restored and re-read after the experiment. Master output remained 0%/OFF.

Configured buffer 1024/48000 = 21.33 ms and period 256/48000 = 5.33 ms; these are negotiated software/hardware-buffer parameters, NOT measured round-trip latency.

## Limits and protected hardware
- Blackmagic Intensity Extreme PCI bdbd:a124 is visible over Thunderbolt, but still has NO bound Linux driver and NO ALSA PCM device. No Blackmagic audio performance was measured.
- PipeWire/WirePlumber are NOT installed on the Silver Mac. Native ALSA test runtime is kept in user home and requires no administrator privileges or system changes.
- No known standard calibrated audio signal, line terminator or analog loopback was available for SNR, THD+N, channel separation, ADC/DAC fidelity and end-to-end latency.
- No changes were made to HDMI, Blackmagic firmware, hardware registers, loudspeakers or system mixer defaults. Reversible analog capture gain/mute change was restored.
- Physical monitor/speaker listening was not checked.

Evidence: measurements/2026-12-14-baseline-fixed.txt, measurements/2026-12-14-cirrus-unmute-restored.txt, measurements/2026-12-14-playback-formats.txt. All source and outputs are local to the two machines, not yet committed to GitHub.

## Extended stability tests (14 December, later session)

All source files were compiled on the separate Ubuntu workhorse with `cc -std=c11 -O2 -Wall -Wextra -Werror` and copied to the Silver Mac. Current source-owned binary SHA256: `f1014e437b0ae46836c025f7def8cbbd96b9fbda5b985c49981e86043ab7a699`. The updated probe accepts explicit sample rates and durations up to 60 seconds; every capture starts a real physical ALSA stream.

| Test | Hardware | Observed frames | XRUNs / timeouts | Other observations |
| --- | --- | ---: | --- | --- |
| 20 s solo, 48 kHz, stereo S16 | C-Media USB `hw:0,0` | 960,000 | 0 / 0 | L −79.623, R −80.009 dBFS (unreferenced input) |
| 20 s solo, 96 kHz, stereo S16 | Cirrus analog `hw:1,0` | 1,919,568 | 0 / 0 | L −67.557, R −61.734 dBFS (unreferenced input) |
| 20 s concurrent, 48 kHz | Cirrus analog `hw:1,0` | 960,001 | 0 / 0 | **3 full-scale samples** (L=2, R=1), peak magnitude 32,768. Intermittent transient, not yet attributed. |
| 20 s concurrent, 48 kHz | C-Media USB `hw:0,0` | 960,000 | 0 / 0 | Peak 17/16, no full-scale samples |
| 15 s solo retest, 48 kHz | Cirrus analog `hw:1,0` | 719,881 | 0 / 0 | No full-scale samples; peak 23/33 |
| 15 s concurrent retest, 48 kHz | Cirrus analog `hw:1,0` | 720,160 | 0 / 0 | No full-scale samples; peak 2/2 |
| 15 s concurrent retest, 48 kHz | C-Media USB `hw:0,0` | 719,904 | 0 / 0 | No full-scale samples; peak 18/16 |

The two concurrent runs demonstrate that distinct ALSA capture endpoints could run together for 20 and 15 seconds without reported XRUNs. They do **not** prove synchronized audio clocks, signal-path quality, exact physical round-trip latency or unlimited-session reliability.

ALSA accepted a **256-frame period** and **1,024-frame buffer**:
- At 48 kHz this corresponds to 5.333 ms period and 21.333 ms buffer.
- At 96 kHz this corresponds to 2.667 ms period and 10.667 ms buffer.

These are negotiated buffer settings, **not measured input/output round-trip latency**. Effective frames per elapsed host second cannot establish calibrated device clock drift on its own.

The 3 isolated full-scale Cirrus samples in the first simultaneous trial were absent in both 15-second retests, including simultaneous acquisition. Their cause and reproducibility are **unresolved**. The baseline RMS values are not comparable as calibrated signal-to-noise ratios because no common known test signal or input termination was measured. 32-bit ALSA containers also do not imply 32-bit conversion precision.

The Cirrus capture controls were restored to their original **0% / OFF** state after each run and verified independently; both ALSA endpoints were closed. No audio files, streaming audio, playback signals, driver changes or Blackmagic device access occurred.

Evidence retained privately on the Ubuntu workhorse:
- `measurements/20261214T133309Z-capture-stability.txt`
- `measurements/20261214T133443Z-spike-retest.txt`
- `benchmark.sh`, `spike-retest.sh`, `alsa_probe.c` (source owned)

**Next gated measurement:** known signal and verified physical input connection for signal-to-noise ratio, THD+N, channel separation, and hardware loopback latency. Absent a real input/reference, those metrics must remain OPEN. Blackmagic remains physically enumerated but has no bound Linux audio driver and is not included in the stability tests.

## Controlled analog tone-return A/B/C — 14 December 2026

**Purpose:** move beyond uncalibrated idle noise. Test for a real, reproducible 1 kHz return of a known PCM test signal over the Silver Mac's analog audio hardware. The October Phonic return could not be accepted by measuring broadband RMS; the current selective spectral measurement gives a more sensitive and channel-specific witness.

**Live physical state:** ALSA Cirrus `Headphone Jack` (numid=19) and `Line Jack` (numid=18) both reported `on`; `Auto-Mute Mode` reported `Enabled`. This indicates inserted plugs, not verified cable destinations or mixer switch states.

**Test code:** `analog_return_probe.c`, using direct full-duplex ALSA `hw:1,0`; bounded six-second physical capture with a two-second 1000 Hz sine (PCM peak 1,500/32,768, left OR right output only). Captures six one-second windows, computes DC-corrected RMS and synchronous 1000-Hz amplitude from real PCM into aggregate numbers. No WAV/PCM files or raw audio was saved, forwarded, or put in Git. `analog_return_guard.sh` (first run) and `analog_return_ab.sh` (three controlled comparisons) gate all output on observed jack presence, existing Master=0%/OFF, Capture=0%/OFF and Auto-Mute Enabled, temporarily use Master=72%/-18 dB and Capture=51%/-19 dB, then restore and verify the exact initial controls. Output duration 2s per case and app PCM peak -26.8 dBFS; no digital/HDMI/Blackmagic activation.

| Run | Digital output | Input L at 1000 Hz | Input R at 1000 Hz | Observed |
| --- | --- | ---: | ---: | --- |
| First (v1 tool) | Left, Master ON | -134.888 dBFS (window 2) | **-81.196 dBFS** | Right return appeared, left did not. The v1 classifier incorrectly evaluated left channel ONLY and issued a false negative. Its raw metrics are retained. |
| A (corrected) | Left, Master ON | -129.804 dBFS | **-81.227 dBFS** | Right input return candidate; L input not detected. |
| B (corrected) | Right, Master ON | **-83.106 dBFS** | -128.651 dBFS | Left input return candidate; R input not detected. |
| C (corrected) | Left, Master MUTED at 0% | -136.179 dBFS | -128.302 dBFS | No return candidate. |

dBFS values above are *narrowband 1000 Hz component* amplitudes in the middle one-second capture window, **not broadband RMS/SNR or final gain calibration**.

In cases A and B the tone appears on the **opposite input channel** and disappears when the actual analog Master is muted, even while the PCM playback program sends the same data. The observed correlation of source channel and receiving channel is repeatable and has a true muted negative control. This is stronger evidence of an operating analog signal path than the October uncorrelated broadband RMS attempt.

**Limits:** These tests do not independently establish whether the signal path is via the external Phonic, a crossed analog cable, a codec analog monitor route, or another physical/electrical coupling. The exact route and conventional left/right polarity are OPEN. The tests prove signal-dependent source-to-input coupling, NOT independently identified mixer routing, calibrated DAC/ADC resolution, full-band frequency response, THD+N, channel separation or absolute round-trip latency. Do not equate the output's nominal PCM value to a calibrated analog voltage. The hardware Blackmagic A124 remains unbound and was not used.

**Error correction:** The v1 classifier had a left-only check despite recording both channels and therefore reported `NO_MEASURABLE_RETURN` incorrectly. The corrected classifier evaluates independently both input channels against both pre/post tone baselines, with candidate threshold > 8 times maximum off baseline and > 0.5 PCM count. It reports `RETURN_CANDIDATE_ONLY_NEEDS_SIGNAL_PATH_AND_REPEAT` when appropriate. The source-owned final C code also corrected the text label for tests in which the right output was stimulated.

**Observed operational integrity:** Six seconds captured and two seconds played per run, 288,000 capture frames and 96,000 output frames each, no capture read errors and no playback errors. After the A/B/C experiment: Master = 0%/OFF; Capture L/R = 0%/OFF; ALSA capture and playback streams both CLOSED; PCI `BDBD:A124` still without bound driver.

Evidence retained privately and suitable for code review (no PCM payloads):
- `measurements/20261214T134600Z-analog-return.txt` (first run / false-negative classifier)
- `measurements/20261214T134659Z-analog-return-abc.txt` (corrected A/B/C)
- `analog_return_probe.c`, `analog_return_guard.sh`, `analog_return_ab.sh`.

**Next quality gate:** Identify the externally connected return route (cable and mixer switch) and measure a calibrated input-output response with a known level and a suitable protected route. Only then derive actual analog loop delay and useful THD+N/SNR figures. Do not label present signal-coupling evidence as complete analog fidelity or Blackmagic audio acceptance.
