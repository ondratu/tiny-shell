-- Bluetooth in the panel: an icon that shows whether the controller is on, and
-- a window with the paired devices, their batteries, and a click to connect or
-- disconnect one. While the window is open the controller looks for new
-- devices, and a click on one pairs it (when it needs no PIN). It talks to
-- BlueZ (Linux) on the system bus and hears what changes (bluez_dbus.lua); a
-- computer that has no bus runs `bluetoothctl` instead (bluez.lua) and looks
-- every few seconds. When there is no BlueZ, no controller or no service the
-- icon is grey and the window says why.
--
-- view.lua makes the icon and the window.

local bluez = require("bluez")
local bluez_dbus = require("bluez_dbus")
local view = require("view")

local LOOK_EVERY = 5      -- seconds between the looks while the window is open
local STALE = 120         -- seconds after which a look that did not end is forgotten
                          -- (a look asks for every device one after another)
local RETRY_EVERY = 4     -- without a controller only every 4th check is made
                          -- (after the second miss in a row)
local SAFETY = 60         -- seconds between the looks while the changes are heard
                          -- (a bus that is lost is found out by a look)
local SEARCH_FOR = 60     -- seconds that the controller looks for new devices
local SETTLE = 200        -- milliseconds that a burst of changes is waited out
local BUS_RETRY = 600     -- seconds until the system bus is asked for again when there was none

local show_count = tiny.setting("count")

local widget
local state                 -- nil without a controller
local reading_since         -- when a look began, nil when none runs
local generation = 0        -- the number of the look that began last
local window_timer
local misses = 0            -- checks in a row that found no controller
local ui = {on = {}, busy = false}
local installed = tiny.which("bluetoothctl") ~= nil

-- The ways to BlueZ: the system bus, or the program
local cli = {read = bluez.read, power = bluez.power, connect = bluez.connect, disconnect = bluez.disconnect}
local backend              -- the one in use now; nil when there is none
local bus, remote, watching -- the system bus, the way over it, the ear on it
local last_look = 0        -- when the last look began (os.time)
local again = false        -- something changed while a look was running
local settling             -- the timer that waits out a burst of changes
local search_window = false -- this opening of the window may look for devices
local searching = false    -- the controller was told to look
local search_until = 0
local bus_retry_at = 0     -- before this time (os.time) a new bus is not asked for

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

local function drop_bus()
    if watching then
        watching:cancel()
    end
    bus, remote, watching, searching = nil, nil, nil, false
end

local look

-- Changes come in bursts (a connection changes several things): one look
local function changed()
    if reading_since then
        again = true
    elseif not settling then
        settling = tiny.after(SETTLE, function()
            settling = nil
            look()
        end)
    end
end

-- The way to BlueZ now, nil when there is none (and the reason in ui.reason)
local function choose()
    if not remote and os.time() >= bus_retry_at then
        bus = tiny.dbus.system()
        if bus then
            remote = bluez_dbus.new(bus)
        else -- a computer that has none is not asked at every look
            bus_retry_at = os.time() + BUS_RETRY
        end
    end
    if remote then
        if not watching then
            local ok, handle = pcall(remote.watch, changed)
            if not ok then -- the bus was lost since it was given
                drop_bus()
            else
                watching = handle
            end
        end
        if remote then
            return remote
        end
    end
    if installed then
        return cli
    end
    if not ui.reason then
        tiny.log("bluetoothctl (BlueZ) is not installed")
    end
    ui.reason = "bluetoothctl (BlueZ) is not installed"
    return nil
end

-- The controller looks for devices while the window is open, for a while
local function stop_search()
    if searching and remote then
        remote.discover(false, function() end)
    end
    searching = false
end

local function start_search()
    if searching or not search_window or not remote or not state or not state.powered then
        return
    end
    searching, search_until = true, os.time() + SEARCH_FOR
    remote.discover(true, function(problem)
        if problem then
            searching = false
            tiny.log(problem)
        end
    end)
end

function look()
    backend = choose()
    if not backend then
        state = nil
        render_panel()
        refresh_window()
        return
    end
    if reading_since and os.time() - reading_since < STALE then
        return
    end
    reading_since = os.time()
    last_look = reading_since
    generation = generation + 1
    local mine = generation
    backend.read(function(result, reason, lost)
        if mine ~= generation then
            return -- a look that was forgotten ended late: a newer one is on
        end
        reading_since = nil
        if lost then
            drop_bus()
        end
        if result or misses >= 1 or not state then
            state, ui.reason = result, reason
        end -- else: one miss may be a slow answer, the last state stays
        misses = result and 0 or misses + 1
        render_panel()
        refresh_window()
        start_search()
        if again then
            again = false
            changed()
        end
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
            search_window = false
            stop_search()
            return
        end
        if searching and os.time() >= search_until then
            search_window = false
            stop_search()
            look() -- the window says that the search is over
        end
        -- what is heard needs no look; the look is for the program, and for
        -- a bus that is lost without a word
        if not ui.busy and not watching then
            look()
        end
    end)
end

function ui.open()
    ui.message = nil
    search_window = true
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
        if not on then
            search_window = false
            stop_search()
        end
        (backend or cli).power(on, done)
    end)
end

function ui.on.toggle(device)
    if device.connected then
        start("Disconnecting " .. view.shorten(device.name, view.NAME_LIMIT) .. "…", function(done)
            (backend or cli).disconnect(device.address, done)
        end)
    else
        start("Connecting to " .. view.shorten(device.name, view.NAME_LIMIT) .. "…", function(done)
            (backend or cli).connect(device.address, done)
        end)
    end
end

-- Only over the bus: the program does not look for devices
function ui.on.pair(device)
    if not remote then
        return
    end
    start("Pairing with " .. view.shorten(device.name, view.NAME_LIMIT) .. "…", function(done)
        -- looking around slows the pairing down, and it is not needed now
        search_window = false
        stop_search()
        remote.pair(device.address, done)
    end)
end

look()
local ticks = 0
tiny.every(tiny.setting("interval") * 1000, function()
    ticks = ticks + 1
    if ui.busy then
        return
    end
    -- a bus that is heard is looked at now and then, for it may be gone
    if watching and os.time() - last_look < SAFETY then
        return
    end
    if misses <= 1 or ticks % RETRY_EVERY == 0 then
        look()
    end
end)
