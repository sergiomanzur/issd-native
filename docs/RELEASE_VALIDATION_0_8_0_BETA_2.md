# 0.8.0-beta.2 validation

- Regression test: repeated execution-mode refreshes hash the retail cartridge
  once, track active cartridge packs without rehashing, and recompute once
  when the base cartridge changes.
- Focused tests passed: cartridge mode cache, cartridge loader, interpreter
  runtime packs, gameplay hooks, bugfix context, config persistence, keyboard
  players, host input and camera world (13 passed).
- Windows x64, Linux x64, Android (versionCode 14, arm64-v8a and x86_64),
  SteamOS sniper/AppImage and Mod Studio builds rebuilt from the fixed source.
- Release packages contain no ROM, saves or personal configuration; checksums
  and archive integrity verified.
