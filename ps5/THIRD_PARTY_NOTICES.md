# PS5 port third-party notices

This port reuses and adapts the following upstream components. Nothing here
includes Sony SDK files, firmware, keys, or proprietary runtime modules.

- **ps5-native-app-boilerplate** — Copyright (C) 2026 BlackBearReloaded,
  GPL-3.0-or-later. Source and script files under `tooling/`, `tools/` and
  `runtime/libc.prx.sha256` are derived from the boilerplate and retain their
  SPDX headers. The clean-room runtime shim emitted from
  `tooling/native/libc_builder.cpp` is GPL-3.0-or-later and contains no Sony
  implementation code.
- **syobon-action-ps5 build tooling** — Copyright (C) 2026 Andrei Kvapil,
  GPL-3.0-or-later (Ninja build helper, open-mode ZIP helper, presentation
  validation and build-script improvements derived from the boilerplate).
- **PS5 payload SDK** (`ps5-payload-dev/sdk`, v0.42) — GPL-3.0-or-later;
  public headers, stubs and LLVM target support. Downloaded at build time to
  `ps5/.deps/native/ps5-payload-sdk` after SHA-256 verification.
- **PacBrew ports** (`ps5-payload-dev/pacbrew-repo`, v0.40.2) — prebuilt
  PS5 libraries, including SDL2 2.30.12 (zlib license), libiconv (LGPL),
  libsamplerate (BSD-2-Clause), libSce* system import stubs, and their
  transitive dependencies. Downloaded at build time to `ps5/.deps/pacbrew`.
  Review the licenses shipped in the PacBrew sysroot before redistributing
  binaries built against it.
- **PS5 UltraPack** (`knutwurst/ps5-ultrapack`, v3.0.0) — GPL-3.0-or-later
  with additional section 7 attribution terms recorded in its `LICENSE` and
  `NOTICE`. Used only as a build-time packaging tool; downloaded to
  `ps5/.deps/ultrapack`.
- **zlib** 1.3.2 — zlib license. Downloaded from upstream and compiled locally
  for the host-side FSELF/ELF conversion tooling; not linked into the title.
- **SNESRecomp runner, ISSD disassembly reference, and ISSD web editor
  reference** — see the repository root `README.md` and component license
  files. The PS5 port compiles the same shared game and runner sources.

## Presentation art

`sce_sys/icon0.png` comes from the repository's existing launcher icon.
`sce_sys/pic0.dds`, `sce_sys/pic1.dds` and their PNG sources are original
artwork drawn procedurally by `ps5/tools/make_presentation_assets.py` with
Pillow; they contain no game pixels or third-party images. DirectXTex
`texconv` (MIT) was used only to encode the BC7 DDS files and is not
redistributed.

Original ISSD Native code and this PS5 port adapt its build scripts under the
repository's GPL-3.0 license; see the root `LICENSE`.
