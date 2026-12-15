# 0.8.0-beta.3 validation

- Windows x64 Release CMake/Ninja build: passed.
- Focused regression suite: audio handshake/no-rebase catch-up, near-exhaustion
  producer pacing, boot/reset flush cushion and render-state reset, guest
  timeline, PCM output continuity, widescreen long/full graphics-row actor
  descriptors, camera geometry/actors/world and Tactical Wide field smoothing
  (11 passed, 9 subtests).
- Additional widescreen reliability, release assembly, local multiplayer and
  config persistence checks: 18 passed.
- Opt-in muted default-device regression (`test_audio_transfer_timing.py`,
  1,200 frames): 1 passed in 21.04 s.
- Full-speed real-device validation on Windows with software dummy video:
  2,500-frame Tactical Wide soak (42.63 s) and 4,000-frame scripted Tactical
  Wide live match (67.60 s) completed with zero `SlowFrame` warnings, zero
  `port echo timeout` messages, zero output underflows and zero signal-bearing
  PCM drops.
- Linux x86-64 CMake/Ninja build under WSL Ubuntu 24.04: passed; 300-frame
  headless boot smoke test reached target frame count with clean exit.
- Mod Studio Windows executable rebuilt (28.9 MB); packaged GUI `--selftest`
  passed.
- Android Gradle release for 0.8.0-beta.3 / versionCode 15: arm64-v8a and
  x86_64 APK built, contains both ABIs, and is signed with the retained
  development certificate SHA-256
  `4259e5033f3128b6cce50ba4fe9f43d966af9add3ddcc4d2e9fdc5baff390fa0`.
- SteamOS compatibility build inside Ubuntu 22.04 builder container (glibc
  2.35, requirement floor GLIBC_2.34 <= 2.36): passed. ROM-free AppImage built
  with bundled compatible SDL/helper libraries and completed a 300-frame
  no-FUSE headless smoke test with clean exit.
- Release packages contain no ROM, saves or personal configuration; SHA256SUMS,
  zip/tar integrity, Linux executable permissions and APK contents verified.
- Packaged Windows ZIP completed a 300-frame headless boot smoke test with
  clean exit.
