# Changelog

## Unreleased

### Added

- Window (`Toplevel`) support: new xdg toplevels are added to the scene,
  configured on their initial commit and removed when destroyed.
- Frame handling: outputs commit the scene and send frame-done events.
- `wl_subcompositor` and `wl_data_device_manager` globals.
- `kitty` is launched on startup.
- `Workspace` skeleton (not functional yet).
- Keyboard input: a `wlr_seat`, per-device `Keyboard` objects with an xkb
  keymap and key repeat, and key and modifier forwarding.
- Newly mapped windows are activated and given keyboard focus.
- `TODO.md` roadmap.

### Changed

- `Output` keeps a pointer back to `MuWM`, and scene outputs are linked to the
  output layout.

### Fixed

- Segfault when an output was destroyed.
- Destroyed outputs are now removed from the output list.
- Shutdown order, so outputs are destroyed while the scene is still alive.
