# Changelog

All notable changes to this project are documented here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the project uses [Semantic Versioning](https://semver.org/).

## [0.2.0] - 2026-12-09

### Added

- Linux support: static x86_64 and arm64 binaries (musl, any distribution), built in CI. Tectonic output is rasterized with `pdftoppm` on Linux.
- `install.sh` detects macOS / Linux and the CPU, and falls back to `wget` when `curl` is missing.
- `y` copies through `wl-copy`, `xclip` or `xsel` on Linux, otherwise through the terminal (OSC 52).
- Windows via WSL is documented (WezTerm as the terminal).

### Changed

- An existing `latex` is used only if it has the packages the preamble needs (newtx, mathtools, bm, preview); otherwise Tectonic is preferred. The check is cached, so it costs nothing after the first run.
- `install.sh` downloads the official single-file Tectonic build instead of `brew install tectonic` (Homebrew's build brings a few hundred MB of libraries).
- SHA-1 for cache keys is now built in (same keys as before, existing caches stay valid).

## [0.1.0] - 2026-12-08

First public release.

### Added

- Full-screen, vim-style side pane that mirrors Claude Code conversations from `~/.claude/projects/*/*.jsonl`, read incrementally, with live updates while Claude is writing.
- LaTeX typesetting through TeX: inline `$…$` / `\(…\)`, display `$$…$$` / `\[…\]`, `align`, `gather`, `multline`, `equation`. Native pixel size, inline formulas aligned to the text baseline, newtx fonts.
- Markdown rendering: tables drawn with box characters (CJK-width aware), headings, lists, emphasis, code.
- Navigation: scroll, half/full page, top/bottom, next/previous turn, previous/next session, session picker with search, synced with Claude Code session names; copy a turn's raw markdown + LaTeX with `y`.
- Append modes: `cctex --stream [-n N]` and `cctex -a`.
- `cctex install` / `cctex uninstall` for the Stop hook (with backup of `~/.claude/settings.json`), `cctex doctor`.
- Lightweight engine selection: existing `latex` + `dvipng`, or Tectonic with CoreGraphics for PDF to PNG. No MacTeX required.
- Content-addressed formula cache shared across sessions; failures remembered; batched background rendering of only the visible session.
- Universal macOS binary (Apple Silicon + Intel), install script.

[0.1.0]: https://github.com/Kevin16437/cc-tex/releases/tag/v0.1.0
