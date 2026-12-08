<div align="center">

<img src="docs/assets/logo.svg" width="112" alt="cc-tex logo">

# cc-tex

**A featherweight side pane that typesets Claude Code's math in your terminal.**

[![License: MIT](https://img.shields.io/badge/license-MIT-F2B84B.svg)](LICENSE)
[![Platform](https://img.shields.io/badge/platform-macOS%20%7C%20Linux-lightgrey.svg)](#requirements)
[![Release](https://img.shields.io/github/v/release/Kevin16437/cc-tex?color=4a4e66&label=release)](https://github.com/Kevin16437/cc-tex/releases)
[![Stars](https://img.shields.io/github/stars/Kevin16437/cc-tex?style=flat&color=4a4e66)](https://github.com/Kevin16437/cc-tex/stargazers)

English | [中文](README_ZH.md)

**[Website](https://kevin16437.github.io/cc-tex/) · [Quick start](#quick-start) · [Guide](docs/GUIDE.md) · [FAQ](#faq) · [Changelog](CHANGELOG.md)**

</div>

<p align="center">
  <img src="docs/assets/before-after.png" alt="Left: Claude Code's answer as raw LaTeX in a plain terminal. Right: the same answer in cc-tex, with typeset formulas and a drawn table." width="100%">
</p>

Claude Code prints math as raw LaTeX: `$\frac{QK^\top}{\sqrt{d_k}}$`, `\begin{align}`, pipes and dashes. **cc-tex** runs in a terminal split next to it and mirrors the conversation with the formulas typeset by real TeX, inline math sitting on the text baseline, and tables drawn as tables. Claude Code itself is not modified; cc-tex only reads the transcript files it already writes.

## Features

- **Real typesetting.** Inline `$…$` / `\(…\)`, display `$$…$$` / `\[…\]`, and `align`, `gather`, `multline`, `equation` environments are rendered by TeX and shown at native pixel size, not scaled bitmaps or ASCII art.
- **Inline math on the baseline.** Small formulas are placed inside the sentence, aligned to the baseline of the surrounding Latin and CJK text. Fonts are newtx (Times-like, heavier strokes than Computer Modern, which sits better next to CJK).
- **Readable markdown.** Tables are drawn with box characters (CJK-width aware, math allowed inside cells); headings, lists, bold and code are styled.
- **Live.** The pane updates while Claude is still writing.
- **The whole history.** A vim-style pager over every turn of the session; jump between turns, switch sessions, or pick one from a list that uses the same names as Claude Code (`/rename` > auto title > first prompt). `y` copies a turn's raw markdown + LaTeX.
- **Lightweight.** One native binary of ~400 KB, about 3 MB of memory when idle, near-zero CPU. No multi-GB MacTeX required (see [below](#lightweight-by-design)).

## Quick start

**Let your agent do it.** Paste this into Claude Code (or any coding agent):

```text
Set up cc-tex on this machine by following https://raw.githubusercontent.com/Kevin16437/cc-tex/main/docs/AGENT_SETUP.md
```

It checks what you already have, installs only what is missing (Tectonic, cc-tex, the hook), asks before touching your shell config, and verifies with `cctex doctor`. The instructions are in [docs/AGENT_SETUP.md](docs/AGENT_SETUP.md).

**Or by hand:**

```sh
curl -fsSL https://raw.githubusercontent.com/Kevin16437/cc-tex/main/install.sh | sh
```

The script puts `cctex` in `~/.local/bin`, downloads the single-file Tectonic build there if you have no TeX at all (skip with `sh -s -- --no-tex`), adds the Stop hook (`cctex install`, with a backup of your settings) and runs `cctex doctor`. It never edits your shell config.

Then, in Ghostty, press <kbd>Cmd</kbd>+<kbd>D</kbd> next to your Claude Code pane and run `cctex`. That's it. Press <kbd>?</kbd> for keys.

A short alias is handy: `alias t=cctex` in `~/.zshrc`.

New to all of this? The step-by-step [Guide](docs/GUIDE.md) walks through everything, including terminal setup and troubleshooting.

## Requirements

- macOS (Apple Silicon or Intel; the release binary is universal), or Linux (x86_64 or arm64; static binaries, any distribution). Windows: run Claude Code and cc-tex inside WSL, with WezTerm as the terminal.
- A terminal that speaks the **Kitty graphics protocol**: [Ghostty](https://ghostty.org) (recommended on macOS), [kitty](https://sw.kovidgoyal.net/kitty/), or [WezTerm](https://wezterm.org). Not inside tmux. GNOME Terminal, Konsole, Alacritty, Terminal.app, iTerm2 and Windows Terminal show text but no formulas.
- A TeX engine: either `latex` + `dvipng` with the newtx and preview packages (a full TeX Live / MacTeX), or **Tectonic**, which the installer fetches for you. On Linux, Tectonic's output is rasterized with `pdftoppm` (package `poppler-utils`, preinstalled on most desktops).
- Claude Code, which writes the transcripts cc-tex reads (`~/.claude/projects/*/*.jsonl`).

## Install

**One-liner** (downloads the release binary to `~/.local/bin`):

```sh
curl -fsSL https://raw.githubusercontent.com/Kevin16437/cc-tex/main/install.sh | sh
```

**Release tarball:** download `cctex-macos-universal.tar.gz`, `cctex-linux-x86_64.tar.gz` or `cctex-linux-aarch64.tar.gz` from [Releases](https://github.com/Kevin16437/cc-tex/releases), extract, and put `cctex` somewhere on your `PATH`.

**From source** (needs a C++17 compiler and zlib: the Xcode command line tools on macOS, `build-essential zlib1g-dev` on Debian/Ubuntu):

```sh
git clone https://github.com/Kevin16437/cc-tex.git
cd cc-tex && make && make install
```

Check the setup with `cctex doctor`: it reports the terminal, the TeX engine it found, the hook, and the cache.

## Usage

```text
cctex                    full-screen pager, follows the most recently active session
cctex -p                 pick a session first
cctex <name|id-prefix>   open a specific session (partial name match)
cctex -a                 append mode: print new replies from all sessions
cctex --stream [-n N]    append mode for the current session (replay the last N turns)
cctex install            add the Stop hook to ~/.claude/settings.json (a backup is made)
cctex uninstall          remove the hook
cctex doctor             check terminal, TeX engine, hook and cache
cctex --version
```

### Keys

| Key | Action |
|---|---|
| `j` / `k`, `↓` / `↑`, wheel | scroll one line |
| `Ctrl-d` / `Ctrl-u` | half page down / up |
| `Space` / `b` | page down / up |
| `gg` / `G` | top / bottom |
| `n` / `N` | next / previous turn |
| `H` / `L`, `←` / `→` | previous / next session |
| `p` or `s` | session picker (`j`/`k`, `Enter`, `1`–`9`, `/` to search, `Esc`) |
| `y` | copy this turn's raw markdown + LaTeX |
| `?` | help |
| `q` | quit |

### Configuration

| Variable | Default | Meaning |
|---|---|---|
| `CCTEX_SCALE` | `1.1` | formula size relative to the terminal font |
| `CCTEX_DPI` | auto | render resolution; by default derived from the terminal cell height |
| `CCTEX_FG` | matches a light-grey foreground | formula colour, e.g. `CCTEX_FG="rgb 0.82 0.82 0.82"` |
| `CCTEX_ENGINE` | `auto` | `auto`, `latex` (latex + dvipng) or `tectonic` |

### Ask Claude for LaTeX

cc-tex can only typeset what Claude writes as LaTeX. Adding a line to your `~/.claude/CLAUDE.md` makes that consistent:

```markdown
When explaining math, write formulas in LaTeX ($…$ inline, $$…$$ or align for display); a side pane renders them.
```

## Lightweight by design

You do **not** need MacTeX (several GB). cc-tex uses whatever is cheapest on your machine:

- If `latex` and `dvipng` are already installed, it uses them.
- Otherwise it uses **[Tectonic](https://tectonic-typesetting.github.io)** a single-file TeX engine with no dependencies. `install.sh` downloads the official build (22 MB) into `~/.local/bin`; on first use it fetches only the packages cc-tex needs (about 45 MB, once). That is about 100 MB on disk in total, against roughly 10 GB for MacTeX. PDF to PNG conversion uses macOS's built-in CoreGraphics, so there is no Ghostscript or ImageMagick either.

| | |
|---|---|
| Binary | ~400 KB, universal (arm64 + x86_64), no runtime dependencies |
| Memory when idle | about 3 MB |
| CPU when idle | blocked in `select`, plus one `stat` per second |
| Stop hook cost | about 3 ms per reply (appends one line to a log) |

## How it works

A few decisions keep it fast and quiet:

1. **The hook does almost nothing.** Claude Code's Stop hook only appends one line (session id + time) to an events log. No rendering happens inside Claude Code's process, so it never slows Claude down.
2. **Transcripts are read incrementally.** The viewer remembers its offset in each `.jsonl` and parses only what was appended.
3. **Formulas are a content-addressed cache.** Each formula is keyed by its source and settings, rendered once, and reused across turns and sessions. TeX errors are remembered too, so a broken formula is not recompiled on every redraw; it is shown as red source instead.
4. **Only what you look at is rendered.** Formulas of the session on screen are compiled in one batched TeX run on a background thread; other sessions cost nothing until you open them.
5. **Images go to the terminal once.** Each image is transmitted a single time through the Kitty graphics protocol; scrolling only re-places it.
6. **Idle means idle.** The main loop sleeps in `select` and checks file sizes once a second.
7. **Exact baselines.** TeX reports each formula's height and depth (via `dvipng --depth` or a marker in Tectonic's log), so inline math lines up with the text. `align` is rewritten to `aligned` (no equation numbers in a side pane).

More detail in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Related projects

Other people have attacked the same problem from different angles:

| Project | Where it runs | Math | Notes |
|---|---|---|---|
| [samox73/claude-code-latex](https://github.com/samox73/claude-code-latex) | inside Claude Code (a mod), kitty / Ghostty | display math, bundled MathJax, no TeX | inline math not rendered; needs Claude Code ≥ 2.1.287 mods |
| [d-weber/claude-canvas](https://github.com/d-weber/claude-canvas) | VS Code webview canvas | KaTeX | editor-based |
| [MahammadNuriyev62/claude-code-katex](https://github.com/MahammadNuriyev62/claude-code-katex) | VS Code extension | KaTeX | editor-based |
| [shivamstaq/ccview](https://github.com/shivamstaq/ccview) | terminal | none | history browser for Claude Code sessions |
| **cc-tex** | terminal side pane, Claude Code untouched (one hook) | inline + display + tables, real TeX | full history and session browsing, small native binary |

If you want math rendered in place inside Claude Code, claude-code-latex is the closer fit. If you live in VS Code, the KaTeX extensions are. cc-tex is for terminal users who want a separate, typeset reading pane.

## FAQ

<details>
<summary><strong>The pane shows text but no formulas or images.</strong></summary>

Images need the Kitty graphics protocol. Use Ghostty, kitty or WezTerm directly, not inside tmux or screen (they don't pass the images through). Terminal.app and iTerm2 do not support this protocol.
</details>

<details>
<summary><strong>Formulas appear as grey LaTeX source.</strong></summary>

Grey means not rendered yet. Either the render is still running (first Tectonic run), or no TeX engine was found: run `cctex doctor`, then rerun `install.sh` or `brew install tectonic`. Restart cctex afterwards. A formula in **red** failed to compile: it has an error or uses a package cc-tex doesn't load. The rest still render.
</details>

<details>
<summary><strong>The first render is slow.</strong></summary>

With Tectonic, the very first run downloads the packages cc-tex uses (about 45 MB, once). That takes from under a minute to several minutes depending on your network; text is readable meanwhile and the status bar says so. Behind a proxy, set `HTTPS_PROXY`. After that, formulas come from the cache and appear almost instantly.
</details>

<details>
<summary><strong>Formulas are too big or too small.</strong></summary>

Set `CCTEX_SCALE` (default `1.1`), e.g. `export CCTEX_SCALE=1.0`. Size follows the terminal font automatically, so changing the font size also works.
</details>

<details>
<summary><strong>Does it cost tokens or slow Claude Code down?</strong></summary>

No. cc-tex never talks to Claude or the network (except Tectonic fetching packages once). It reads local transcript files, and the optional hook appends one line to a log.
</details>

<details>
<summary><strong>Can I use it with several Claude Code windows?</strong></summary>

Yes. By default it follows the session that replied most recently and marks other sessions with new replies; press `p` to switch, or open one pane per session with `cctex <name>`.
</details>

<details>
<summary><strong>Linux? Windows?</strong></summary>

Linux works the same way: the installer picks the right static binary (x86_64 or arm64), use kitty, WezTerm or Ghostty, and make sure `pdftoppm` is installed if you use Tectonic. `y` copies through `wl-copy`, `xclip` or `xsel`, or through the terminal (OSC 52) if none is installed.

On Windows, install Claude Code inside WSL and run cc-tex there in a WezTerm split; Windows Terminal cannot show the images. If Claude Code runs on Windows itself, point cc-tex at its transcripts with `CCTEX_PROJECTS=/mnt/c/Users/<you>/.claude/projects cctex`.
</details>

## Contributing

Bug reports and pull requests are welcome. Please open an issue before starting on a larger feature. See [CONTRIBUTING.md](CONTRIBUTING.md).

## License

[MIT](LICENSE) © 2026 Kevin16437

cc-tex is an unofficial community project. It is not affiliated with, endorsed by, or sponsored by Anthropic. "Claude" and "Claude Code" are used only to describe compatibility.
