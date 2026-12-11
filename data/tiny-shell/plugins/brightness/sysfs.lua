-- Linux: the backlight of the kernel, in /sys/class/backlight. Everybody may
-- read it, so it is read there without a program; only root may write it, so a
-- change asks logind (SetBrightness, which lets the user of the session do it:
-- by busctl of systemd or dbus-send, elogind has it too), brightnessctl
-- (which may have a rule of udev) or xbacklight (where the driver of X has the
-- backlight). The first one that works is kept.

local model = require("model")

local sysfs = {}

sysfs.SYS = "/sys/class/backlight/" -- a test points it elsewhere

-- Which backlight is the one of the screen when there are more: the one of the
-- firmware, then of the platform, then of the graphic card (as the kernel says)
local RANK = {firmware = 1, platform = 2, raw = 3}

local function number(path)
    return tonumber((tiny.read_file(path) or ""):match("%d+"))
end

local function names()
    return tiny.list_dir(sysfs.SYS) or {}
end

function sysfs.found()
    return #names() > 0
end

-- `type` is what the kernel says of each backlight: the names in the order
-- in which they are tried
function sysfs.order(types)
    local list = {}
    for at, one in ipairs(types) do
        list[at] = {name = one.name, rank = RANK[one.type] or 4, at = at}
    end
    table.sort(list, function(a, b)
        if a.rank ~= b.rank then
            return a.rank < b.rank
        end
        return a.at < b.at
    end)
    local out = {}
    for at, one in ipairs(list) do
        out[at] = one.name
    end
    return out
end

-- The first backlight that can be read
function sysfs.read(done)
    local list = {}
    for _, name in ipairs(names()) do
        local kind = (tiny.read_file(sysfs.SYS .. name .. "/type") or ""):match("%a+")
        list[#list + 1] = {name = name, type = kind}
    end
    for _, name in ipairs(sysfs.order(list)) do
        local dir = sysfs.SYS .. name .. "/"
        local now, max = number(dir .. "brightness"), number(dir .. "max_brightness")
        if now and max and max > 0 then
            return done({name = name, level = math.min(1, now / max), unit = 1 / max, max = max})
        end
    end
    done(nil, "the backlight can't be read")
end

local LOGIND = {"org.freedesktop.login1", "/org/freedesktop/login1/session/auto"}

-- The programs that may change it, in this order: argv for the name, the value
-- and the level; the ones that ask logind say so
sysfs.SETTERS = {
    {"busctl", logind = true, function(name, value)
        return {"busctl", "call", LOGIND[1], LOGIND[2], "org.freedesktop.login1.Session",
            "SetBrightness", "ssu", "backlight", name, value}
    end},
    {"dbus-send", logind = true, function(name, value)
        return {"dbus-send", "--system", "--print-reply", "--dest=" .. LOGIND[1], LOGIND[2],
            "org.freedesktop.login1.Session.SetBrightness", "string:backlight",
            "string:" .. name, "uint32:" .. value}
    end},
    {"brightnessctl", function(name, value)
        return {"brightnessctl", "-q", "-d", name, "set", value}
    end},
    {"xbacklight", function(_, _, level)
        return {"xbacklight", "-set", tostring(model.percent(level))}
    end},
}

local works = 1 -- the setter that worked last; it is tried first

-- `done(why)`: nil when it changed, else why not. A setter that fails gives
-- the turn to the next one (but logind is asked once); the reason is the one
-- of the first that failed, with a hint when brightnessctl is not there.
function sysfs.set(light, level, done)
    local value = tostring(math.floor(level * light.max + 0.5))
    local order = {works}
    for index = 1, #sysfs.SETTERS do
        if index ~= works then
            order[#order + 1] = index
        end
    end
    local at, first_why, asked_logind = 0, nil, false
    local function try()
        at = at + 1
        local index = order[at]
        if not index then
            local hint = "Install brightnessctl to change the brightness"
            if not first_why or tiny.which("brightnessctl") then
                return done(first_why or hint)
            end
            return done(first_why .. "; " .. hint:lower())
        end
        local setter = sysfs.SETTERS[index]
        if not tiny.which(setter[1]) or (setter.logind and asked_logind) then
            return try()
        end
        asked_logind = asked_logind or setter.logind or false
        model.run(setter[2](light.name, value, level), function(output, why)
            if not output then
                first_why = first_why or why
                return try()
            end
            works = index
            done(nil)
        end)
    end
    try()
end

return sysfs
