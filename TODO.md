# TODO

Ordered by priority. No compositor works with literally every application, but
finishing sections 1-4 should cover most of them.

## 0. Known bugs

- [x] `Toplevel`: connect `destroy` to `xdg_toplevel->events.destroy`, not the xdg surface
- [x] `Toplevel`: initialise `workspace` to `nullptr`
- [x] `Output`: handle `events.request_state` (needed to resize the nested window)
- [x] `wlr_output_state_finish` is skipped when the output commit fails
- [x] Reap spawned children (e.g. ignore `SIGCHLD`, restoring it in the child)
- [x] `init()` runs the event loop from the constructor; move it to a `run()` method

## 1. Input (nothing is usable without it)

- [x] `wlr_seat` and the backend's `new_input` event
- [x] Keyboard: xkb keymap, repeat info, key and modifier forwarding
- [x] Compositor keybindings: quit, spawn terminal, close window, cycle focus
- [x] Pointer: `wlr_cursor`, xcursor manager, motion, button, axis, frame
- [x] Hit testing with `wlr_scene_node_at`
- [x] Focus: keyboard enter, activated state, raise to top
- [x] Client cursor requests (`request_set_cursor`)
- [x] Clipboard and primary selection (`request_set_selection`)

## 2. Core window management (xdg-shell)

- [x] `map` / `unmap` handling, focus on map and refocus on unmap
- [x] Popups (`new_popup`): configure, parent into the scene, keep on screen. Menus break without this
- [x] Interactive move and resize
- [x] Maximize, fullscreen and minimize requests (reply even if refusing)
- [x] Dialogs and child windows (`set_parent`)
- [x] Window placement or tiling (master-stack, monocle, floating)

## 3. Workspaces and outputs

- [x] Fixed workspaces per output, as scene trees under the root
- [x] `Workspace::add`, `remove`, `set_enabled`
- [x] Switch workspaces and move windows between them
- [x] Move windows off an unplugged output, including the last one
- [x] Reposition workspace trees when the output layout changes
- [x] Reassign orphaned windows when an output appears after the last one was removed
- [ ] Multi-monitor focus
- [ ] Output scale, transform, mode and position configuration

## 4. Protocols applications expect

- [x] `xdg-decoration` (server or client side decorations)
- [ ] `viewporter` and `fractional-scale`
- [ ] `xdg-output`
- [x] `primary-selection`
- [ ] `cursor-shape`
- [ ] `xdg-activation`
- [ ] `pointer-constraints` and `relative-pointer` (games)
- [ ] `presentation-time`
- [ ] `idle-inhibit` and `ext-idle-notify`
- [ ] `text-input` and `input-method` (CJK and on-screen keyboards)
- [ ] Drag and drop, including the drag icon
- [ ] Touch, tablet and pointer gestures

## 5. X11 applications

- [ ] XWayland (`wlr_xwayland`), including override-redirect windows and `DISPLAY`

## 6. Desktop integration

- [x] `layer-shell` (panels, launchers, notifications, wallpapers)
  - [x] Per-output layer trees, exclusive zones shrink the usable area
  - [x] Popups and keyboard focus (exclusive and on-demand)
  - [x] Handle `set_layer` requests (reparent into the new layer's tree)
  - [x] Focus layer surface popups (root surface lookup)
- [x] `ext-session-lock` (screen lockers)
  - [x] Test with a real locker (`swaylock`) in a nested session
  - [x] Focus the lock surface under the cursor on multi-monitor setups
- [ ] `screencopy` / `ext-image-copy-capture` (screenshots, screen sharing)
- [ ] `xdg-desktop-portal-wlr` setup and activation environment
- [ ] `foreign-toplevel` management (taskbars)
- [ ] `output-management` and `gamma-control`
- [x] VT switching and `wlr_session` handling
  - [ ] Test on a real TTY: VT switch (also while locked), focus and layout after returning

## 7. Robustness

- [x] Clean shutdown on `SIGINT` / `SIGTERM`
- [ ] Handle GPU reset (`renderer.events.lost`)
- [x] Logging via `wlr_log_init`
- [ ] Configuration file
