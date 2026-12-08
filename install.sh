#!/bin/sh
# cc-tex installer.
#   curl -fsSL https://raw.githubusercontent.com/Kevin16437/cc-tex/main/install.sh | sh
#   sh install.sh [--no-tex] [--uninstall]
# Puts cctex in ~/.local/bin (override with PREFIX=...), downloads Tectonic there if there is no TeX engine,
# and adds the Claude Code Stop hook.  It never edits your shell rc files.
set -eu

URL="https://github.com/Kevin16437/cc-tex/releases/latest/download/cctex-macos-universal.tar.gz"
BIN="${PREFIX:-$HOME/.local}/bin"
tex=1 uninstall=0
for a in "$@"; do
  case "$a" in
    --no-tex) tex=0 ;;
    --uninstall) uninstall=1 ;;
    *) echo "usage: install.sh [--no-tex] [--uninstall]" >&2; exit 2 ;;
  esac
done

if [ "$uninstall" = 1 ]; then
  if [ -x "$BIN/cctex" ]; then "$BIN/cctex" uninstall || true; rm -f "$BIN/cctex"; fi
  echo "removed $BIN/cctex and the Stop hook."
  if [ -f "$HOME/.cache/cc-tex/installed-tectonic" ]; then
    rm -f "$BIN/tectonic" "$HOME/.cache/cc-tex/installed-tectonic"
    echo "removed $BIN/tectonic (installed by cc-tex); its package cache is ~/Library/Caches/TectonicProject.Tectonic."
  fi
  echo "the formula cache is in ~/.cache/cc-tex (delete it if you like)."
  exit 0
fi

[ "$(uname -s)" = Darwin ] || { echo "cc-tex runs on macOS only." >&2; exit 1; }
mkdir -p "$BIN"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
src=$(cd "$(dirname "$0")" 2>/dev/null && pwd || true)
if curl -fsSL "$URL" -o "$tmp/cctex.tar.gz" 2>/dev/null && tar xzf "$tmp/cctex.tar.gz" -C "$tmp" cctex 2>/dev/null; then
  install -m 755 "$tmp/cctex" "$BIN/cctex"
  echo "installed the release binary: $BIN/cctex"
elif [ -n "$src" ] && [ -f "$src/Makefile" ] && [ -f "$src/src/cctex.h" ]; then
  echo "no release download; building from source in $src"
  make -C "$src" cctex
  install -m 755 "$src/cctex" "$BIN/cctex"
  echo "installed: $BIN/cctex"
else
  echo "could not download $URL" >&2
  echo "check your network, or: git clone https://github.com/Kevin16437/cc-tex && cd cc-tex && make install" >&2
  exit 1
fi

# A TeX engine: an existing latex + dvipng is used as is; otherwise Tectonic, the official
# single-file build (about 22 MB download, system libraries only, no Homebrew dependencies).
TECTONIC_VERSION="${TECTONIC_VERSION:-0.17.0}"
MARK="$HOME/.cache/cc-tex/installed-tectonic"
has() { command -v "$1" >/dev/null 2>&1 || [ -x "/Library/TeX/texbin/$1" ] || [ -x "$BIN/$1" ]; }
if [ "$tex" = 1 ] && ! { has latex && has dvipng; } && ! has tectonic; then
  case "$(uname -m)" in arm64) arch=aarch64 ;; *) arch=x86_64 ;; esac
  turl="https://github.com/tectonic-typesetting/tectonic/releases/download/tectonic%40$TECTONIC_VERSION/tectonic-$TECTONIC_VERSION-$arch-apple-darwin.tar.gz"
  echo "no TeX engine found: downloading Tectonic $TECTONIC_VERSION (~22 MB) into $BIN (skip with --no-tex)"
  if curl -fsSL "$turl" -o "$tmp/tectonic.tar.gz" && tar xzf "$tmp/tectonic.tar.gz" -C "$tmp" tectonic; then
    install -m 755 "$tmp/tectonic" "$BIN/tectonic"
    mkdir -p "$(dirname "$MARK")" && : > "$MARK"
    echo "installed: $BIN/tectonic"
    echo "the first render downloads the TeX packages cc-tex uses (~45 MB, once)."
  else
    echo "could not download Tectonic. Later, either rerun this script or: brew install tectonic" >&2
  fi
fi

"$BIN/cctex" install || true
echo
"$BIN/cctex" doctor || true
echo
case ":$PATH:" in
  *":$BIN:"*) ;;
  *) echo "note: $BIN is not on your PATH; add this to ~/.zshrc:  export PATH=\"$BIN:\$PATH\"" ;;
esac
echo "done. Open a split next to Claude Code and run: cctex"
echo "tip: a short alias saves typing; add to ~/.zshrc:  alias t=cctex"
