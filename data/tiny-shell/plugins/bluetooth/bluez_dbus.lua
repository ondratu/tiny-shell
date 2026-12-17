-- Bluetooth through BlueZ on the system bus (Linux). It does what bluez.lua
-- does with `bluetoothctl`, and it hears the changes, so nothing is polled
-- and nothing is parsed. It also looks for new devices and pairs one that
-- needs no PIN. The functions are the same; `new(bus)` gives them:
--
--   read(done)            done(state), or done(nil, reason, lost)
--   power(on, done)       done(problem), problem is nil or the reason in words
--   connect(address, done), disconnect(address, done)
--   discover(on, done)    looks for new devices (or stops looking)
--   pair(address, done)   pairs, trusts and connects a device without a PIN
--   watch(fn)             fn() when something that is shown changed; a handle
--
-- A state is as in bluez.lua, and has more: `discovering`, `nearby`
-- ({address, name, icon, rssi} of the devices that are not paired).

local bluez = require("bluez")

local DEST = "org.bluez"
local ADAPTER, DEVICE, BATTERY = "org.bluez.Adapter1", "org.bluez.Device1", "org.bluez.Battery1"
local PROPERTIES = "org.freedesktop.DBus.Properties"
local OBJECTS = "org.freedesktop.DBus.ObjectManager"
local MANAGER = "org.bluez.AgentManager1"
local AGENT = "org.bluez.Agent1"
local AGENT_PATH = "/org/tinyshell/BluetoothAgent"
local DISCONNECTED = "org.freedesktop.DBus.Error.Disconnected"

local TIMEOUT = 5000
local CHANGE_TIMEOUT = 25000
local PAIR_TIMEOUT = 70000

local MAX_NEARBY = 10

-- What is shown: a change of anything else (the signal strength changes all
-- the time while the controller looks around) is not a reason to look again
local WATCHED = {
    Powered = true, Discovering = true, Paired = true, Connected = true,
    Name = true, Alias = true, Icon = true, Percentage = true,
}
local INTERFACES = {[ADAPTER] = true, [DEVICE] = true, [BATTERY] = true}

local dbus = {}

-- The address of the device -> its object: /org/bluez/hci0/dev_AA_BB_..
local function device_path(adapter, address)
    return adapter .. "/dev_" .. address:gsub(":", "_")
end

-- Why a change did not work, in words; nil when it did (`what` is for the
-- failure that BlueZ does not describe)
local function explain(result, what)
    if result.ok then
        return nil
    end
    local name = result.error or ""
    local text = name .. " " .. (result.message or "")
    if name == DISCONNECTED then
        return "The connection to the Bluetooth service is lost"
    elseif name == "org.freedesktop.DBus.Error.NoReply" then
        return "It took too long"
    elseif name == "org.freedesktop.DBus.Error.ServiceUnknown" then
        return "The Bluetooth service (bluetoothd) does not answer"
    elseif name == "org.freedesktop.DBus.Error.AccessDenied" then
        return "Not allowed to use Bluetooth"
    elseif text:find("Blocked", 1, true) or text:find("rfkill", 1, true) then
        return "Bluetooth is blocked (is it off with a switch?)"
    elseif name:find("DoesNotExist", 1, true) or name:find("UnknownObject", 1, true)
        or name:find("UnknownMethod", 1, true) then
        return "The device is not there any more"
    elseif name == "org.bluez.Error.InProgress" then
        return "The device is busy, try again"
    elseif name == "org.bluez.Error.NotReady" then
        return "The controller is not ready"
    elseif name == "org.bluez.Error.AuthenticationTimeout" then
        return "The device did not answer in time"
    elseif name:find("Authentication", 1, true) then
        return "The device did not accept the pairing"
    end
    return what or "The change did not work"
end

local function percentage(interfaces)
    local battery = interfaces[BATTERY]
    local value = battery and tonumber(battery.Percentage)
    return value and value >= 0 and value <= 100 and value or nil
end

