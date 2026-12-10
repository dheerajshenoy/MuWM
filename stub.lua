---@meta
muwm = muwm or {}

--- ####################################### event handling #########################################

---Registers an event listener for the compositor
---@param event string The name of the event to listen to
---@param callback fun() The function to call when the event is triggered
muwm.on = function(event, callback) end

--- Unregisters an event listener for the compositor
---@param event string The name of the event to stop listening to
---@param callback fun() The function to remove from the event listeners
muwm.off = function(event, callback) end

--- Registers a one-time event listener for the compositor
---@param event string The name of the event to listen to
---@param callback fun() The function to call when the event is triggered
muwm.once = function(event, callback) end

-- ####################################### muwm.win ##############################################

---Currently focused window operations
muwm.win = {}

---Kills the currently focused window
muwm.win.kill = function() end

--- Focuses the window in the given direction
---@param direction "left" | "right" | "up" | "down"
muwm.win.focus = function(direction) end

--- Toggle the fullscreen state of the currently focused window
muwm.win.toggle_fullscreen = function() end

--- Toggle the floating state of the currently focused window
muwm.win.toggle_floating = function() end

--- Toggle the maximize state of the currently focused window
muwm.win.toggle_maximize = function() end

--- Toggle the minimize state of the currently focused window
muwm.win.toggle_minimize = function() end


--- ###################################### muwm.keymap ##############################################

---@class Keymap
muwm.keymap = muwm.keymap or {}

--- Sets a keymap for the compositor
---@param key string The key to bind
---@param action fun() Lua function called when the key is pressed
muwm.keymap.set = function(key, action) end

--- ##################################### muwm.opt #################################################

---@class Options
---Sets the options for the compositor
---@field border BorderOptions The border options for the compositor
---@field gaps GapsOptions The gaps options for the compositor
muwm.opt = {}

---@class BorderOptions
---Sets the border options for a window
---@field focused_color string? The color of the border when the window is focused
---@field unfocused_color string? The color of the border when the window is unfocused
---@field smart boolean? Whether to use smart borders (only show borders when there are multiple windows)
---@field width number? The width of the border in pixels
muwm.opt.border = {}

---@class GapsOptions
---Sets the gaps options for the compositor
---@field inner number? The size of the inner gaps between windows in pixels
---@field outer number? The size of the outer gaps between windows and the screen edge in pixels
---@field smart boolean? Whether to use smart gaps (only show gaps when there are multiple windows)
muwm.opt.gaps = {}

--- Sets the default layout for the compositor
---@param layout string The name of the layout to set as default
muwm.opt.default_layout = function(layout) end

-- ####################################### misc ##############################################

---Quits the compositor
muwm.quit = function() end

---Reloads the compositor
muwm.reload = function() end

---Runs a command through the shell, e.g. "kitty -e htop"
---@param command string
muwm.spawn = function(command) end

---Runs a built-in command by name, e.g. "focus-next" or "workspace 2"
---@param command string
muwm.cmd = function(command) end
