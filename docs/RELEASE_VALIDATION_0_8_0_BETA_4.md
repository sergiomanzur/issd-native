# 0.8.0-beta.4 validation

- Windows x64 Release CMake/Ninja build: passed.
- Focused regression suite (audio handshake, guest timeline, PCM output and
  producer pacing, native APU reset, menu pages/graphics/internal resolution,
  config persistence and roots, renderer reset, keyboard players, local
  multiplayer, match options, mod stack, release assembly and the Mod Studio
  tests): 79 passed, 1 skipped (the opt-in device audio timing test), 11
  subtests passed in 150 s.
- New `test_menu_pages.py` covers the reorganised overlay: top-level row order
  and Back targets, the Display & Performance and System pages (settings
  persistence, no stale save context), stepper/heading/footer clicks, rendering
  of every page at 256x224, 400x224, 400x120, 400x60 and 1920x1080, and the FPS
  counter (text, hitch and PAUSED states, layout inside safe insets, colours,
  garbage inputs). The renderer-reset test now also covers the counter's own
  texture.
- Audio: DSP register writes and CPU/SPC port writes were compared with
  beta.3 over 2,400 frames including a live match and matched exactly, with no
  echo timeouts and no slow frames on a modded and an unmodded match. The
  longest sound-upload burst frame fell from about 84 ms to about 23 ms in
  80 s menu runs. A periodic every-N-seconds hitch could not be reproduced on
  this machine in any version, so that part rests on the user's play test.
- Live Windows run with the FPS counter on: the panel read 60 FPS, game rate
  60 and about 17 ms frame time in a real match. The overlay pages and the
  counter drawn over the open overlay were checked in the offscreen render
  tests, not in a live window.
- Linux x86-64 CMake/Ninja build under WSL Ubuntu 24.04: passed; 300-frame
  headless boot reached the target frame count with clean exit and zero
  SlowFrame messages.
- Mod Studio Windows executable rebuilt (28.9 MB); packaged GUI `--selftest`
  passed.
- Android Gradle release for 0.8.0-beta.4 / versionCode 16: arm64-v8a and
  x86_64 APK built, contains both ABIs, verifies under APK Signature Scheme v2
  and is signed with the retained development certificate SHA-256
  `4259e5033f3128b6cce50ba4fe9f43d966af9add3ddcc4d2e9fdc5baff390fa0`, the same
  certificate as beta.3.
- SteamOS compatibility build inside an Ubuntu 22.04 builder container (glibc
  2.35, requirement floor GLIBC_2.34 <= 2.36): passed. The AppImage reuses the
  type-2 runtime of the published beta.3 AppImage (SHA-256 verified against that
  release's SHA256SUMS) with a zstd SquashFS of the AppDir; its offset matches
  the runtime size, it holds no ROM or saves, and it completed a 300-frame
  no-FUSE headless boot with clean exit and zero SlowFrame messages. The
  optional `libsamplerate` helper that beta.3 happened to bundle is no longer
  bundled: SDL loads it only when asked for a non-default resampler, which the
  game never does.
- PS5 experimental package built with the pinned public PS5 payload SDK and
  PacBrew SDL2 and built ROM-free (`ISSD_PS5_ALLOW_MISSING_ROM=1`). UltraPack
  fPKG validation: 40 passed, 0 warned, 0 failed. PS5 port static tests: 6
  passed. The title ZIP and PKG contain no cartridge image or ROM bytes.
  **Not run on PS5 hardware.**
- Known pre-existing failure, unchanged from beta.3: the stand-alone
  `apu_port_guest_time_test.c` fails 2 checks.
- Not run: the full test suite (over an hour) and the opt-in device audio
  timing test. Physical Steam Deck, Android device and PS5 acceptance remain
  pending.
