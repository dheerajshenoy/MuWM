# Changelog

## Unreleased

### Added

- Window (`Toplevel`) support: new xdg toplevels are added to the scene,
  configured on their initial commit and removed when destroyed.
- Frame handling: outputs commit the scene and send frame-done events.
- `wl_subcompositor` and `wl_data_device_manager` globals.
- `kitty` is launched on startup.
- Workspaces: four per output, switched with Super+1 to Super+4. Focus is remembered
  per workspace, and windows move to another output if theirs is removed.
- Keyboard input: a `wlr_seat`, per-device `Keyboard` objects with an xkb
  keymap and key repeat, and key and modifier forwarding.
- Newly mapped windows are activated and given keyboard focus.
- `TODO.md` roadmap.
- Super+Shift+1 to Super+Shift+4 moves the focused window to another workspace,
  along with its parent and dialogs.
- Clean shutdown on `SIGINT` and `SIGTERM`.
- `xdg-decoration`: windows are asked to use server-side decorations. None are
  drawn yet.
- Dialogs and child windows open centred on their parent's workspace, stay above
  it and return focus to it when closed.
- Maximize and fullscreen requests, with Super+F to toggle fullscreen. Minimize
  requests are acknowledged but not supported.
- Interactive move and resize, from client requests or with Super+left drag and
  Super+right drag.
- Popup support (menus, dropdowns and tooltips), kept within the output.
- Clipboard and primary selection support.
- Outputs apply backend state requests, so the nested window can be resized.
- Keybinding manager with Super+Return (terminal), Super+Shift+Q (close window),
  Super+Shift+C (quit), Super+J / Super+K (cycle focus) and Super+1 to Super+4
  (switch workspace).
- Pointer input: a `Mouse` object with cursor movement, buttons, scrolling and
  client cursor images.
- Click to focus, which raises and activates the window.

### Changed

- Errors are logged and returned instead of thrown. An output that fails to
  initialise is skipped.
- wlroots logging is enabled at info level.
- The event loop runs from `MuWM::run()` instead of the constructor.
- `Output` keeps a pointer back to `MuWM`, and scene outputs are linked to the
  output layout.

### Fixed

- Spawned programs no longer remain as zombie processes after exiting.
- The output state is released even when committing it fails.
- Segfault when an output was destroyed.
- Destroyed outputs are now removed from the output list.
- Windows are removed when the toplevel is destroyed, not its xdg surface.
- Shutdown order, so outputs are destroyed while the scene is still alive.
