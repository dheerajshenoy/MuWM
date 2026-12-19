---@meta
muwm = muwm or {}

--- ####################################### muwm.output #########################################

---Operations on currently focused output
muwm.output = {}

---Focuses the output in the given direction
---@param direction "left" | "right" | "up" | "down"
muwm.output.focus = function(direction) end

---Focus the next output
muwm.output.focus_next = function() end

---Focus the previous output
muwm.output.focus_prev = function() end

--- ####################################### event handling #########################################

---Registers an event listener for the compositor
---@param event string The name of the event to listen to
---@param callback fun() The function to call when the event is triggered
muwm.on = function(event, callback) end

---Unregisters an event listener for the compositor
---@param event string The name of the event to stop listening to
---@param callback fun() The function to remove from the event listeners
muwm.off = function(event, callback) end

---Registers a one-time event listener for the compositor
---@param event string The name of the event to listen to
---@param callback fun() The function to call when the event is triggered
muwm.once = function(event, callback) end

-- ####################################### muwm.win ##############################################

---Operations on currently focused window
muwm.win = {}

---Kills the currently focused window
muwm.win.kill = function() end

---Focuses the window in the given direction
---@param direction "left" | "right" | "up" | "down"
muwm.win.focus = function(direction) end

---Toggle the fullscreen state of the currently focused window
muwm.win.toggle_fullscreen = function() end

---Toggle the fake fullscreen state of the currently focused window
muwm.win.toggle_fake_fullscreen = function() end

---Toggle the floating state of the currently focused window
muwm.win.toggle_floating = function() end

---Toggle the maximize state of the currently focused window
muwm.win.toggle_maximize = function() end

---Toggle the sticky state of the currently focused window
muwm.win.toggle_sticky = function() end

---Toggle the minimize state of the currently focused window
muwm.win.toggle_minimize = function() end

---Focus the next window on the current workspace
muwm.win.focus_next = function() end

---Focus the previous window on the current workspace
muwm.win.focus_prev = function() end

---Move the focused window to a workspace
---@param n integer The workspace number, starting at 1
muwm.win.move_to_workspace = function(n) end

---Swap the focused window with the master window
muwm.win.swap_master = function() end

---Move the focused window in the given direction
muwm.win.move = function(direction) end

-- ####################################### muwm.workspace ##########################################

---Workspace operations
muwm.workspace = {}

---Show a workspace on the current output
---@param n integer The workspace number, starting at 1
muwm.workspace.show = function(n) end

-- ####################################### muwm.layout ##########################################

---Layout operations
muwm.layout = {}

---Sets the layout for the current workspace
muwm.layout.set = function(name) end

---Next layout in the list of available layouts
muwm.layout.next = function() end

---Previous layout in the list of available layouts
muwm.layout.prev = function() end

--- ###################################### muwm.keymap ##############################################

---@class Keymap
muwm.keymap = muwm.keymap or {}

---Sets a keymap for the compositor
---@param key string The key to bind
---@param action fun() Lua function called when the key is pressed
muwm.keymap.set = function(key, action) end

--- ##################################### muwm.opt #################################################

---@class Options
---Sets the options for the compositor
---@field cursor CursorOptions? The cursor options for the compositor
---@field border BorderOptions? The border options for the compositor
---@field titlebar TitlebarOptions? The titlebar options for the compositor
---@field gaps GapsOptions? The gaps options for the compositor
---@field keyboard KeyboardOptions? The keyboard options for the compositor
---@field mouse MouseOptions? The mouse options for the compositor
---@field touchpad TouchpadOptions? The touchpad options for the compositor
---@field default_layout string? The default layout for the compositor
---@field layout LayoutOptions? Per-layout options
---@field focus_follows_mouse boolean? Whether the focused window follows the mouse pointer
---@field client_side_decorations boolean? Whether to use client-side decorations for windows that support it
---@field outputs table<string, OutputOptions>? Per-output options, keyed by output name (e.g. "eDP-1", "HDMI-A-1")
---@field workspace WorkspaceOptions? Workspace options
muwm.opt = {}

