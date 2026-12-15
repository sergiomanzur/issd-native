# Audio transfer timing fix

The Ghidra investigation reproduced signal-bearing PCM loss during original
sound-transfer traffic. An isolated 1,200-frame baseline discarded 6,360 native
stereo pairs above the runtime signal threshold (about 0.198 seconds distributed
across the run), with one callback underflow.

## Causes and changes

1. CPU-derived within-frame timestamps could exceed the next frame boundary
   during uploads. Starting the following frame then moved guest time backwards
   and caused port timing to rebase. Credit is now bounded to the current frame;
   blocking SPC acknowledgement execution remains independent.
2. Startup waits expired before the original driver's 75-tick readiness delay.
   The wait budget now permits that real acknowledgement, avoiding the observed
   fabricated boot echo. A real-SPC regression catches false success.
3. Blocking echo handshakes can advance the SPC past the current guest
   timestamp, because the SPC must execute the command and retire its
   acknowledge plus the required 64-cycle post-echo settle before the next
   command is written. `apu_schedulePortWrite()` no longer rebases the
   guest-to-SPC anchor upward when the SPC is already ahead. The surplus stays
   on the base schedule and is absorbed by subsequent frame-boundary sync
   instead of becoming a permanent SPC lead that fills the output ring and
   stalls the game thread. Removing the 64-cycle settle breaks the retail voice
   driver (`$0AA8` timeout), so it is retained.
4. The DSP PCM ring now holds 65,536 native stereo pairs (about 2 seconds at
   32 kHz), enough to absorb a complete sample-upload burst within one
   emulated frame. The realtime producer wait is only a near-exhaustion safety
   guard (`DSP_SAMPLE_RING - 4096`) with the consumer mutex released; the device
   callback remains a consumer only and never invents SPC cycles.
5. Boot and reset can run while no realtime consumer is active. The new
   `RtlAudioFlushOutput()` discards stale queued PCM while retaining a
   4,096-sample (about 128 ms) cushion and resetting host fade/servo state. It
   runs after boot, before unpausing the audio device, and after both
   restart/menu reset boot paths.

Waiting is disabled for absent/paused consumers and fast-forward. A stalled
device gets one bounded 250 ms wait; subsequent writes bypass waiting until
consumption advances. Review identified that repeated timeouts per word could
freeze an upload, and a failing regression verified the correction.

No snapshot schema changed. Existing user edits were preserved. Diagnostic
executables, Ghidra data and captures remain under ignored
`build/ghidra-investigation/`.

## Measurements

Current 0.8.0-beta.3 build, Windows x64, default 48 kHz stereo audio device
(playback muted or monitored), software dummy video so simulation runs at
full speed:

| Run | Frames | Wall time | Produced | Consumed | Signal-bearing drops | Underflows | SlowFrame / echo timeout |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Tactical Wide soak, auto-start | 2,500 | 42.63 s | 1,503,008 | 1,333,207 | 0 | 0 | 0 / 0 |
| Tactical Wide live match, scripted inputs | 4,000 | 67.60 s | 2,288,213 | 2,119,255 | 0 | 0 | 0 / 0 |

The final snapshots report 106,234 and 105,926 total ring-overflow drops
respectively, unchanged during live match play after the startup boot queue;
all occurred before `RtlAudioFlushOutput()` and are below the 256/32768
signal-bearing threshold. The ring highwater is 65,536 from that startup phase;
steady live occupancy stayed near the servo cushion (~1.6-2.1 k samples).

The opt-in production device regression
(`tests/test_audio_transfer_timing.py`, 1,200 frames, muted default device)
passed in 21.04 s. Focused regressions covering handshake catch-up/no-rebase,
producer near-exhaustion pacing, boot/restart flush cushion, guest timeline,
PCM output continuity, widescreen descriptors and camera rendering passed
**11 tests, 9 subtests**.

Reproduce the muted hardware-device regression on an otherwise idle machine:

```powershell
$env:ISSD_RUN_AUDIO_TIMING = '1'
python -m pytest tests/test_audio_transfer_timing.py -q
Remove-Item Env:ISSD_RUN_AUDIO_TIMING
```

Normal `python -m pytest tests -q` skips this device-dependent check.

These results resolve the reproduced transfer-loss and full-speed stall cases.
They do not establish complete perceptual fidelity against an independent
original-game audio capture. A single unusually long/unresponsive
acknowledgement still has a bounded locked SPC execution window; the tested
retail transfers do not exhibit signal loss in that window.
