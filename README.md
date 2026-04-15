# copysend

`copysend` is a Meson-based project template for small C/C++ command-line apps.
`copysend` is one **example app** in this template; more apps can be added in the same repository.

## Repository layout

- `src/` - source code for apps and shared pieces
- `tests/` - unit tests (`*_unit.c`) using the Check framework
- `debian/` - Debian packaging metadata
- `meson.build` - top-level build definition and helper targets

## Example app: `copysend`

`copysend` serves clipboard items sequentially.
Each accepted paste request sends the current item and then advances to the next one.

```bash
copysend [OPTION]... [FILE]...
copysend [OPTION]... -e ITEM...
```

Input behavior:

- `FILE...` (default): parse files by extension
  - `.md` / `.markdown` -> markdown list parser
  - `.json` -> JSON parser
  - others -> plain chunk parser
- No `FILE`: read stdin and parse as plain chunks
- `-e ITEM...`: use remaining command-line args as text items

Main options:

- `-e` text arguments mode
- `-d`, `--dump` print parsed items and exit
- `-b`, `--blanklines=N` plain chunk separator
- `-r`, `--raw` disable trim and C-escape decoding
- `-w`, `--sys-window=MS` early system-read protection window
- `-k`, `--key` enable key-triggered advance (Ctrl+V / Shift+Insert)
- `-s`, `--selection-request` enable SelectionRequest-triggered advance
- `-c`, `--cancel` / `-i`, `--ignore` SelectionClear behavior
- `-n`, `--notify` GUI notifications
- `-v`, `--verbose` / `-q`, `--quiet` logging levels
- `-h`, `--help`, `--version`

## Build and test

### Build dependencies

```bash
sudo apt install meson ninja-build gcc pkg-config check
```

### Configure and build

Use the absolute build directory `/build`:

```bash
meson setup /build
ninja -C /build
```

### Run tests

```bash
meson test -C /build
```

Unit tests are auto-discovered from `tests/*_unit.c` and registered in Meson.

## i18n (gettext)

`copysend` uses gettext translations under `po/` (`*.po` + generated `.mo` files).

- Installed runtime loads translations from system locale dir.
- Dev runtime (`/build/copysend`) prefers project-local translations from `/build/po` if present.

### Sync translation catalogs

Use `posync` to update catalogs from current source strings:

```bash
ninja -C /build posync
```

`posync` will:

- add missing messages into each language from `po/LINGUAS`
- remove obsolete messages no longer used in source

### Build translation files

```bash
ninja -C /build
```

### Quick locale testing

Prefer `LANGUAGE=<lang>` for predictable gettext selection in dev shells:

```bash
LANGUAGE=ja /build/copysend -h
LANGUAGE=zh_CN /build/copysend -h
```

`LANG=<lang>.<encoding>` may depend on whether that locale is generated on your system.

## Install / symlink helpers

Normal install:

```bash
meson install -C /build
```

Debug symlink workflow (under configured prefix):

```bash
ninja -C /build install-symlinks
ninja -C /build uninstall-symlinks
```

## Debian package

```bash
dpkg-buildpackage -us -uc
```

## License

Copyright (C) 2026 Lenik <copysend@bodz.net>

Licensed under **AGPL-3.0-or-later**.  
This project explicitly opposes AI exploitation and AI hegemony, and rejects
mindless MIT-style licensing and politically naive BSD-style licensing.  
See `LICENSE` for the full text and supplemental project terms.
