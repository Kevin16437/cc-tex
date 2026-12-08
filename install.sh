#!/bin/sh
# cc-tex installer for macOS and Linux.
#   curl -fsSL https://raw.githubusercontent.com/Kevin16437/cc-tex/main/install.sh | sh
#   sh install.sh [--no-tex] [--uninstall]
# Puts cctex in ~/.local/bin (override with PREFIX=...), downloads Tectonic there if there is no TeX engine,
# and adds the Claude Code Stop hook.  It never edits your shell rc files.
set -eu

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
    echo "removed $BIN/tectonic (installed by cc-tex); its package cache is ~/Library/Caches/TectonicProject.Tectonic (macOS) or ~/.cache/Tectonic (Linux)."
  fi
  echo "the formula cache is in ~/.cache/cc-tex (delete it if you like)."
  exit 0
fi

os=$(uname -s) arch=$(uname -m)
case "$os/$arch" in
  Darwin/*) asset=cctex-macos-universal.tar.gz ;;
  Linux/x86_64|Linux/amd64) asset=cctex-linux-x86_64.tar.gz; tarch=x86_64 ;;
  Linux/aarch64|Linux/arm64) asset=cctex-linux-aarch64.tar.gz; tarch=aarch64 ;;
  *) echo "cc-tex has no prebuilt binary for $os/$arch; build it from source: make && make install" >&2; exit 1 ;;
esac
URL="https://github.com/Kevin16437/cc-tex/releases/latest/download/$asset"
dl() { if command -v curl >/dev/null 2>&1; then curl -fsSL "$1" -o "$2"; else wget -qO "$2" "$1"; fi; }
mkdir -p "$BIN"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
src=$(cd "$(dirname "$0")" 2>/dev/null && pwd || true)
if dl "$URL" "$tmp/cctex.tar.gz" 2>/dev/null && tar xzf "$tmp/cctex.tar.gz" -C "$tmp" cctex 2>/dev/null; then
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

# A TeX engine.  cctex itself decides whether an existing latex + dvipng is usable (it needs a few
# packages such as newtx); if not, the official single-file Tectonic build is downloaded next to it
# (about 10-22 MB, no other dependencies).
TECTONIC_VERSION="${TECTONIC_VERSION:-0.17.0}"
MARK="$HOME/.cache/cc-tex/installed-tectonic"
engine_ok() { PATH="$BIN:$PATH" "$BIN/cctex" doctor 2>/dev/null | grep -q '^engine: .*: ok$'; }
if [ "$tex" = 1 ] && ! engine_ok; then
  if [ "$os" = Darwin ]; then
    case "$arch" in arm64) t=aarch64-apple-darwin ;; *) t=x86_64-apple-darwin ;; esac
  else
    t=$tarch-unknown-linux-musl
  fi
  turl="https://github.com/tectonic-typesetting/tectonic/releases/download/tectonic%40$TECTONIC_VERSION/tectonic-$TECTONIC_VERSION-$t.tar.gz"
  echo "no usable TeX engine: downloading Tectonic $TECTONIC_VERSION into $BIN (skip with --no-tex)"
  if dl "$turl" "$tmp/tectonic.tar.gz" && tar xzf "$tmp/tectonic.tar.gz" -C "$tmp" tectonic; then
    install -m 755 "$tmp/tectonic" "$BIN/tectonic"
    mkdir -p "$(dirname "$MARK")" && : > "$MARK"
    echo "installed: $BIN/tectonic"
    echo "the first render downloads the TeX packages cc-tex uses (~45 MB, once)."
  else
    echo "could not download Tectonic; rerun this script later." >&2
  fi
fi
if [ "$os" = Linux ] && ! command -v pdftoppm >/dev/null 2>&1; then
  echo "note: Tectonic output is rasterized with pdftoppm, which is missing. Install poppler:"
  echo "      sudo apt install poppler-utils   |   sudo dnf install poppler-utils   |   sudo pacman -S poppler"
fi

"$BIN/cctex" install || true
echo
"$BIN/cctex" doctor || true
echo
case "${SHELL##*/}" in bash) rc="~/.bashrc" ;; fish) rc="~/.config/fish/config.fish" ;; *) rc="~/.zshrc" ;; esac
case ":$PATH:" in
  *":$BIN:"*) ;;
  *) echo "note: $BIN is not on your PATH; add this to $rc:  export PATH=\"$BIN:\$PATH\"" ;;
esac
echo "done. In a Ghostty / kitty / WezTerm split next to Claude Code, run: cctex"
echo "tip: a short alias saves typing; add to $rc:  alias t=cctex"
