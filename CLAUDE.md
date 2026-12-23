# Tandem

A lightweight, script-friendly file explorer for Windows. Keep the core small: new functionality goes in an addon (`Tandem/addons`, guide in `Tandem/ADDONS.md`) unless it can't work as one.

## Directory Opus docs

They are in the `Dopus-Scripts` repo, cloned next to this one. That repo may not be on every PC.

- `../Dopus-Scripts/Documentation/Directory Opus Manual/`: the manual as about 1,000 `.txt` files, in folders by topic. Search it by keyword. For example, metadata is under `file_operations/editing_metadata/`.
- `../Dopus-Scripts/Documentation/DOpus_SCRIPTING.md`: notes on Opus scripting.
- The rest of `../Dopus-Scripts` is the Opus scripts Tandem's addons need to cover.

Use the docs to find out what people need, not how to build it. Opus is old: decide the best design for Tandem on its own merits. Never copy Opus's text, icons or artwork.

## Build and test

- `build.ps1` builds `Tandem/Tandem.exe`.
- `tests/run.ps1` runs every test hidden, and saves pictures to look over.

This repo is public. Personal paths and private tools belong in `Tandem/addons/my-*.js`, which git ignores.
