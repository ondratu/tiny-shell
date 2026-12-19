-- The battery in the panel. UPower tells the charge and its changes when it is
-- on the system bus (upower.lua); else the charge is read where the system
-- keeps it: /sys/class/power_supply on Linux, sysctl on FreeBSD, apm on
-- OpenBSD, envstat on NetBSD, every `interval` seconds. A computer without a
-- battery shows nothing. A low charge is told on the screen (alert.lua).
--
-- info = {percent = 0..100, state = "charging" | "discharging" | "full"}

local alert = require("alert")
local upower = require("upower")

local widget
local current -- the last info, nil without a battery
local interval = tiny.setting("interval")

local function trim(text)
    return text and (text:match("^%s*(.-)%s*$")) or nil
end

local function number_in(path)
    return tonumber(trim(tiny.read_file(path)))
end

-- Linux: the batteries of the computer (not the ones of a mouse or a pad)
local function read_linux(done)
    local base = "/sys/class/power_supply/"
    local names = tiny.list_dir(base)
    if not names then
        return done(nil)
    end
    local total, count, state = 0, 0, nil
    for _, name in ipairs(names) do
        local dir = base .. name .. "/"
        local kind = trim(tiny.read_file(dir .. "type"))
        local scope = trim(tiny.read_file(dir .. "scope"))
        local percent = number_in(dir .. "capacity")
        if kind == "Battery" and scope ~= "Device" and percent then
            total, count = total + percent, count + 1
            local status = trim(tiny.read_file(dir .. "status"))
            if status == "Charging" then
                state = "charging"
            elseif status == "Full" or status == "Not charging" then
                state = state or "full"
            elseif state ~= "charging" then
                -- Discharging, Empty, Unknown: not known to be on mains
                state = "discharging"
            end
        end
    end
    if count == 0 then
        return done(nil)
    end
    done({percent = math.floor(total / count + 0.5), state = state or "discharging"})
end

-- FreeBSD: hw.acpi.battery.life (percent) and .state (1 discharging,
-- 2 charging), -1 when the computer has no battery
local function read_freebsd(done)
    tiny.exec({"sysctl", "-n", "hw.acpi.battery.life", "hw.acpi.battery.state"},
        function(result)
            local life, state = result.stdout:match("^(%-?%d+)%s+(%d+)")
            life, state = tonumber(life), tonumber(state)
            if not result.ok or not life or life < 0 then
                return done(nil)
            end
            -- 0 is on mains and full; anything unknown counts as on battery
            local kind = "discharging"
            if state == 0 then
                kind = "full"
            elseif state and state & 2 ~= 0 then
                kind = "charging"
            end
            done({percent = life, state = kind})
        end)
end

-- OpenBSD: apm
local function read_openbsd(done)
    tiny.exec({"apm"}, function(result)
        done(result.ok and require("openbsd").parse(result.stdout) or nil)
    end)
end

-- NetBSD: envstat, which lives in /usr/sbin, out of the PATH of a user
local function read_netbsd(done)
    tiny.exec({"/usr/sbin/envstat"}, function(result)
        done(result.ok and require("netbsd").parse(result.stdout) or nil)
    end)
end

local readers = {
    linux = read_linux,
    freebsd = read_freebsd,
    dragonfly = read_freebsd,
    openbsd = read_openbsd,
    netbsd = read_netbsd,
}
local read = readers[tiny.platform]
if not read then
    tiny.log("no battery reader for " .. tiny.platform)
    read = function(done) done(nil) end
end

local HIGH = 85 -- from this charge the icon is full

local function level_icon(info)
    local p = info.percent
    local level = p >= HIGH and "full" or p >= 50 and "good" or p >= 15 and "low" or "empty"
    -- the bolt says the computer is on mains: while it charges and when full
    if info.state ~= "discharging" then
        return "battery-" .. level .. "-charging"
    end
    return "battery-" .. level
end

local function text_of(info)
    return tiny.setting("percent") and info.percent .. "%" or ""
end

local descriptions = {
    charging = "Charging",
    discharging = "On battery",
    full = "Fully charged, on mains",
}

-- The window that a click opens: the state in words and the number
local function open_details()
    if not current then
        return
    end
    widget:popup{
        icon = level_icon(current),
        title = descriptions[current.state] or "Battery",
        subtitle = current.state == "discharging" and current.percent < 15 and "Connect the charger" or "",
        value = current.percent .. "%",
    }
end

local function show(info)
    current = info
    if not info then
        if widget then
            widget:close_popup()
            widget:set_visible(false)
        end
        return
    end
    local icon = level_icon(info)
    local text = text_of(info)
    if not widget then
        -- made when there is a battery, as wide as the widest text
        widget = tiny.panel.button{
            text = text, sample = "100%",
            icon = icon, on_click = open_details,
        }
    else
        widget:set_icon(icon)
        widget:set_text(text)
        widget:set_visible(true)
    end
