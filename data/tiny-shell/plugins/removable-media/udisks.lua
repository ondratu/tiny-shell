-- Removable media through UDisks2 on the system bus (Linux). `new(bus)` gives
-- the functions:
--
--   read(done)              done(state), or done(nil, reason, lost, absent):
--                           `lost` the bus is gone, `absent` there is no udisksd
--   mount(path, done)       done(problem, mount_point)
--   unmount(path, done)     done(problem)
--   remove(drive, done)     unmounts what is mounted, then switches the drive
--                           off (or ejects it); done(problem)
--   watch(fn)               fn() when something that is shown changed; a handle
--
-- A state is {drives = {drive...}}. A drive is {path, name, size, can_remove,
-- mounted, mounts = {the objects that are mounted}, volumes = {volume...}}; a volume is {path, name, size, size_text, type,
-- mount, read_only}: `mount` is the folder where it is mounted, nil when it is not.
-- A drive with no volume that could be shown is not in the list.

local DEST = "org.freedesktop.UDisks2"
local ROOT = "/org/freedesktop/UDisks2"
local BLOCK = "org.freedesktop.UDisks2.Block"
local FILESYSTEM = "org.freedesktop.UDisks2.Filesystem"
local DRIVE = "org.freedesktop.UDisks2.Drive"
local PROPERTIES = "org.freedesktop.DBus.Properties"
local OBJECTS = "org.freedesktop.DBus.ObjectManager"
local DISCONNECTED = "org.freedesktop.DBus.Error.Disconnected"
local NO_SERVICE = {
    ["org.freedesktop.DBus.Error.ServiceUnknown"] = true,
    ["org.freedesktop.DBus.Error.NameHasNoOwner"] = true,
}

local TIMEOUT = 8000
local CHANGE_TIMEOUT = 60000 -- a big disk takes long to flush its data

local MAX_DRIVES = 6
local MAX_VOLUMES = 8
local NAME_LIMIT = 40

-- What is shown: a change of anything else (the time of the last check of
-- the disk, the size of the free space) is not a reason to look again
local WATCHED = {
    [FILESYSTEM] = {MountPoints = true},
    [BLOCK] = {IdLabel = true, HintIgnore = true, HintSystem = true, HintName = true},
    [DRIVE] = {MediaAvailable = true, Media = true, CanPowerOff = true, Ejectable = true},
}

local udisks = {}

-- A text that a device gives (a label, a model) is not trusted: no control
-- characters (a newline would break a row), no bytes that are not UTF-8, not
-- too long
local function clean(text)
    if type(text) ~= "string" then
        return nil
    end
    text = text:gsub("%c", " ")
    if not utf8.len(text) then
        text = text:gsub("[\128-\255]", "?")
    end
    text = text:gsub("%s+", " "):match("^%s*(.-)%s*$")
    if text == "" then
        return nil
    end
    local length = utf8.len(text)
    if length > NAME_LIMIT then
        text = text:sub(1, utf8.offset(text, NAME_LIMIT + 1) - 1) .. "…"
    end
    return text
end
udisks.clean = clean

-- 16000000000 -> "16 GB" (powers of 1000, as the disks are sold)
function udisks.size_text(bytes)
    if type(bytes) ~= "number" or bytes <= 0 then
        return nil
    end
    local units = {"B", "kB", "MB", "GB", "TB", "PB"}
    local value, unit = bytes, 1
    while value >= 1000 and unit < #units do
        value, unit = value / 1000, unit + 1
    end
    if unit == 1 or value >= 10 then
        return string.format("%d %s", math.floor(value + 0.5), units[unit])
    end
    return (string.format("%.1f", value):gsub("%.0$", "")) .. " " .. units[unit]
end

-- The folder of a mount: the byte arrays of UDisks end with a zero. Only an
-- absolute path is used (it is given to a program later).
local function mount_point(points)
    if type(points) ~= "table" then
        return nil
    end
    for _, point in ipairs(points) do
        local path = type(point) == "string" and point:gsub("\0.*$", "") or ""
        if path:sub(1, 1) == "/" then
            return path
        end
    end
    return nil
end

