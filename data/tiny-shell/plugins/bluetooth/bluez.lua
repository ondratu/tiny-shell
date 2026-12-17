-- Bluetooth through BlueZ: the program `bluetoothctl` (Linux). It shows the
-- controller and the paired devices, and turns the controller on and off and
-- connects and disconnects a device. Pairing a new device is not here: it
-- needs an agent that answers the questions of the controller (a PIN).
--
-- A state is a table made by `read`:
--   powered = true | false          (the controller is on)
--   devices = {{address, name, icon, connected, battery}}
-- and nil, with the reason in words, when there is nothing to show: no
-- controller, no service of BlueZ or no `bluetoothctl`.

local bluez = {}

-- every device is one run of `bluetoothctl info`; an old BlueZ lists every
-- device that it knows, so there the paired ones may be past the limit
bluez.MAX_DEVICES = 20
local TIMEOUT = 5000
local CHANGE_TIMEOUT = 25000

-- Without the colors and the control characters that bluetoothctl writes
local function plain(text)
    return ((text or ""):gsub("\27%[[%d;?]*%a", ""):gsub("\r", ""))
end

-- A name that the device chose itself: without the control characters
function bluez.clean(text)
    if not text then
        return nil
    end
    text = text:gsub("%c", "?")
    if not utf8.len(text) then -- not text: only the ASCII is kept
        text = text:gsub("[\128-\255]", "?")
    end
    return text
end

-- A name without the blanks around it; nil when there is none
function bluez.named(text)
    local name = bluez.clean(text and text:match("^%s*(.-)%s*$"))
    return name ~= "" and name or nil
end
local named = bluez.named

-- Only an address is given to a program, never a word of the output
function bluez.is_address(text)
    return type(text) == "string" and text:match("^%x%x:%x%x:%x%x:%x%x:%x%x:%x%x$") ~= nil
end

-- `bluetoothctl show` -> {powered}; nil when there is no controller
function bluez.parse_show(text)
    text = "\n" .. plain(text)
    local powered = text:match("\n%s*Powered:%s*(%a+)")
    if not powered then
        return nil
    end
    return {powered = powered == "yes"}
end

-- `bluetoothctl devices`: the lines `Device AA:BB:CC:DD:EE:FF Name`
function bluez.parse_devices(text)
    local list = {}
    for line in (plain(text) .. "\n"):gmatch("(.-)\n") do
        local address, name = line:match("^Device (%x%x:%x%x:%x%x:%x%x:%x%x:%x%x)%s*(.*)$")
        if address then
            list[#list + 1] = {address = address:upper(), name = named(name)}
        end
    end
    return list
end

-- `bluetoothctl info ADDRESS`; nil when the device is not there
function bluez.parse_info(text)
    text = "\n" .. plain(text)
    -- `Device AA:.. (public)`; a device that is gone is `Device AA:.. not available`
    if not text:match("\nDevice %x%x:%x%x:%x%x:%x%x:%x%x:%x%x %(") then
        return nil
    end
    -- the line `Connected:` and not `BREDR.Connected:` or `LE.Connected:`
    local name = named(text:match("\n%s*Alias:([^\n]*)")) or named(text:match("\n%s*Name:([^\n]*)"))
    local battery = tonumber(text:match("\n%s*Battery Percentage:%s*0x%x+ %((%d+)%)"))
    return {
        name = named(name),
        icon = text:match("\n%s*Icon: ([%w%-]+)"),
        paired = text:match("\n%s*Paired:%s*(%a+)") == "yes",
        connected = text:match("\n%s*Connected:%s*(%a+)") == "yes",
        battery = battery and battery >= 0 and battery <= 100 and battery or nil,
    }
end

-- Why a change did not work, in words; nil when it did
function bluez.explain(result)
    local text = plain(result.stdout)
    if result.timed_out then
        return "It took too long"
    elseif result.error then
        return "bluetoothctl: " .. result.error
    end
    -- what the program says is looked at only when it says it failed: the
    -- name of a device is in its lines too
    local failed = not result.ok or text:find("Failed to", 1, true) ~= nil
    if not failed then
        return nil
    elseif text:find("org.bluez.Error.Blocked", 1, true) or text:find("rfkill", 1, true) then
        return "Bluetooth is blocked (is it off with a switch?)"
    elseif text:find("not available", 1, true) then
        return "The device is not there any more"
    elseif text:find("Failed to connect", 1, true) then
        return "Could not connect (is the device on and near?)"
    end
    return "The change did not work"
end

-- The connected devices first, then by the name, then by the address
function bluez.sort(devices)
    table.sort(devices, function(a, b)
        if a.connected ~= b.connected then
            return a.connected
        end
        local x, y = (a.name or ""):lower(), (b.name or ""):lower()
        if x ~= y then
            return x < y
        end
        return a.address < b.address
    end)
end

local function run(args, fn, timeout)
    local argv = {"bluetoothctl"}
    for _, arg in ipairs(args) do
        argv[#argv + 1] = arg
    end
    tiny.exec(argv, fn, {timeout = timeout or TIMEOUT})
end

-- Calls `done(state)`. The paired devices are asked for one after another.
function bluez.read(done)
    run({"show"}, function(shown)
        local controller = shown.ok and bluez.parse_show(shown.stdout)
        if not controller then
            local text = plain(shown.stdout)
            if shown.error then
                return done(nil, "bluetoothctl: " .. shown.error)
            elseif shown.timed_out or text:find("bluetoothd", 1, true) then
                return done(nil, "The Bluetooth service (bluetoothd) does not answer")
            end
            return done(nil, "There is no Bluetooth controller")
        end
        local state = {powered = controller.powered, devices = {}}
        if not controller.powered then
            return done(state)
        end
        run({"devices", "Paired"}, function(listed)
            if not listed.ok then
                return done(nil, listed.timed_out and "The Bluetooth service (bluetoothd) does not answer"
                    or "bluetoothctl did not list the devices")
            end
            local found = bluez.parse_devices(listed.stdout)
            local index = 0
            local function step()
                index = index + 1
                if index > math.min(#found, bluez.MAX_DEVICES) then
                    bluez.sort(state.devices)
                    return done(state)
                end
                local device = found[index]
                run({"info", device.address}, function(result)
                    local info = result.ok and bluez.parse_info(result.stdout)
                    -- an old BlueZ lists every known device, not only the paired
                    if info and info.paired then
                        state.devices[#state.devices + 1] = {
                            address = device.address, name = info.name or device.name or device.address,
                            icon = info.icon, connected = info.connected, battery = info.battery,
                        }
                    end
                    step()
                end)
            end
            step()
        end)
    end)
end

-- Calls `done(problem)`: nil, or the reason in words
local function change(args, done)
    run(args, function(result)
        done(bluez.explain(result))
    end, CHANGE_TIMEOUT)
end

function bluez.power(on, done)
    change({"power", on and "on" or "off"}, done)
end

function bluez.connect(address, done)
    if not bluez.is_address(address) then
        return done("Not an address of a device")
    end
    change({"connect", address}, done)
end

function bluez.disconnect(address, done)
    if not bluez.is_address(address) then
        return done("Not an address of a device")
    end
    change({"disconnect", address}, done)
end

return bluez