---A color: "#rrggbb", "#rrggbbaa", or {r, g, b, a?} with components in [0, 1].
---Reading a color back always gives the table form.
---@alias Color string | number[]

---@class BorderOptions
---Sets the border options for a window
---@field focused_color Color? The color of the border when the window is focused
---@field unfocused_color Color? The color of the border when the window is unfocused
---@field sticky_focused_color Color? The color of the border when a sticky window is focused
---@field sticky_unfocused_color Color? The color of the border when a sticky window is unfocused
---@field smart boolean? Whether to use smart borders (only show borders when there are multiple windows)
---@field width number? The width of the border in pixels
muwm.opt.border = {}

---@class TitlebarOptions
---Sets the titlebar options (drawn by the compositor above each window)
---@field enabled boolean? Whether to draw titlebars
---@field height number? The height of the titlebar in pixels
---@field font_size number? The font size of the title
---@field font_family string? The font family of the title, e.g. "sans-serif"
---@field smart boolean? Whether to hide the titlebar where the border is hidden (e.g. a single window with smart borders)
---@field floating_only boolean? Whether to only show titlebars only on floating windows
muwm.opt.titlebar = {}

---@class GapsOptions
---Sets the gaps options for the compositor
---@field inner number? The size of the inner gaps between windows in pixels
---@field outer number? The size of the outer gaps between windows and the screen edge in pixels
---@field smart boolean? Whether to use smart gaps (only show gaps when there are multiple windows)
muwm.opt.gaps = {}

---@class KeyboardOptions
---Sets the keyboard options for the compositor
---@field repeat_rate number? Key repeat rate in keys per second
---@field repeat_delay number? Delay before key repeat starts, in milliseconds
---@field layout string? XKB layout, e.g. "us"
---@field model string? XKB model
---@field variant string? XKB variant
---@field options string? XKB options, e.g. "ctrl:nocaps"
---@field options_file string? Path to a file with XKB options
muwm.opt.keyboard = {}

---@class CursorOptions
---Sets the cursor options for the compositor
---@field theme string? The cursor theme name
---@field size number? The cursor size in pixels
muwm.opt.cursor = {}

---@class MouseOptions
---Sets the mouse options for the compositor
---@field size number? The cursor size in pixels
---@field accel_profile "flat" | "adaptive" | "custom"? The pointer acceleration profile. Touchpads have their own, see TouchpadOptions
---@field sensitivity number? Pointer speed in [-1, 1], 0 being the device default
---@field left_handed boolean? Swap the left and right buttons (also applies to touchpads)
---@field natural_scroll boolean? Invert the scroll direction
---@field scroll_factor number? Multiplier applied to scroll distance
---@field rotation number? Rotation of the pointer motion, in degrees
muwm.opt.mouse = {}

---@class TouchpadOptions
---Sets the touchpad options for the compositor
---@field accel_profile "flat" | "adaptive" | "custom"? The pointer acceleration profile. Empty uses the libinput default, it does not follow MouseOptions
---@field tap_to_click boolean? Tap to click
---@field drag boolean? Tap and drag
---@field drag_lock boolean? Keep dragging after lifting the finger briefly
---@field natural_scroll boolean? Invert the scroll direction
---@field scroll_factor number? Multiplier applied to scroll distance
---@field sensitivity number? Pointer speed in [-1, 1], 0 being the device default
---@field tap_button_map "lrm" | "lmr"? Buttons for 1, 2 and 3 finger taps: left-right-middle or left-middle-right
---@field drag_3fg 0 | 1 | 2? Three/four finger drag: 0 off, 1 three fingers, 2 four fingers
---@field disable_while_typing boolean? Disable the touchpad while typing
---@field middle_emulation boolean? Enable middle button emulation
muwm.opt.touchpad = {}

---The default layout for the compositor: "master_stack", "monocle" or "floating"
---@type string
muwm.opt.default_layout = "master_stack"