local function is_object(path)
    return type(path) == "string" and path:sub(1, #ROOT + 1) == ROOT .. "/"
end

-- The objects that UDisks keeps (GetManagedObjects) -> a state
function udisks.build(objects)
    local drives = {}
    for path, interfaces in pairs(objects) do
        local drive = type(interfaces) == "table" and interfaces[DRIVE]
        if is_object(path) and type(drive) == "table" then
            local vendor, model = clean(drive.Vendor), clean(drive.Model)
            drives[path] = {
                path = path, hint = vendor and model and (vendor .. " " .. model) or model or vendor,
                size = tonumber(drive.Size),
                can_remove = drive.CanPowerOff == true or drive.Ejectable == true,
                can_power_off = drive.CanPowerOff == true,
                volumes = {},
            }
        end
    end
    for path, interfaces in pairs(objects) do
        local block = type(interfaces) == "table" and interfaces[BLOCK]
        local filesystem = type(interfaces) == "table" and interfaces[FILESYSTEM]
        if is_object(path) and type(block) == "table" and type(filesystem) == "table"
            and block.HintIgnore ~= true and block.HintSystem ~= true then
            local drive = drives[block.Drive]
            if drive then
                local size = tonumber(block.Size)
                drive.volumes[#drive.volumes + 1] = {
                    path = path,
                    name = clean(block.IdLabel) or clean(block.HintName)
                        or ((udisks.size_text(size) or "Removable") .. " Volume"),
                    size = size, size_text = udisks.size_text(size), type = clean(block.IdType),
                    mount = mount_point(filesystem.MountPoints),
                    read_only = block.ReadOnly == true,
                }
            end
        end
    end
    local list = {}
    for _, drive in pairs(drives) do
        if #drive.volumes > 0 then
            table.sort(drive.volumes, function(a, b)
                if a.name:lower() ~= b.name:lower() then
                    return a.name:lower() < b.name:lower()
                end
                return a.path < b.path
            end)
            -- what is mounted is known before the list is cut: a drive is not
            -- removed with a volume that is not shown still mounted
            drive.mounts = {}
            for _, volume in ipairs(drive.volumes) do
                if volume.mount then
                    drive.mounts[#drive.mounts + 1] = volume.path
                end
            end
            drive.mounted = #drive.mounts > 0
            while #drive.volumes > MAX_VOLUMES do
                drive.volumes[#drive.volumes] = nil
            end
            drive.name = drive.hint or (udisks.size_text(drive.size) or "Removable") .. " Drive"
            list[#list + 1] = drive
        end
    end
    table.sort(list, function(a, b)
        if a.name:lower() ~= b.name:lower() then
            return a.name:lower() < b.name:lower()
        end
        return a.path < b.path
    end)
    while #list > MAX_DRIVES do
        list[#list] = nil
    end
    return {drives = list}
end

-- Why a change did not work, in words; nil when it did
function udisks.explain(result, what)
    if result.ok then
        return nil
    end
    local name = result.error or ""
    if name == DISCONNECTED then
        return "The connection to the system bus is lost"
    elseif name == "org.freedesktop.DBus.Error.NoReply" then
        return "It took too long"
    elseif NO_SERVICE[name] then
        return "The disk service (udisksd) does not answer"
    elseif name == "org.freedesktop.DBus.Error.AccessDenied"
        or name:find("NotAuthorized", 1, true) then
        return "Not allowed (is this the session at the computer?)"
    elseif name == "org.freedesktop.UDisks2.Error.DeviceBusy" then
        return "A program uses it: close its files first"
    elseif name == "org.freedesktop.UDisks2.Error.NotSupported" then
        return "This is not supported for this device"
    elseif name:find("UnknownObject", 1, true) or name:find("UnknownMethod", 1, true)
        or name:find("UnknownInterface", 1, true) or name:find("InvalidArgs", 1, true) then
        return "The device is not there any more"
    elseif name == "org.freedesktop.UDisks2.Error.Cancelled" then
        return "Cancelled"
    end
    return what or "The change did not work"
end

function udisks.new(bus)
    local self = {}

    local function call(spec, fn)
        spec.dest = DEST
        bus:call(spec, fn)
    end

    -- A method of an object, with the options that every method of UDisks has
    local function act(path, interface, member, fn)
        if not is_object(path) then
            return fn({ok = false, error = "org.freedesktop.DBus.Error.UnknownObject"})
        end
        call({path = path, interface = interface, member = member, signature = "a{sv}",
              args = {{}}, timeout = CHANGE_TIMEOUT}, fn)
    end

    -- No call asks for the owner of the name first: a call starts the service
    -- when it is not running, as it does for every file manager, and a stick
    -- that is plugged in while the service is off is not seen otherwise
    function self.read(done)
        call({path = ROOT, interface = OBJECTS, member = "GetManagedObjects", timeout = TIMEOUT},
            function(result)
                if not result.ok or type(result.values[1]) ~= "table" then
                    local name = result.error
                    if name == DISCONNECTED then
                        return done(nil, "The connection to the system bus is lost", true)
                    elseif NO_SERVICE[name] then
                        return done(nil, "The disk service (udisksd) is not installed", false, true)
                    elseif name == "org.freedesktop.DBus.Error.AccessDenied" then
                        return done(nil, "Not allowed to use the disks")
                    end
                    return done(nil, "The disk service (udisksd) does not answer")
                end
                done(udisks.build(result.values[1]))
            end)
    end

    function self.mount(path, done)
        act(path, FILESYSTEM, "Mount", function(result)
            if result.ok then
                local where = result.values[1]
                return done(nil, type(where) == "string" and where:sub(1, 1) == "/" and where or nil)
            end
            -- "already mounted" (by another program, just now) is what was asked
            -- for: a look finds where
            if result.error == "org.freedesktop.UDisks2.Error.AlreadyMounted" then
                return self.read(function(state)
                    for _, drive in ipairs(state and state.drives or {}) do
                        for _, volume in ipairs(drive.volumes) do
                            if volume.path == path then
                                return done(nil, volume.mount)
                            end
                        end
                    end
                    done(nil)
                end)
            end
            tiny.log("mount: " .. tostring(result.error) .. " " .. tostring(result.message))
            done(udisks.explain(result, "Could not mount it"))
        end)
    end

    function self.unmount(path, done)
        act(path, FILESYSTEM, "Unmount", function(result)
            if result.error == "org.freedesktop.UDisks2.Error.NotMounted" then
                return done(nil)
            end
            if not result.ok then
                tiny.log("unmount: " .. tostring(result.error) .. " " .. tostring(result.message))
            end
            done(udisks.explain(result, "Could not unmount it"))
        end)
    end

    -- Safe to pull out: everything is unmounted (the data is written), then a
    -- USB disk is powered off and a medium is ejected
    function self.remove(drive, done)
        local mounted = drive.mounts or {}
        local function switch_off()
            local member = drive.can_power_off and "PowerOff" or "Eject"
            if not drive.can_remove then
                return done(nil)
            end
            act(drive.path, DRIVE, member, function(result)
                if not result.ok then
                    tiny.log(member .. ": " .. tostring(result.error) .. " " .. tostring(result.message))
                end
                done(udisks.explain(result, "Could not switch it off"))
            end)
        end
        local function next_one(index)
            if index > #mounted then
                return switch_off()
            end
            self.unmount(mounted[index], function(problem)
                if problem then
                    return done(problem)
                end
                next_one(index + 1)
            end)
        end
        next_one(1)
    end

    -- Calls `fn()` when something that is shown changed. The handle has
    -- `:cancel()`. Several changes in a row call it several times.
    function self.watch(fn)
        local handles = {}
        handles[1] = bus:subscribe({sender = DEST, interface = PROPERTIES, member = "PropertiesChanged"},
            function(signal)
                local watched = WATCHED[signal.values[1]]
                if not watched or type(signal.values[2]) ~= "table" then
                    return
                end
                for name in pairs(signal.values[2]) do
                    if watched[name] then
                        return fn()
                    end
                end
            end)
        handles[2] = bus:subscribe({sender = DEST, interface = OBJECTS}, function()
            fn()
        end)
        -- udisksd that ends does not say that its objects are gone
        handles[3] = bus:subscribe({sender = "org.freedesktop.DBus", path = "/org/freedesktop/DBus",
                                    interface = "org.freedesktop.DBus", member = "NameOwnerChanged",
                                    arg0 = DEST}, function()
            fn()
        end)
        return {
            cancel = function()
                for _, handle in ipairs(handles) do
                    pcall(handle.cancel, handle)
                end
            end,
        }
    end

    return self
end

return udisks
