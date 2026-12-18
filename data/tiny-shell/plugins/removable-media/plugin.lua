-- USB disks and memory cards in the panel. UDisks2 on the system bus knows the
-- drives, tells when one is plugged in or taken out, and does the work
-- (udisks.lua). The icon is in the panel only while there is something to
-- show. A click opens a window with the drives and their volumes: a click on a
-- volume mounts it and opens its folder in the file manager (`xdg-open` knows
-- which one is the default for folders), and "Safely remove" unmounts what is
-- mounted and switches the drive off. A computer without D-Bus or without
-- UDisks shows nothing: there is no other way to mount that does not need
-- the rights of root.
--
-- view.lua makes the icon and the window.

local udisks = require("udisks")
local view = require("view")

local SETTLE = 200      -- milliseconds that a burst of changes is waited out
local SAFETY = 60       -- seconds between the looks (a bus that is lost, a service
                        -- that was stopped, are found out by a look)
local RETRY = 600       -- seconds until the service is asked again when it is not there
local STALE = 120       -- seconds after which a look that did not end is forgotten
local NAME_LIMIT = 40

local open_after = tiny.setting("open")

local widget
local state                  -- nil when there is no answer
local bus, remote, watching  -- the system bus, the way over it, the ear on it
local reading_since          -- when a look began, nil when none runs
local generation = 0
local again = false          -- something changed while a look was running
local settling               -- the timer that waits out a burst of changes
local retry_at = 0           -- before this time (os.time) the service is not asked
local told                   -- the last reason that was written to the log
local ui = {on = {}, busy = false}

local function show_window()
    if widget then
        widget:popup(view.popup(state, ui))
    end
end

-- A late answer changes the window only when it is still open
local function refresh_window()
    if widget and widget:popup_open() then
        show_window()
    end
end

-- The icon is there while something is plugged in
local function render_panel()
    if view.present(state) then
        if not widget then
            widget = tiny.panel.button{icon = view.ICON, on_click = function() ui.open() end}
        end
    elseif widget then
        widget:close_popup()
        widget:destroy()
        widget = nil
    end
end

local function drop_bus()
    if watching then
        watching:cancel()
    end
    bus, remote, watching = nil, nil, nil
end

local look

-- Changes come in bursts (a mount changes several things): one look
local function changed()
    retry_at = 0
    if reading_since then
        again = true
    elseif not settling then
        settling = tiny.after(SETTLE, function()
            settling = nil
            look()
        end)
    end
end

-- The way to UDisks now, nil when there is none
local function choose()
    if not remote then
        local reason
        bus, reason = tiny.dbus.system()
        if not bus then
            tiny.log("no D-Bus: " .. tostring(reason))
            retry_at = os.time() + RETRY
            return nil
        end
        remote = udisks.new(bus)
    end
    if not watching then
        local ok, handle = pcall(remote.watch, changed)
        if not ok then -- the bus was lost since it was given
            drop_bus()
            return nil
        end
        watching = handle
    end
    return remote
end

function look()
    if os.time() < retry_at then -- the service was not there: it is asked now and then
        return
    end
    if not choose() then
        state = nil
        render_panel()
        return
    end
    if reading_since and os.time() - reading_since < STALE then
        return
    end
    reading_since = os.time()
    generation = generation + 1
    local mine = generation
    remote.read(function(result, reason, lost, absent)
        if mine ~= generation then
            return -- a look that was forgotten ended late: a newer one is on
        end
        reading_since = nil
        if lost then
            drop_bus()
        end
        if result then
            state, ui.reason, told = result, nil, nil
        else
            ui.reason = reason
            if reason ~= told then -- once, not at every look
                tiny.log(reason)
                told = reason
            end
            -- A look that failed because the service was slow or busy is no
            -- reason to take the icon away: the last state stays and the next
            -- look tries again. With no bus or no service there is nothing to show.
            if lost or absent then
                state = nil
            end
            -- a service that is not there is asked again when it comes (the ear
            -- is on), the other failures at the next look
            retry_at = absent and os.time() + RETRY or 0
        end
        render_panel()
        refresh_window()
        if again then
            again = false
            changed()
        end
    end)
end

function ui.open()
    ui.message = nil
    show_window()
    look()
end

-- What was done is told in the window only when it did not work
local function after_change(problem)
    ui.busy = false
    ui.message = problem
    reading_since = nil -- the look that runs began before the change
    look()
    refresh_window()
end

local function start(message, fn)
    if ui.busy then
        return
    end
    if not remote then
        ui.message = "The disk service is not available"
        return show_window()
    end
    ui.busy, ui.message = true, message
    show_window()
    fn(after_change)
end

-- The folder is opened by the program that the system chooses for folders
local function open_folder(path)
    if not tiny.which("xdg-open") then
        ui.message = "xdg-open is not installed"
        return false
    end
    local ok, why = tiny.launch({"xdg-open", path})
    if not ok then
        ui.message = "Could not open the folder: " .. tostring(why)
        return false
    end
    if widget then
        widget:close_popup()
    end
    return true
end

function ui.on.volume(volume)
    if ui.busy then
        return
    end
    if volume.mount then
        if not open_folder(volume.mount) then
            show_window()
        end
        return
    end
    start("Mounting " .. view.shorten(volume.name, NAME_LIMIT) .. "…", function(done)
        remote.mount(volume.path, function(problem, where)
            if problem or not where or not open_after then
                return done(problem)
            end
            done(nil)
            if not open_folder(where) then
                refresh_window()
            end
        end)
    end)
end

function ui.on.remove(drive)
    start("Removing " .. view.shorten(drive.name, NAME_LIMIT) .. "…", function(done)
        remote.remove(drive, function(problem)
            done(problem)
            if not problem then
                tiny.osd{icon = "media-eject",
                         text = view.shorten(drive.name, NAME_LIMIT) .. " can be removed", time = 2500}
            end
        end)
    end)
end

look()
tiny.every(SAFETY * 1000, function()
    if not ui.busy then
        look()
    end
end)
