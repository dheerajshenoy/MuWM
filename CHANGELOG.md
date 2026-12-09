# Changelog

Newest first.

## Unreleased

### Added
- `wlr-layer-shell` support: panels, launchers, notifications and wallpapers.
  Layer trees sit around the workspaces on each output, and exclusive zones
  shrink the area used by the layouts.
- Layer surface popups, parented into the layer's scene tree.
- Keyboard focus for layer surfaces. Exclusive surfaces (launchers, lockers)
  take the keyboard while mapped and hand it back on unmap or destroy;
  on-demand surfaces are focused by clicking them.
- Layer changes (`set_layer`) move the surface to the new layer, and clicking a
  popup focuses its parent window or layer surface.
- `ext-session-lock` support: a black cover on every output (including ones
  plugged in while locked), lock surfaces above all layers, and input gated
  while locked. The screen stays locked if the lock client dies.
- Install rule, and a new terminal keybinding.
- Window borders and the master-stack layout.
- Monocle layout and floating windows.
- Moving dialogs together with their parent window.
- Moving windows between workspaces.
- Clean shutdown on `SIGINT` / `SIGTERM`.
- `xdg-decoration` support.
- Placing and stacking dialogs relative to their parent.
- Maximize and fullscreen support.
- Interactive move and resize.