-- The objects that BlueZ keeps (GetManagedObjects) -> a state; nil and the
-- reason when there is no controller
local function build(objects)
    local adapters = {}
    for path, interfaces in pairs(objects) do
        if type(interfaces) == "table" and type(interfaces[ADAPTER]) == "table" then
            adapters[#adapters + 1] = path
        end
    end
    table.sort(adapters)
    local path = adapters[1]
    if not path then
        return nil, "There is no Bluetooth controller"
    end
    local adapter = objects[path][ADAPTER]
    local state = {
        powered = adapter.Powered == true, discovering = adapter.Discovering == true,
        adapter = path, devices = {}, nearby = {},
    }
    if not state.powered then
        return state
    end
    for _, interfaces in pairs(objects) do
        local device = type(interfaces) == "table" and interfaces[DEVICE]
        local address = type(device) == "table" and type(device.Address) == "string" and device.Address:upper()
        if address and bluez.is_address(address) and device.Adapter == path then
            local name = bluez.named(device.Alias) or bluez.named(device.Name)
            if device.Paired == true then
                state.devices[#state.devices + 1] = {
                    address = address, name = name or address, icon = device.Icon,
                    connected = device.Connected == true, battery = percentage(interfaces),
                }
            elseif bluez.named(device.Name) then -- a device that has no name is not worth a row
                state.nearby[#state.nearby + 1] = {
                    address = address, name = name, icon = device.Icon,
                    rssi = tonumber(device.RSSI),
                }
            end
        end
    end
    bluez.sort(state.devices)
    while #state.devices > bluez.MAX_DEVICES do
        state.devices[#state.devices] = nil
    end
    -- the strongest first
    table.sort(state.nearby, function(a, b)
        local x, y = a.rssi or -1000, b.rssi or -1000
        if x ~= y then
            return x > y
        end
        local n, m = a.name:lower(), b.name:lower()
        if n ~= m then
            return n < m
        end
        return a.address < b.address
    end)
    while #state.nearby > MAX_NEARBY do
        state.nearby[#state.nearby] = nil
    end
    return state
end
dbus.build = build
dbus.explain = explain

function dbus.new(bus)
    local self = {}
    local adapter -- the path of the controller, from the last look

    local function call(spec, fn)
        spec.dest = DEST
        bus:call(spec, fn)
    end

    -- The object of a device; nil and the problem when there is none to name
    local function device_of(address)
        if not bluez.is_address(address) then
            return nil, "Not an address of a device"
        elseif not adapter then
            return nil, "There is no Bluetooth controller"
        end
        return device_path(adapter, address:upper())
    end

    local function set(path, interface, name, signature, value, fn, timeout)
        call({path = path, interface = PROPERTIES, member = "Set", signature = "ssv",
              args = {interface, name, tiny.dbus.variant(signature, value)}, timeout = timeout}, fn)
    end

    local function objects(done)
        call({path = "/", interface = OBJECTS, member = "GetManagedObjects", timeout = TIMEOUT},
            function(result)
                if not result.ok or type(result.values[1]) ~= "table" then
                    local name = result.error
                    if name == DISCONNECTED then
                        return done(nil, "The connection to the system bus is lost", true)
                    elseif name == "org.freedesktop.DBus.Error.AccessDenied" then
                        return done(nil, "Not allowed to use Bluetooth")
                    end
                    return done(nil, "The Bluetooth service (bluetoothd) does not answer")
                end
                local state, reason = build(result.values[1])
                adapter = state and state.adapter or nil
                done(state, reason)
            end)
    end

    -- A call to a name that has no owner makes the bus start the service, so
    -- a user who stopped bluetoothd would find it running again. The owner is
    -- asked for first: the look is of what runs.
    function self.read(done)
        bus:call({dest = "org.freedesktop.DBus", path = "/org/freedesktop/DBus",
                  interface = "org.freedesktop.DBus", member = "GetNameOwner",
                  signature = "s", args = {DEST}, timeout = TIMEOUT}, function(owner)
            if owner.error == DISCONNECTED then
                return done(nil, "The connection to the system bus is lost", true)
            elseif owner.error == "org.freedesktop.DBus.Error.NameHasNoOwner" then
                adapter = nil
                return done(nil, "The Bluetooth service (bluetoothd) is not running")
            end
            objects(done)
        end)
    end

    function self.power(on, done)
        if not adapter then
            return done("There is no Bluetooth controller")
        end
        set(adapter, ADAPTER, "Powered", "b", on and true or false, function(result)
            done(explain(result))
        end, CHANGE_TIMEOUT)
    end

    function self.connect(address, done)
        local path, problem = device_of(address)
        if not path then
            return done(problem)
        end
        call({path = path, interface = DEVICE, member = "Connect", timeout = CHANGE_TIMEOUT},
            function(result)
                if result.error == "org.bluez.Error.AlreadyConnected" then
                    return done(nil)
                end
                done(explain(result, "Could not connect (is the device on and near?)"))
            end)
    end

    function self.disconnect(address, done)
        local path, problem = device_of(address)
        if not path then
            return done(problem)
        end
        call({path = path, interface = DEVICE, member = "Disconnect", timeout = CHANGE_TIMEOUT},
            function(result)
                done(explain(result))
            end)
    end

    -- Looking around is the work of this connection: BlueZ stops it when the
    -- connection ends, so a plugin that is gone leaves nothing running
    function self.discover(on, done)
        if not adapter then
            return done("There is no Bluetooth controller")
        end
        call({path = adapter, interface = ADAPTER, member = on and "StartDiscovery" or "StopDiscovery",
              timeout = CHANGE_TIMEOUT}, function(result)
            -- already looking, or not looking at all: what was asked is so
            if result.error == "org.bluez.Error.InProgress"
                or (result.error == "org.bluez.Error.Failed" and not on) then
                return done(nil)
            end
            done(explain(result, "Could not look for devices"))
        end)
    end

    -- Pairs a device that asks for nothing from the user (headphones, mice,
    -- most speakers), trusts it so that it connects by itself later, and
    -- connects it. A device that wants a PIN or a code is told so: the agent
    -- below refuses what it can't answer. The agent is there for this call
    -- only and answers about this device only, and only when BlueZ asks.
    function self.pair(address, done)
        local path, problem = device_of(address)
        if not path then
            return done(problem)
        end
        local asked_for_a_code = false
        local handle, owner
        local function finish(result_problem)
            if handle then
                handle:cancel()
                handle = nil
            end
            done(result_problem)
        end
        local function unregister(then_do)
            call({path = "/org/bluez", interface = MANAGER, member = "UnregisterAgent", signature = "o",
                  args = {AGENT_PATH}}, then_do)
        end
        local function agent(request)
            -- only bluetoothd asks, and only about this device
            if request.sender ~= owner then
                return request:fail("org.bluez.Error.Rejected", "not the service")
            end
            local member = request.member
            if member == "Release" or member == "Cancel" then
                return request:reply()
            elseif request.values[1] == path
                and (member == "RequestAuthorization" or member == "AuthorizeService") then
                return request:reply()
            end
            asked_for_a_code = asked_for_a_code or request.values[1] == path
            request:fail("org.bluez.Error.Rejected", "not supported")
        end
        bus:call({dest = "org.freedesktop.DBus", path = "/org/freedesktop/DBus",
                  interface = "org.freedesktop.DBus", member = "GetNameOwner",
                  signature = "s", args = {DEST}, timeout = TIMEOUT},
            function(found)
                owner = found.ok and found.values[1] or nil
                if not owner then
                    return done("The Bluetooth service (bluetoothd) does not answer")
                end
                local ok, exported = pcall(bus.export, bus, AGENT_PATH, agent)
                if not ok or not exported then
                    return done("Another pairing is going on")
                end
                handle = exported
                call({path = "/org/bluez", interface = MANAGER, member = "RegisterAgent",
                      signature = "os", args = {AGENT_PATH, "NoInputNoOutput"}, timeout = TIMEOUT},
                    function(registered)
                        if not registered.ok then
                            return finish(explain(registered, "Could not pair"))
                        end
                        call({path = path, interface = DEVICE, member = "Pair", timeout = PAIR_TIMEOUT},
                            function(paired)
                                unregister(function() end)
                                if not paired.ok and paired.error ~= "org.bluez.Error.AlreadyExists" then
                                    if asked_for_a_code then
                                        return finish("This device needs a PIN or a code, which is not supported yet")
                                    end
                                    return finish(explain(paired, "Could not pair"))
                                end
                                set(path, DEVICE, "Trusted", "b", true, function()
                                    self.connect(address, function(connect_problem)
                                        finish(connect_problem and "Paired, but " .. connect_problem:sub(1, 1):lower()
                                            .. connect_problem:sub(2) or nil)
                                    end)
                                end, CHANGE_TIMEOUT)
                            end)
                    end)
            end)
    end

    -- Calls `fn()` when something that is shown changed. The handle has
    -- `:cancel()`. Several changes in a row call it several times.
    function self.watch(fn)
        local handles = {}
        handles[1] = bus:subscribe({sender = DEST, interface = PROPERTIES, member = "PropertiesChanged"},
            function(signal)
                if not INTERFACES[signal.values[1]] or type(signal.values[2]) ~= "table" then
                    return
                end
                for name in pairs(signal.values[2]) do
                    if WATCHED[name] then
                        return fn()
                    end
                end
            end)
        handles[2] = bus:subscribe({sender = DEST, interface = OBJECTS}, function()
            fn()
        end)
        -- bluetoothd that ends does not say that its objects are gone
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

return dbus