---Whether the focused window follows the mouse pointer
---@type boolean
muwm.opt.focus_follows_mouse = true

---Whether to use client-side decorations (CSD) for windows that support it. If false, the compositor will draw its own borders and titlebars.
---@type boolean
muwm.opt.client_side_decorations = false

---@class OutputOptions
---Options for a single output
---@field scale number? The scale factor for the output
---@field transform "normal" | "90" | "180" | "270" | "-1" | "-90" | "-180" | "-270"? Rotation of the output
---@field mode { width: number, height: number, refresh: number }? Resolution in pixels and refresh rate in Hz, e.g. { width = 2560, height = 1440, refresh = 144 }
---@field enabled boolean? Whether the output is enabled
---@field x number? The x position in layout coordinates (after scaling: a 2560 wide output at scale 2 is 1280 wide)
---@field y number? The y position in layout coordinates (after scaling)
---@field adaptive_sync boolean? Whether to enable adaptive sync (VRR) on the output

---Per-output options, keyed by output name (e.g. "eDP-1", "HDMI-A-1").
---Assign the whole table: reading it returns a copy, so
---`muwm.opt.outputs["eDP-1"] = {...}` on its own has no effect.
---@type table<string, OutputOptions>
muwm.opt.outputs = {}

---Workspace options
---@class WorkspaceOptions
---@field on_demand boolean? Whether to create workspaces on demand (default false)
---@field names string[]? A list of workspace names, e.g. { "1", "2", "3", "4" }.
---Reading it returns a copy, and assigning it directly is an error: to change
---it, assign the table, muwm.opt.workspace = { names = { ... } }.
muwm.opt.workspace = {}

---Layout options
---@class LayoutOptions
---@field master_stack MasterStackLayoutOptions? Options for the master-stack layout
---@field monocle MonocleLayoutOptions? Options for the monocle layout
muwm.opt.layout = {}

---@class MasterStackLayoutOptions
---Options for the master-stack layout
---@field master_ratio number? The ratio of the master area to the stack area, in [0, 1]. Default is 0.6.
---@field master_count integer? The number of windows in the master area. Default is 1.
muwm.opt.layout.master_stack = {}

---@class MonocleLayoutOptions
---Options for the monocle layout
muwm.opt.layout.monocle = {}


---@class BlurOptions
---Options for window background blur (requires SceneFX)
---@field enabled boolean? Whether to blur the background behind windows. Default is true.
---@field radius number? The blur radius. Default is 10.
muwm.opt.blur = {}

---@class ShadowOptions
---Options for window shadows
---@field enabled boolean? Whether to enable shadows for windows. Default is true.
---@field color Color? The color of the shadow, in "#rrggbb" or {r, g, b, a} format. Default is {0, 0, 0, 0.5}.
---@field blur_radius integer? The blur radius of the shadow, in pixels. Default is 10.
---@field offset_x integer? The horizontal offset of the shadow, in pixels. Default is 0.
---@field offset_y integer? The vertical offset of the shadow, in pixels. Default is 0.
muwm.opt.shadow = {}

---@class OpacityOptions
---Options for window opacity
---@field enabled boolean? Whether to enable window opacity. Default is true.
---@field focused number? The opacity of the focused window, in [0, 1].
---@field unfocused number? The opacity of unfocused windows, in [0, 1].
muwm.opt.opacity = {}

---@class IPCOptions
---Options for the IPC server
---@field enabled boolean? Whether to enable the IPC server. Default is true.
---@field socket_path string? The path to the IPC socket. Default is "$XDG_RUNTIME_DIR/muwm-<socket>.sock".
muwm.opt.ipc = {}

-- ####################################### misc ##############################################

---Quits the compositor
muwm.quit = function() end

---Reloads the compositor
muwm.reload = function() end

---Runs a command through the shell, e.g. "kitty -e htop"
---@param command string
muwm.spawn = function(command) end
