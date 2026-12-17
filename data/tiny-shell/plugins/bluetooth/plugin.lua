-- Bluetooth in the panel: an icon that shows whether the controller is on, and
-- a window with the paired devices, their batteries, and a click to connect or
-- disconnect one. It runs `bluetoothctl` of BlueZ (Linux); on a system that
-- has no BlueZ, no controller or no service the icon is grey and the window
-- says why. Nothing is linked: the plugin only runs a program, so the shell
-- does not need a library for it.
--
-- bluez.lua talks to the program, view.lua makes the icon and the window.

local bluez = require("bluez")
local view = require("view")

local LOOK_EVERY = 5      -- seconds between the looks while the window is open
local STALE = 120         -- seconds after which a look that did not end is forgotten
                          -- (a look asks for every device one after another)
local RETRY_EVERY = 4     -- without a controller only every 4th check is made
                          -- (after the second miss in a row)

local show_count = tiny.setting("count")

local widget
local state                 -- nil without a controller
local reading_since         -- when a look began, nil when none runs
local generation = 0        -- the number of the look that began last
local window_timer
local misses = 0            -- checks in a row that found no controller
local ui = {on = {}, busy = false}
local installed = tiny.which("bluetoothctl") ~= nil

local function render_panel()
    local panel = view.panel(state, {count = show_count})
    if not widget then
        widget = tiny.panel.button{
            text = panel.text, sample = show_count and "99" or "",
            icon = panel.icon or "", icon_under = panel.under,
            on_click = function() ui.open() end,
        }
        return
    end
    widget:set_visible(true)
    widget:set_icon(panel.icon, panel.under)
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
    if not installed then
        return -- the reason is already told, there is nothing to ask
    end
    if reading_since and os.time() - reading_since < STALE then
        return
    end
    reading_since = os.time()
    generation = generation + 1
    local mine = generation
    bluez.read(function(result, reason)
        if mine ~= generation then
            return -- a look that was forgotten ended late: a newer one is on
        end
        reading_since = nil
        if result or misses >= 1 or not state then
            state, ui.reason = result, reason
        end -- else: one miss may be a slow answer, the last state stays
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
    -- the look of the answer to the change must not be left out because
    -- another one is running: that one began before the change
    local function fresh()
        reading_since = nil
        look()
    end
    fresh()
    tiny.after(1500, fresh) -- the controller needs a moment to change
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

if installed then
    look()
else
    ui.reason = "bluetoothctl (BlueZ) is not installed"
    tiny.log(ui.reason)
    render_panel()
    return
end
local ticks = 0
tiny.every(tiny.setting("interval") * 1000, function()
    ticks = ticks + 1
    if not ui.busy and (misses <= 1 or ticks % RETRY_EVERY == 0) then
        look()
    end
end)
