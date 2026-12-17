-- The battery through UPower (Linux): the "display device" of the daemon is
-- the sum of the batteries of the computer, and the daemon tells at once when
-- the charge, the state or the warning changes, so nothing is polled.
--
-- read(bus, done) calls `done(true, info)`, or `done(true, nil)` when the
-- computer has no battery, or `done(false, reason, lost)` when UPower does not
-- answer (not installed, not running); `lost` is true when it is the bus
-- that is gone. info is as in plugin.lua, and `warning`, the level of the
-- warning that UPower gives: 1 none, 2 on battery, 3 low, 4 critical, 5 the
-- action is due.

local upower = {}

local DEST = "org.freedesktop.UPower"
local PATH = "/org/freedesktop/UPower/devices/DisplayDevice"
local DEVICE = "org.freedesktop.UPower.Device"
local PROPERTIES = "org.freedesktop.DBus.Properties"

-- State of UPower -> state of the plugin. What is not known counts as on
-- battery, as it does for /sys; "pending charge" is on mains, not charging.
local STATES = {
    [1] = "charging",
    [2] = "discharging",
    [3] = "discharging",
    [4] = "full",
    [5] = "full",
    [6] = "discharging",
}

-- The properties that change what is shown
local WATCHED = {IsPresent = true, Percentage = true, State = true, WarningLevel = true}

-- The properties of the display device -> info; nil without a battery
function upower.parse(props)
    if type(props) ~= "table" or props.IsPresent ~= true then
        return nil
    end
    local percent = tonumber(props.Percentage)
    if not percent or percent ~= percent then
        return nil
    end
    percent = math.floor(math.min(math.max(percent, 0), 100) + 0.5)
    local warning = tonumber(props.WarningLevel)
    return {
        percent = percent,
        state = STATES[tonumber(props.State)] or "discharging",
        warning = warning and warning >= 1 and warning <= 5 and warning or nil,
    }
end

function upower.read(bus, done)
    bus:call({dest = DEST, path = PATH, interface = PROPERTIES, member = "GetAll",
              signature = "s", args = {DEVICE}}, function(result)
        if result.ok and type(result.values[1]) == "table" then
            return done(true, upower.parse(result.values[1]))
        end
        done(false, result.error or "no answer from UPower",
            result.error == "org.freedesktop.DBus.Error.Disconnected")
    end)
end

-- Calls `fn()` when something that is shown changed (also when UPower came
-- back after it was gone). Returns the handle, with `:cancel()`.
function upower.watch(bus, fn)
    return bus:subscribe({sender = DEST, path = PATH, interface = PROPERTIES,
                          member = "PropertiesChanged"}, function(signal)
        local changed = signal.values[2]
        if type(changed) ~= "table" then
            return
        end
        for name in pairs(changed) do
            if WATCHED[name] then
                return fn()
            end
        end
    end)
end

return upower
