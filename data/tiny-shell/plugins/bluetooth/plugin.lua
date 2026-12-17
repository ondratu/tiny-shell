-- Bluetooth in the panel: an icon that shows whether the controller is on, and
-- a window with the paired devices, their batteries, and a click to connect or
-- disconnect one. It runs `bluetoothctl` of BlueZ (Linux); on a system that
-- has no BlueZ the plugin shows nothing. Nothing is linked: the plugin only
-- runs a program, so the shell does not need a library for it.
--
-- bluez.lua talks to the program, view.lua makes the icon and the window.

if not tiny.which("bluetoothctl") then
    tiny.log("bluetoothctl (BlueZ) is not installed: no Bluetooth to show")
    return
end

local bluez = require("bluez")
local view = require("view")

local LOOK_EVERY = 5      -- seconds between the looks while the window is open
local STALE = 120         -- seconds after which a look that did not end is forgotten
                          -- (a look asks for every device one after another)
local RETRY_EVERY = 4     -- without a controller only every 4th check is made

local show_count = tiny.setting("count")

local widget
local state                 -- nil without a controller
local reading_since         -- when a look began, nil when none runs
local generation = 0        -- the number of the look that began last
local window_timer
local misses = 0            -- checks in a row that found no controller
local ui = {on = {}, busy = false}

local function render_panel()
    local panel = view.panel(state, {count = show_count})
    if not panel.visible then
        if widget then
            widget:close_popup()
            widget:set_visible(false)
        end
        return
    end
    if not widget then
        widget = tiny.panel.button{
            text = panel.text, sample = show_count and "99" or "",
            icon = panel.icon, on_click = function() ui.open() end,
        }
        return
    end
    widget:set_visible(true)
    widget:set_icon(panel.icon)
    widget:set_text(panel.text)
end

local function show_window()
    if widget then
        widget:popup(view.popup(state, ui, tiny.has_icon))
    end
end

-- A late answer changes the window only when it is still open
local function refresh_window()
    if widget and widget:popup_open() then
        show_window()
    end
end

local function look()
    if reading_since and os.time() - reading_since < STALE then
        return
    end
    reading_since = os.time()
    generation = generation + 1
    local mine = generation
    bluez.read(function(result)
        if mine ~= generation then
            return -- a look that was forgotten ended late: a newer one is on
        end
        reading_since = nil
        state = result
        misses = result and 0 or misses + 1
        render_panel()
        refresh_window()
    end)
end

-- While the window is open the look is often
local function keep_looking()
    if window_timer then
        return
    end
    window_timer = tiny.every(LOOK_EVERY * 1000, function()
        if not (widget and widget:popup_open()) then
            window_timer:cancel()
            window_timer = nil
            return
        end
        if not ui.busy then
            look()
        end
    end)
end

function ui.open()
    ui.message = nil
    show_window()
    keep_looking()
    look()
end

-- What was done is told in the window only when it did not work
local function after_change(problem)
    ui.busy = false
    ui.message = problem
    look()
    tiny.after(1500, look) -- the controller needs a moment to change
    refresh_window()
end

local function start(message, fn)
    if ui.busy then
        return
    end
    ui.busy, ui.message = true, message
    show_window()
    fn(after_change)
end

function ui.on.power(on)
    start(on and "Turning on…" or "Turning off…", function(done)
        bluez.power(on, done)
    end)
end

function ui.on.toggle(device)
    if device.connected then
        start("Disconnecting " .. view.shorten(device.name, view.NAME_LIMIT) .. "…", function(done)
            bluez.disconnect(device.address, done)
        end)
    else
        start("Connecting to " .. view.shorten(device.name, view.NAME_LIMIT) .. "…", function(done)
            bluez.connect(device.address, done)
        end)
    end
end

look()
local ticks = 0
tiny.every(tiny.setting("interval") * 1000, function()
    ticks = ticks + 1
    if not ui.busy and (misses == 0 or ticks % RETRY_EVERY == 0) then
        look()
    end
end)
