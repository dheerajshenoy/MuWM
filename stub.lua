---@meta
muwm = muwm or {}

---Quits the compositor
muwm.quit = function() end

---Reloads the compositor
muwm.reload = function() end

--- Spawns a command
muwm.spawn = function(command, args) end

---@class Keymap
muwm.keymap = muwm.keymap or {}

--- Sets a keymap for the compositor
---@param key string The key to bind
---@param command string The command to execute when the key is pressed
muwm.keymap.set = function(key, command) end
