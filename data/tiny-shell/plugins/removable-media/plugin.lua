-- USB disks and memory cards in the dock. UDisks2 on the system bus knows the
-- drives, tells when one is plugged in or taken out, and does the work
-- (udisks.lua). Every drive has an icon in the dock, after the applications,
-- for as long as it is plugged in; a dot under it says that it is mounted. A
-- click mounts the drive when it is not and opens its folder in the file
-- manager (`xdg-open` knows which one is the default for folders). The right
-- button opens a menu with the name, what is known of the volumes, "Open" and
-- "Eject": that unmounts what is mounted and switches the drive off. A
-- computer without D-Bus or without UDisks shows nothing: there is no other
-- way to mount that does not need the rights of root.
--
-- view.lua makes the menus.

local udisks = require("udisks")
local view = require("view")

local SETTLE = 200      -- milliseconds that a burst of changes is waited out
local SAFETY = 60       -- seconds between the looks (a bus that is lost, a service
                        -- that was stopped, are found out by a look)
local RETRY = 600       -- seconds until the service is asked again when it is not there
local STALE = 120       -- seconds after which a look that did not end is forgotten
local NAME_LIMIT = 40

local buttons = {}           -- the icons of the dock by the path of the drive
local state                  -- nil when there is no answer
local bus, remote, watching  -- the system bus, the way over it, the ear on it
local reading_since          -- when a look began, nil when none runs
local generation = 0
local again = false          -- something changed while a look was running
local settling               -- the timer that waits out a burst of changes
local retry_at = 0           -- before this time (os.time) the service is not asked
local told                   -- the last reason that was written to the log
local busy = false           -- a mount or a removal runs: nothing else is started
local actions = {}

-- What went wrong is told on the screen for a moment
local function tell(text)
    tiny.osd{icon = "media-eject", text = text, time = 4000}
end

-- The drive of the path as the last look knows it, nil when it is gone
local function find_drive(path)
    for _, drive in ipairs(state and state.drives or {}) do
        if drive.path == path then
            return drive
        end
    end
end

-- An icon in the dock for every drive that is plugged in
local function render_dock()
    local present = {}
    if view.present(state) then
        for _, drive in ipairs(state.drives) do
            present[drive.path] = true
            local look = view.look(drive, actions)
            if buttons[drive.path] then
                buttons[drive.path]:set(look)
            else
                local path = drive.path
                look.on_click = function()
                    local current = find_drive(path)
                    if current then
                        -- the volume that is mounted, else the first one
                        local chosen = current.volumes[1]
                        for _, volume in ipairs(current.volumes) do
                            if volume.mount then
                                chosen = volume
                                break
                            end
                        end
                        actions.open(chosen)
                    end
                end
                buttons[path] = tiny.dock.button(look)
            end
        end
    end
    for path, button in pairs(buttons) do
        if not present[path] then
            button:destroy()
            buttons[path] = nil
        end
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
        render_dock()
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
            state, told = result, nil
        else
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
        render_dock()
        if again then
            again = false
            changed()
        end
    end)
end

-- What was done is told only when it did not work
local function after_change(problem)
    busy = false
    if problem then
        tell(problem)
    end
    reading_since = nil -- the look that runs began before the change
    look()
end

local function start(fn)
    if busy then
        return
    end
    if not remote then
        return tell("The disk service is not available")
    end
    busy = true
    fn(after_change)
end

-- The folder is opened by the program that the system chooses for folders
local function open_folder(path)
    if not tiny.which("xdg-open") then
        return tell("xdg-open is not installed")
    end
    local ok, why = tiny.launch({"xdg-open", path})
    if not ok then
        tell("Could not open the folder: " .. tostring(why))
    end
end

-- Mounts the volume when it is not, then opens it
function actions.open(volume)
    if busy or not volume then
        return
    end
    if volume.mount then
        return open_folder(volume.mount)
    end
    start(function(done)
        remote.mount(volume.path, function(problem, where)
            done(problem)
            if not problem and where then
                open_folder(where)
            end
        end)
    end)
end

function actions.remove(drive)
    start(function(done)
        remote.remove(drive, function(problem)
            done(problem)
            if not problem then
                tell(view.shorten(drive.name, NAME_LIMIT) .. " can be removed")
            end
        end)
    end)
end

look()
tiny.every(SAFETY * 1000, function()
    if not busy then
        look()
    end
end)
