# cc-tex guide

English | [中文](GUIDE_ZH.md)

**Shortcut:** if you use Claude Code or another coding agent, paste `Set up cc-tex on this machine by following https://raw.githubusercontent.com/Kevin16437/cc-tex/main/docs/AGENT_SETUP.md` and let it do steps 3–5 (and ask you about the rest). The rest of this guide is for doing it yourself.

This guide assumes a Mac and nothing else; on Linux or Windows, read it together with [Linux and Windows (WSL)](#linux-and-windows-wsl) at the end. It takes about ten minutes. If you already use Ghostty and Homebrew, skip to [step 3](#3-install-cc-tex).

- [1. Install Homebrew](#1-install-homebrew)
- [2. Install a terminal: Ghostty](#2-install-a-terminal-ghostty)
- [3. Install cc-tex](#3-install-cc-tex)
- [4. Install a TeX engine](#4-install-a-tex-engine)
- [5. Connect cc-tex to Claude Code (hook)](#5-connect-cc-tex-to-claude-code-hook)
- [6. First run](#6-first-run)
- [7. Reading and navigating](#7-reading-and-navigating)
- [8. Sessions](#8-sessions)
- [9. Ask Claude to write LaTeX](#9-ask-claude-to-write-latex)
- [10. Configuration](#10-configuration)
- [11. kitty and WezTerm](#11-kitty-and-wezterm)
- [12. Troubleshooting](#12-troubleshooting)
- [13. Uninstall](#13-uninstall)
- [Linux and Windows (WSL)](#linux-and-windows-wsl)

## 1. Install Homebrew

Homebrew is the usual package manager on macOS. Check whether you have it:

```sh
brew --version
```

If the command is not found, install it from [brew.sh](https://brew.sh) (one command, it will ask for your password) and open a new terminal window afterwards.

## 2. Install a terminal: Ghostty

cc-tex draws formulas as images using the **Kitty graphics protocol**. macOS's Terminal.app and iTerm2 don't support it; Ghostty, kitty and WezTerm do. Ghostty is recommended: it is fast, native, and has splits built in.

```sh
brew install --cask ghostty
```

Open Ghostty. A few settings make the side pane look its best. Ghostty reads `~/.config/ghostty/config` (create the file if it doesn't exist):

```ini
# ~/.config/ghostty/config
font-family = JetBrains Mono     # any monospace font you like
font-size = 13
foreground = d0d0d0              # cc-tex's default formula colour matches this grey
window-padding-x = 6
```

Reload with <kbd>Cmd</kbd>+<kbd>Shift</kbd>+<kbd>,</kbd> or restart Ghostty.

Splits you will use:

| Keys | Action |
|---|---|
| <kbd>Cmd</kbd>+<kbd>D</kbd> | split to the right |
| <kbd>Cmd</kbd>+<kbd>Shift</kbd>+<kbd>D</kbd> | split downwards |
| <kbd>Cmd</kbd>+<kbd>[</kbd> / <kbd>Cmd</kbd>+<kbd>]</kbd> | move between splits |
| drag the divider | resize |

## 3. Install cc-tex

Pick one.

**One-liner** (recommended). Downloads the universal binary into `~/.local/bin`:

```sh
curl -fsSL https://raw.githubusercontent.com/Kevin16437/cc-tex/main/install.sh | sh
```

**Release tarball.** Download `cctex-macos-universal.tar.gz` from the [Releases page](https://github.com/Kevin16437/cc-tex/releases), then:

```sh
tar xzf cctex-macos-universal.tar.gz
mkdir -p ~/.local/bin && mv cctex ~/.local/bin/
```

**From source.** Needs the Xcode command line tools (`xcode-select --install`):

```sh
git clone https://github.com/Kevin16437/cc-tex.git
cd cc-tex
make
make install
```

Make sure `~/.local/bin` is on your `PATH`. If `cctex --version` says "command not found", add this line to `~/.zshrc` and open a new tab:

```sh
export PATH="$HOME/.local/bin:$PATH"
```

While you are in `~/.zshrc`, a short alias saves typing:

```sh
alias t=cctex
```

(Avoid aliasing it to `view`: that name is already taken by vim.)

## 4. Install a TeX engine

cc-tex needs something that turns LaTeX into pictures. You do **not** need MacTeX, which is several GB.

- If you already have TeX installed (`which latex dvipng` prints two paths), you're done; cc-tex uses it.
- Otherwise cc-tex uses **Tectonic**, a single-file TeX engine with no dependencies. If you ran `install.sh` in step 3, it already downloaded it into `~/.local/bin`. To do it by hand, take `tectonic-*-apple-darwin.tar.gz` for your Mac from the [Tectonic releases](https://github.com/tectonic-typesetting/tectonic/releases) and put `tectonic` in `~/.local/bin`, or run `brew install tectonic` (which pulls in more libraries).

  The first time cc-tex renders a formula, Tectonic downloads the packages it needs: about 45 MB, once. Depending on your network that takes from under a minute to several minutes; the text is readable in the meantime. Behind a proxy, set `HTTPS_PROXY`. After that everything is local (about 100 MB in total).

Check everything with:

```sh
cctex doctor
```

It reports the terminal, which TeX engine was found, whether the hook is installed, and where the formula cache lives.

## 5. Connect cc-tex to Claude Code (hook)

This step is optional but recommended. It lets cc-tex know the moment Claude finishes a reply in any session, so it can follow the active session and tell you when another session has something new.

```sh
cctex install
```

This adds a **Stop hook** to `~/.claude/settings.json` (a backup of the original file is saved next to it). The hook only appends one line, the session id and a timestamp, to a small log file. It does not render anything and takes about 3 ms, so Claude Code is not slowed down. The entry looks roughly like this:

```json
{
  "hooks": {
    "Stop": [
      { "hooks": [ { "type": "command", "command": "/Users/you/.local/bin/cctex hook" } ] }
    ]
  }
}
```

Claude Code picks up hook changes for new sessions; restart any Claude Code session that was already running.

Without the hook cc-tex still works: it watches the transcript files directly.

## 6. First run

1. Open Ghostty and start Claude Code as usual (`claude`).
2. Press <kbd>Cmd</kbd>+<kbd>D</kbd> to split the window. A new shell opens on the right.
3. Type `cctex` (or `t`) and press Enter.
4. Ask Claude something with math, for example: *"Explain scaled dot-product attention with the key formulas."*

The right pane follows the conversation and typesets the formulas, even while Claude is still writing. A 50/50 split works well; give the right pane at least 70 columns so tables fit.

## 7. Reading and navigating

The pane is a full-screen pager with vim-style keys. Press <kbd>?</kbd> at any time to see them.

| Key | Action |
|---|---|
| `j` / `k`, `↓` / `↑`, trackpad or wheel | scroll one line |
| `Ctrl-d` / `Ctrl-u` | half page down / up |
| `Space` / `b` | page down / up |
| `gg` / `G` | top / bottom of the session |
| `n` / `N` | next / previous turn |
| `y` | copy this turn's raw markdown + LaTeX to the clipboard |
| `q` | quit |

When you are at the bottom, new output scrolls into view automatically. If you have scrolled up to read something, cc-tex leaves you there.

## 8. Sessions

cc-tex can show any Claude Code session, including old ones.

- `H` / `L` (or `←` / `→`) step to the previous / next session.
- `p` or `s` opens the **session picker**. Sessions carry the same names you see in Claude Code: the name you gave with `/rename`, otherwise Claude Code's automatic title, otherwise the first prompt. In the picker: `j` / `k` to move, `Enter` to open, `1`–`9` to jump, `/` to search, `Esc` to go back.
- A dot in the status bar means another session has a new reply.

From the command line:

```sh
cctex -p                 # start in the picker
cctex attention          # open the session whose name contains "attention"
cctex 5f0c2a             # or by id prefix
cctex --stream -n 3      # append-only output of the current session, last 3 turns first
cctex -a                 # append-only output of new replies from all sessions
```

Only the session on screen is rendered. Formulas are cached by content, so reopening a session, or a formula that appeared before, is instant.

## 9. Ask Claude to write LaTeX

Claude sometimes writes math as plain text (`x^2 + y^2`) or Unicode. cc-tex can only typeset LaTeX, so tell Claude to use it. Add one line to `~/.claude/CLAUDE.md` (applies to all projects) or to a project's `CLAUDE.md`:

```markdown
When explaining math, write formulas in LaTeX ($…$ inline, $$…$$ or align for display); a side pane renders them.
```

## 10. Configuration

cc-tex is configured with environment variables. Put them in `~/.zshrc`:

| Variable | Default | Meaning |
|---|---|---|
| `CCTEX_SCALE` | `1.1` | formula size relative to the terminal font. `1.1` matches newtx to CJK text; try `1.0` for Latin-only text |
| `CCTEX_DPI` | auto | render resolution. By default it is derived from the terminal's cell height, so formulas are pixel-exact |
| `CCTEX_FG` | `rgb 0.82 0.82 0.82` | formula colour, as a TeX colour. Match it to your terminal foreground (`d0d0d0` is 0.82) |
| `CCTEX_ENGINE` | `auto` | `auto` prefers `latex`+`dvipng` and falls back to Tectonic; force one with `latex` or `tectonic` |

Example for a light theme:

```sh
export CCTEX_FG="rgb 0.15 0.15 0.18"
```

Changing these changes the cache key, so formulas are re-rendered with the new settings.

## 11. kitty and WezTerm

Both support the Kitty graphics protocol, so cc-tex works the same way; only the split keys differ.

**kitty** — enable the splits layout and bind a key in `~/.config/kitty/kitty.conf`:

```conf
enabled_layouts splits,stack
map cmd+d launch --location=vsplit --cwd=current
```

**WezTerm** — in `~/.wezterm.lua`:

```lua
local wezterm = require 'wezterm'
local config = wezterm.config_builder()
config.keys = {
  { key = 'd', mods = 'CMD', action = wezterm.action.SplitHorizontal { domain = 'CurrentPaneDomain' } },
}
return config
```

Then split and run `cctex` in the new pane.

## 12. Troubleshooting

Start with `cctex doctor`; it catches most problems.

**Images don't show at all, only text.**
You are probably inside tmux or screen, or in a terminal without Kitty graphics (Terminal.app, iTerm2, VS Code's terminal). Run cctex in a native Ghostty / kitty / WezTerm split. tmux is not supported for now.

**Formulas show as grey LaTeX source.**
Grey means not rendered yet. Either the first Tectonic run is still downloading packages (the status bar says so), or no TeX engine was found: run `cctex doctor`, install an engine as in step 4, and restart cctex.

**A formula shows in red.**
It failed to compile: it has an error, or uses a package cc-tex does not load (for example CJK text inside `\text{}`). The failure is remembered so it is not recompiled on every redraw. The rest of the reply is unaffected.

**The first render takes a while.**
Tectonic is downloading its packages (only the first time, about 45 MB). Later renders come from the cache.

**Formulas are too big, too small, or blurry.**
Set `CCTEX_SCALE` (e.g. `1.0`). Size follows the terminal font size, so if you changed the font while cctex was running, quit and start it again. Avoid setting `CCTEX_DPI` unless you need to; the automatic value is pixel-exact.

**Formulas are hard to see on a light background.**
Set `CCTEX_FG` to a dark colour (see [Configuration](#10-configuration)).

**The pane doesn't follow my current conversation.**
Install the hook (`cctex install`) and restart that Claude Code session, or press `p` and choose it.

**`cctex: command not found`.**
`~/.local/bin` is not on your `PATH`; see [step 3](#3-install-cc-tex).

## 13. Uninstall

```sh
cctex uninstall            # removes the Stop hook from ~/.claude/settings.json
rm ~/.local/bin/cctex      # or wherever you put the binary
```

`cctex doctor` shows where the formula cache is; delete that directory too if you want. If you installed Tectonic only for cc-tex:

```sh
brew uninstall tectonic
rm -rf ~/Library/Caches/Tectonic
```

cc-tex never modifies your Claude Code transcripts.

## Linux and Windows (WSL)

The macOS steps above map one to one; only the tools differ.

1. **Terminal.** Install [kitty](https://sw.kovidgoyal.net/kitty/binary/) (`curl -L https://sw.kovidgoyal.net/kitty/installer.sh | sh /dev/stdin`, no root needed), [WezTerm](https://wezterm.org) or Ghostty. GNOME Terminal, Konsole and Alacritty cannot show the formulas. In kitty, split with <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Enter</kbd>.
2. **cc-tex.** The same one-liner works: `curl -fsSL https://raw.githubusercontent.com/Kevin16437/cc-tex/main/install.sh | sh`. It picks the static x86_64 or arm64 binary, downloads Tectonic if your TeX cannot be used, and adds the hook.
3. **pdftoppm.** With Tectonic, pages are rasterized by `pdftoppm`. Most desktops have it; otherwise `sudo apt install poppler-utils` (Debian/Ubuntu), `sudo dnf install poppler-utils` (Fedora) or `sudo pacman -S poppler` (Arch). `cctex doctor` tells you.
4. **An existing TeX Live** is used only if it has newtx, mathtools, bm and preview (`texlive-fonts-extra` and `texlive-latex-extra` on Debian). A minimal `texlive-latex-base` is skipped in favour of Tectonic, which is much smaller than adding those packages.
5. **Clipboard.** `y` uses `wl-copy`, `xclip` or `xsel` when present, otherwise the terminal's own clipboard escape (OSC 52), which kitty, WezTerm and Ghostty accept.

**Windows.** Install Claude Code inside WSL (Ubuntu), install cc-tex there with the one-liner, and use WezTerm as the terminal (Windows Terminal cannot show the images). Split with <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Alt</kbd>+<kbd>%</kbd> and run `cctex`. If Claude Code runs on Windows itself rather than in WSL, point cc-tex at its transcripts: `CCTEX_PROJECTS=/mnt/c/Users/<you>/.claude/projects cctex`.

Uninstalling is the same as on macOS; Tectonic's package cache lives in `~/.cache/Tectonic` on Linux.