end

-- UPower: asked first while there is a bus; a computer that has none (or has
-- no UPower) is read as before, and UPower is tried again after a while
local SAFETY = 300 -- seconds between the looks while UPower tells the changes
local RETRY = 600  -- seconds until UPower is tried again after it did not answer

local bus          -- the system bus; nil when there is none or it was lost
local watching     -- the subscription to the changes of UPower
local retry_at = 0 -- before this time (os.time) UPower is not asked
local told         -- the level of the warning that was shown last
local telling = false -- UPower answered the last look, so it tells the changes
local update

local function drop_bus()
    if watching then
        pcall(watching.cancel, watching)
    end
    bus, watching = nil, nil
end

-- The bus that has UPower's changes followed, or nil
local function upower_bus()
    if os.time() < retry_at then
        return nil
    end
    if not bus then
        bus = tiny.dbus.system()
        if not bus then
            retry_at = os.time() + RETRY
            return nil
        end
    end
    if not watching then
        -- a signal comes from UPower itself: it is there, whatever it did before
        local ok, handle = pcall(upower.watch, bus, function()
            retry_at = 0
            update()
        end)
        if not ok then -- the bus was lost since it was given
            drop_bus()
            return nil
        end
        watching = handle
    end
    return bus
end

local function look(done)
    local connection = upower_bus()
    if not connection then
        telling = false
        return read(done)
    end
    upower.read(connection, function(ok, info, lost)
        telling = ok
        if ok then
            return done(info)
        end
        if lost then
            drop_bus() -- the next look asks for a new bus at once
        else
            retry_at = os.time() + RETRY
        end
        read(done)
    end)
end

local sleeping -- the timer before the sleep of a critical charge
local planned -- what the timer will do, "suspend" or "hibernate"
local slept = false -- the sleep was planned for this critical charge

local function cancel_sleep()
    if sleeping then
        sleeping:cancel()
        sleeping = nil
    end
    planned = nil
end

local arm

-- The moment of the sleep: looks at the charge again (the computer may have
-- been asleep or the charger connected since the plan), and sleeps when it
-- is still critical. When the shell does not start the sleep (another
-- program holds the keyboard, a logout is going on) it is tried again.
local function go_to_sleep(action)
    sleeping, planned = nil, nil
    look(function(info)
        show(info)
        if alert.level(info) ~= "critical" then
            return
        end
        if tiny.sleep(action) then
            -- the shell locks the screen and sleeps; if the computer is
            -- still critical when it is awake again, it is warned again
            sleeping = tiny.after(alert.AFTER * 1000, function()
                sleeping, slept, told = nil, false, nil
                update()
            end)
        else
            arm(action, alert.RETRY)
        end
    end)
end

function arm(action, seconds)
    cancel_sleep()
    planned = action
    sleeping = tiny.after(seconds * 1000, function() go_to_sleep(action) end)
end

-- At a critical charge the computer sleeps after a moment, if it is still on
-- the battery and the charge is still critical (the charger may come). It
-- is planned once for one critical charge; a change of the setting plans it
-- again. A computer that can't sleep only gets the warning. Gives the action
-- when it was planned now, so that the user is told.
local function plan_sleep(level)
    local action = alert.action(tiny.setting("critical"), level)
    if not action then
        slept = false
        cancel_sleep()
        return nil
    end
    if not tiny.can_sleep(action) then
        cancel_sleep()
        return nil
    end
    if planned == action or (slept and not planned) then
        return nil -- planned already, or done for this critical charge
    end
    slept = true
    arm(action, alert.GRACE)
    return action
end

-- Tells a low charge on the screen once, and again when it is lower
local function warn(info)
    local level = alert.level(info)
    local action = plan_sleep(level)
    if action or (tiny.setting("warn") and alert.worse(told, level)) then
        local content = alert.content(level, info, action)
        content.icon = level_icon(info)
        content.time = 6000
        tiny.osd(content)
    end
    told = level
end

local timer, timer_period
-- The pace of the looks: slow only while UPower answers and tells what changes
local function retime()
    local period = (telling and math.max(interval, SAFETY) or interval) * 1000
    if timer and period == timer_period then
        return
    end
    if timer then
        timer:cancel()
    end
    timer_period = period
    timer = tiny.every(period, function() update() end)
end

function update()
    look(function(info)
        show(info)
        warn(info)
        retime()
    end)
end

-- a new setting changes the text and the pace without a new start
tiny.on_config(function()
    interval = tiny.setting("interval")
    retime()
    update()
end)
retime()
update()
