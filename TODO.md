# TODO

Ordered by priority. No compositor works with literally every application, but
finishing sections 1-4 should cover most of them.

- [x] `wayland-sessions/muwm.desktop` for display managers (`DesktopNames=MuWM`)
- [x] Master-stack: `width * 2 / 3` + `width / 3` can be 1px short of the full width (e.g. 1366), leaving a gap on the right; derive the stack width from the remainder
- [x] `Toplevel`: connect `destroy` to `xdg_toplevel->events.destroy`, not the xdg surface
- [x] `Toplevel`: initialise `workspace` to `nullptr`
- [x] `Output`: handle `events.request_state` (needed to resize the nested window)
- [x] `wlr_output_state_finish` is skipped when the output commit fails
- [x] Reap spawned children (e.g. ignore `SIGCHLD`, restoring it in the child)
- [x] `init()` runs the event loop from the constructor; move it to a `run()` method
- [x] `wlr_seat` and the backend's `new_input` event
- [x] Keyboard: xkb keymap, repeat info, key and modifier forwarding
- [x] Compositor keybindings: quit, spawn terminal, close window, cycle focus
- [x] Pointer: `wlr_cursor`, xcursor manager, motion, button, axis, frame
- [x] Hit testing with `wlr_scene_node_at`
- [x] Focus: keyboard enter, activated state, raise to top
- [x] Client cursor requests (`request_set_cursor`)
- [x] Clipboard and primary selection (`request_set_selection`)
- [x] `map` / `unmap` handling, focus on map and refocus on unmap
- [x] Popups (`new_popup`): configure, parent into the scene, keep on screen. Menus break without this
- [x] Interactive move and resize
- [x] Maximize, fullscreen and minimize requests (reply even if refusing)
- [x] Dialogs and child windows (`set_parent`)
- [x] Window placement or tiling (master-stack, monocle, floating)
- [x] Workspaces per output, as scene trees under the root
- [x] `Workspace::add`, `remove`, `set_enabled`
- [x] Switch workspaces and move windows between them
- [x] Workspaces keyed by number and named from `workspace.names`; `workspace.on_demand` creates them when first used and destroys them once empty
- [x] Sync workspaces with the config on reload (labels, creation, destruction, windows of removed workspaces move to the last one)
- [x] Crop tiled windows to their cell, so a client with a larger minimum size (e.g. Firefox) does not overflow it
- [x] Run nested: skip scale, transform and adaptive sync on Wayland-backend outputs, skip libinput config for other devices, close layer surfaces when their output is destroyed
- [x] Move windows off an unplugged output, including the last one
- [x] Reposition workspace trees when the output layout changes
- [x] Reassign orphaned windows when an output appears after the last one was removed
- [x] Multi-monitor focus
- [x] Output scale, transform, mode and position configuration
- [x] `xdg-decoration` (server or client side decorations)
- [x] `viewporter` and `fractional-scale`
- [x] `xdg-output`
- [x] `primary-selection`
- [x] `cursor-shape`
- [x] `xdg-activation`
- [x] `presentation-time`
- [x] `idle-inhibit` and `ext-idle-notify`
- [x] Drag and drop, including the drag icon
- [x] pointer gestures
- [x] `layer-shell` (panels, launchers, notifications, wallpapers)
- [x] Per-output layer trees, exclusive zones shrink the usable area
- [x] Popups and keyboard focus (exclusive and on-demand)
- [x] Handle `set_layer` requests (reparent into the new layer's tree)
- [x] Focus layer surface popups (root surface lookup)
- [x] `ext-session-lock` (screen lockers)
- [x] Test with a real locker (`swaylock`) in a nested session
- [x] Focus the lock surface under the cursor on multi-monitor setups
- [x] `screencopy` / `ext-image-copy-capture` (screenshots, screen sharing)
- [x] `xdg-desktop-portal-wlr` setup and activation environment
- [x] `foreign-toplevel` management (taskbars)
- [x] `output-management` and `gamma-control`
- [x] `output-power-management` (turning screens off, e.g. `wlopm`)
- [x] `data-control`, `wlr` and `ext` (clipboard managers)
- [x] `xdg-foreign` v1 and v2 (portal dialogs attached to the app's window)
- [x] `single-pixel-buffer`
- [x] `ext-workspace` (workspace modules in bars)
- [x] `xdg-dialog`, `xdg-toplevel-icon` and `xdg-toplevel-tag`
- [x] `xdg-system-bell` (marks the ringing window urgent)
- [x] `alpha-modifier`
- [x] `export-dmabuf` (older capture tools, e.g. `wlrobs`)
- [x] `server-decoration` (older KDE decoration protocol)
- [x] `fixes`
- [x] VT switching and `wlr_session` handling
- [x] Test on a real TTY: VT switch (also while locked), focus and layout after returning
- [x] Clean shutdown on `SIGINT` / `SIGTERM`
- [x] Logging via `wlr_log_init`
- [x] Configuration file
- [x] Replace the three workspace loops in `Output::init` with one: group the trees by kind
- [x] Create `tiled`, `floating` and `fullscreen` group trees on `Output`, in stacking order: BACKGROUND, BOTTOM, tiled, floating, TOP, fullscreen, OVERLAY
- [x] Create each workspace's trees as children of the matching group
- [x] Position only the groups in `arrange_layers` and put the workspace trees at (0, 0), or the output offset is applied twice
- [x] Recheck `on_destroy` and the other places that set a workspace tree's position
- [x] `keyboard-shortcuts-inhibit` (VMs, remote desktop)
- [x] `virtual-keyboard` (`wtype`, remote desktop)
- [x] `virtual-pointer` (`ydotool`-style tools, remote desktop)
- [ ] `pointer-constraints` and `relative-pointer` (games)
- [ ] `text-input` and `input-method` (CJK and on-screen keyboards)
- [ ] Touch, tablet
- [ ] XWayland (`wlr_xwayland`), including override-redirect windows and `DISPLAY`
- [ ] Handle GPU reset (`renderer.events.lost`)
- [x] Restoring a maximized or fullscreen window moved to a smaller output can place it off-screen (`saved` holds the old output's position); clamp it to the new output
- [ ] `Workspace::update_visibility()`: `tree` enabled only when the workspace is active and has no fullscreen window; `set_enabled`, entering or leaving fullscreen and `remove` must all use it
- [ ] Move the fullscreen window's children (`collect_family`) into `fullscreen_tree`, or a dialog opened from a fullscreen app becomes invisible
- [ ] Tile after moving by mouse
- [ ] Rearrange window by mouse moving
- [ ] Test on two outputs: moving an output in the layout, unplugging one (group trees, `on_destroy`), and quitting a nested session with layer-shell clients running
- [ ] Test reload with a shorter and a longer `workspace.names`, and with `on_demand` switched both ways
- [ ] Reload does not reset `config` before re-running `init.lua`, so removing an option keeps its old value (unverified, affects every option)
- [x] `stub.lua`: document that `muwm.opt.workspace.names` can be read back (read-only)
- [ ] Rename `Config::Workspace`: it shares a name with the global `Workspace`
- [ ] `Workspace::arrange` has `default: return;`, which hides a missing `case` when a layout is added
- [x] `linux-drm-syncobj` (explicit sync, needed on NVIDIA)
- [ ] `content-type` and `tearing-control` (games, video)
- [ ] `security-context` (Flatpak sandboxing)
- [ ] `transient-seat` (remote desktop)
- [ ] `drm-lease` (VR headsets)
- [ ] systemd session setup (like `niri-session`), so portals start and stop with the session
- [ ] `muwm-session` script: refuse a second session, import the environment, run MuWM as a service, unset the environment on exit
- [ ] Lid switch events: handle `WLR_INPUT_DEVICE_SWITCH` in `on_new_input_device` and listen to `wlr_switch.events.toggle` (`WLR_SWITCH_TYPE_LID`, `ON` = closed). Decide between handling it in C++ or exposing it to `init.lua` as an event. kanshi does not react to the lid
- [ ] Per device configuration
- [ ] On error command execution from lua config option
- [ ] Add Overview Mode
- [ ] Add hotarea
- [ ] Safe config reloading
- [ ] IPC client (`muwmctl`, see the IPC section)

## IPC

Newline-delimited JSON over a Unix socket (`$MUWM_SOCKET`). Commands are
`noun verb`: plural nouns read state, singular nouns act.

### Queries

- [ ] `muwmctl activeworkspace`
- [ ] `muwmctl layers`
- [ ] `muwmctl devices`
- [ ] `muwmctl binds`

### Actions

- [x] `muwmctl window swap-master`
- [x] `muwmctl window to-workspace <n>`
- [x] `muwmctl workspace show <n>`
- [x] `muwmctl output focus <left|right|up|down|next|prev>`
- [x] `muwmctl layout set <master-stack|monocle|floating>`
- [ ] `muwmctl layout <next|prev>`
- [ ] `muwmctl spawn <command...>`
- [ ] `muwmctl reload`
- [ ] `muwmctl quit`

### Later

- [ ] `muwmctl config get <option>` and `config set <option> <value>`
- [ ] `muwmctl eval <lua>`
- [ ] `muwmctl events` (stream events, e.g. for bars)
- [ ] `-j` / `--json` flag for queries

## Bugs

- [x] `current_output()` is based on the cursor position, so focusing a window on another output without moving the cursor leaves it pointing at the old output (breaks multi-monitor focus when `cursor_warp_on_output_switch` is off)
- [ ] `Output::find_adjacent` is untested with vertical and L-shaped monitor layouts
- [x] Menu appears below border tree
- [x] Mouse correct edge resize
- [x] A window that asks to start maximized or fullscreen is reset by the loop at the end of `Toplevel::on_map`, which includes the new window
- [x] Moving a window to another output leaves an empty on-demand workspace behind: `destroy_if_empty` searches the destination output in `Output::move_to_workspace`
- [x] Reload does not reapply keyboard settings to existing keyboards
- [x] `set_layout` expects `master-stack` but `default_layout` expects `master_stack`
- [ ] Black screen after undocking with the lid closed and opening it (kanshi: dock profile disables the laptop panel, fallback profile enables it). Cause unknown: reproduce with `WLR_DEBUG=1` and kanshi's output visible, then check `on_output_manager_apply`, `Output::on_commit` and `Output::on_destroy` (last enabled output gone)
- [ ] `Cursor::end_grab` dereferenced a null `m_grabbed` when no grab was active, so every VT switch away crashed MuWM (fixed with an early return, not yet tested on a TTY: Ctrl+Alt+F2 and back)
- [ ] Cycling layouts includes `Manual`, which is not implemented
- [ ] Maximized windows keep their old size when the usable area changes (e.g. a bar starts or closes), and maximized or fullscreen windows may after a resolution change: `Workspace::arrange` only places tiled windows

## Optimizations

Profile first (`perf record -g -p $(pidof muwm)`, `WAYLAND_DEBUG=1` on a
client). These come from reading the code and have not been measured. Change one
thing at a time and measure again.

- [x] `toplevel_for`: store the `Toplevel *` in `wlr_surface->data` instead of searching every window
- [x] `Cursor::process_motion`: call `focus()` only when the surface under the pointer changes (also stops mouse movement taking focus back from a keyboard-focused window)
- [x] `Cursor::process_motion`: compare windows, not surfaces, so moving between subsurfaces (or onto a popup) of the same window doesn't take focus back
- [x] `Toplevel::update_border`: don't recount tiled windows and walk parents on every commit
- [x] `Workspace::arrange_master_stack`: count tiled windows once, not through `hides_border()` for each window
- [x] `Output::arrange_layers`: re-tile workspaces only if the usable area changed
- [x] `Cursor::update_grab`: skip `set_size` when the size is unchanged
- [x] `Keyboard`: compile the keymap once and share it between keyboards
- [ ] `Cursor::surface_at`: keep the drag icon outside the searched tree instead of disabling it on every hit test

## Code quality

- [x] Build with `-Wall -Wextra`
- [x] Parse `default_layout` and `focus_on_activation` into enums, so typos are reported
- [x] `Lua.cpp`: share field parsing between property setters and table setters
- [x] Add a helper for the repeated create, check and log blocks in `MuWM::init`
- [ ] Merge duplicated code: the two `find_adjacent` scoring functions, the tiled window size block in `Toplevel.cpp`, and `toplevel_in_focus` / `old_toplevel`
- [ ] `CommandManager` commands are registered but never run: remove it, or keep it for the IPC client
- [ ] Check whether `update_opacity` overwrites opacity set through `alpha-modifier` (unverified)
- [ ] Check that huge gaps or very many windows can't produce negative window sizes (unverified)
