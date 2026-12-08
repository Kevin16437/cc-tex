# Contributing

Thanks for your interest in cc-tex.

## Reporting bugs

Please include:

- the output of `cctex doctor`
- your terminal and its version (Ghostty, kitty, WezTerm)
- macOS version and chip (Apple Silicon / Intel)
- for rendering problems, the LaTeX source of the formula (press `y` in the pane to copy the turn)

Please remove anything private from transcripts before pasting them.

## Pull requests

- Open an issue first for anything larger than a small fix, so we can agree on the approach.
- Keep it light. cc-tex is meant to stay a small native binary with no runtime dependencies; changes that add a dependency, a background service, or noticeable idle CPU need a strong reason.
- Build and check before submitting:

  ```sh
  make
  ./cctex doctor
  ```

- Test in at least one Kitty-graphics terminal, with both a TeX Live engine and Tectonic if your change touches rendering.
- Match the existing code style; keep commits focused.

The design is described in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## License

By contributing, you agree that your contributions are licensed under the [MIT License](LICENSE).
