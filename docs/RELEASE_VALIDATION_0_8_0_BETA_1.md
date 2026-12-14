# 0.8.0-beta.1 validation

- Windows x64 Release CMake/Ninja build: passed.
- Linux x86-64 CMake/Ninja build under WSL Ubuntu 24.04: passed.
- Android Gradle release for 0.8.0-beta.1 / versionCode 13: arm64-v8a and
  x86_64 passed; APK v2 signature verified and matches the existing beta
  development certificate SHA-256
  `4259e5033f3128b6cce50ba4fe9f43d966af9add3ddcc4d2e9fdc5baff390fa0`.
- SteamOS sniper build passed with highest required GLIBC symbol 2.29;
  ROM-free AppImage built and completed a 300-frame no-FUSE headless smoke
  test with a clean exit.
- Frozen Mod Studio executable rebuilt and packaged selftest passed.
- Cartridge runtime checks: interpreter-everywhere expanded IPS/BPS hacks,
  modified bank-$80 code, 6 MB ExHiROM + SRAM, HiROM `.smc` + SRAM, and camera
  per-scanline HDMA tests passed.
- Focused regression checks covering cartridge/mod conversion, validator,
  keyboard players, looks, kits/patterns, mod packs, gameplay hooks and release
  assembly passed.
- PS5 experimental build: ROM-free title folder, open-mode ZIP and fPKG built;
  UltraPack fPKG validation passed 40/40; static PS5 tests passed. Hardware
  playtesting remains pending.

Release assembly uses an explicit public file list and produces SHA256SUMS.
Checksums, archive integrity, executable permissions, Windows package headless
startup and absence of ROM/save/config files in packages were verified.
Physical device acceptance remains pending as described in the release notes.
