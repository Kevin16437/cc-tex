# Changelog

All notable changes to this project are documented here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the project uses [Semantic Versioning](https://semver.org/).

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
