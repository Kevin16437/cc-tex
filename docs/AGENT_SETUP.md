# cc-tex: setup instructions for AI agents

You are an AI coding agent (Claude Code, Codex, Cursor, …) and the user asked you to set up **cc-tex** on their machine (macOS or Linux; on Windows, inside WSL). Follow these steps in order. Every step is idempotent: check first, act only if needed, then verify. Report what you did at the end.

Ground rules:

- macOS or Linux (x86_64 / arm64). On Windows, work inside WSL. Never use `sudo` yourself; if a system package is needed (Linux: `poppler-utils`), give the user the command.
- Ask the user before installing an application (Homebrew, Ghostty, kitty) or editing a file in their home directory that is not created by cc-tex (`~/.zshrc`, `~/.claude/CLAUDE.md`). `cctex install` edits `~/.claude/settings.json` itself and makes a backup; that is expected.
- Do not touch other hooks or settings in `~/.claude/settings.json`.
- Never alias `view` (it is `/usr/bin/view`, i.e. vim). The suggested alias is `t`.
- Keep it light: do not install MacTeX, TeX Live or BasicTeX. If no TeX is present, use Tectonic.

## 1. Check the machine

```sh
uname -sm; (sw_vers -productVersion || grep PRETTY_NAME /etc/os-release) 2>/dev/null
echo "TERM_PROGRAM=$TERM_PROGRAM TERM=$TERM TMUX=${TMUX:-}"
command -v brew latex dvipng tectonic pdftoppm cctex claude
```

- cc-tex draws images with the Kitty graphics protocol. Supported terminals: **Ghostty** (recommended on macOS), **kitty** (easy on Linux), WezTerm (also on Windows for WSL). Apple Terminal, iTerm2, GNOME Terminal, Konsole, Alacritty and Windows Terminal show text but no formulas.
- If `$TMUX` is set, tell the user that images do not show inside tmux; cc-tex should run in a plain terminal split.

## 2. Terminal (only if the user has none of Ghostty / kitty / WezTerm)

Ask the user, then:

```sh
brew install --cask ghostty                                             # macOS
curl -L https://sw.kovidgoyal.net/kitty/installer.sh | sh /dev/stdin    # Linux: kitty into ~/.local/kitty.app, no root
```

If `brew` is missing, do not pipe the Homebrew installer yourself; give the user the command from https://brew.sh and wait.

## 3. TeX engine

Nothing to do here: the installer in step 4 asks `cctex doctor` whether the existing `latex` + `dvipng` is usable (it needs newtx, mathtools, bm and preview) and, only if not, downloads the official single-file **Tectonic** build (10–22 MB, no dependencies) into `~/.local/bin`. On Linux, Tectonic also needs `pdftoppm` (`poppler-utils`); if `cctex doctor` reports it missing, give the user the install command for their distribution. Do not use `brew install tectonic` unless that download fails; Homebrew's build pulls in a few hundred MB of libraries.

On the first render Tectonic downloads the packages cc-tex uses (about 45 MB, once; from under a minute to several minutes depending on the network). Behind a proxy, export `HTTPS_PROXY` / `HTTP_PROXY` for that first run. Formulas stay grey until it finishes.

## 4. Install cc-tex

```sh
curl -fsSL https://raw.githubusercontent.com/Kevin16437/cc-tex/main/install.sh | sh
```

This puts `cctex` (and Tectonic, if needed) in `~/.local/bin`, runs `cctex install` and `cctex doctor`. Verify:

```sh
command -v cctex || echo 'add ~/.local/bin to PATH'
cctex --version
```

If `~/.local/bin` is not on `PATH`, ask the user before adding `export PATH="$HOME/.local/bin:$PATH"` to `~/.zshrc`.

Alternative without the script: download `cctex-macos-universal.tar.gz` (or `cctex-linux-x86_64.tar.gz` / `cctex-linux-aarch64.tar.gz`) from https://github.com/Kevin16437/cc-tex/releases/latest, extract `cctex` into `~/.local/bin`, `chmod +x` it, then run `cctex install`.

## 5. Connect to Claude Code

```sh
cctex install      # adds a Stop hook to ~/.claude/settings.json (backup: settings.json.bak-cctex)
cctex doctor       # every line should say ok
```

The hook only appends one line to a log when Claude finishes a reply. It never blocks Claude Code. A running Claude Code session may need a restart to pick it up.

## 6. Short alias (optional, ask first)

```sh
type t >/dev/null 2>&1 && echo "t is taken: pick another name" || echo "alias t=cctex" >> ~/.zshrc
```

## 7. Let Claude write LaTeX (optional, ask first)

Append to `~/.claude/CLAUDE.md`:

```markdown
When explaining math, write formulas in LaTeX: $…$ inline, $$…$$ or align for display.
A side pane (cc-tex) renders them; keep short expressions in plain text when that reads fine.
```

## 8. Tell the user how to use it

- In Ghostty, next to the Claude Code pane, press Cmd+D to split and run `cctex` (or `t`).
- It follows the most recent session and shows the whole history. Keys: j/k scroll, n/N previous/next turn, H/L switch session, p pick a session (`/` to search), y copy a turn's raw text, ? help, q quit.
- The very first render with Tectonic waits for its package download (see step 3). After that renders take well under a second and are cached.

## Troubleshooting

| Symptom | Fix |
|---|---|
| Formulas show as grey LaTeX source | Not rendered yet: first Tectonic download still running, or no engine (`cctex doctor`; rerun step 4). |
| Formulas show in red | That formula failed to compile; it is skipped. The rest still render. |
| No images at all | Not a Kitty-graphics terminal, or inside tmux. Use Ghostty/kitty/WezTerm without tmux. |
| Formulas too big or small | `CCTEX_SCALE=1.0 cctex` (default 1.1). |
| Pane does not update when Claude finishes | Run `cctex install`, restart Claude Code. |

## Uninstall

```sh
cctex uninstall                 # removes the hook (settings backup is kept)
curl -fsSL https://raw.githubusercontent.com/Kevin16437/cc-tex/main/install.sh | sh -s -- --uninstall   # or the lines below
rm -f ~/.local/bin/cctex
rm -rf ~/.cache/cc-tex          # formula cache
```

Remove the `alias t=cctex` line from `~/.zshrc` if you added it. `brew uninstall tectonic` if nothing else uses it.
