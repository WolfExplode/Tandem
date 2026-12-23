# Tandem

A lightweight, script-friendly file explorer for Windows. Keep the core small: new functionality goes in an addon (`Tandem/addons`, guide in `Tandem/ADDONS.md`) unless it can't work as one.

## Build and test

- `build.ps1` builds `Tandem/Tandem.exe`.
- `tests/run.ps1` runs every test hidden, and saves pictures to look over.

This repo is public. Personal paths and private tools belong in `Tandem/addons/my-*.js`, which git ignores.
