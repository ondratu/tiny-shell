-- Linux: brightnessctl, which may change the backlight without root (by
-- logind or a rule of udev). The level is read from /sys while the name of the
-- backlight is known, so the checks do not start a program.

local model = require("model")

local brightnessctl = {}

brightnessctl.SYS = "/sys/class/backlight/" -- a test points it elsewhere

local known -- the name of the backlight that was read

function brightnessctl.found()
    return tiny.which("brightnessctl") ~= nil
end

local function light_of(name, now, max)
    if not now or not max or max <= 0 then
        return nil
    end
    return {name = name, level = math.min(1, now / max), unit = 1 / max, max = max}
end

-- `brightnessctl -m -c backlight info`: device,class,current,percent,max
function brightnessctl.parse(output)
    for _, line in ipairs(model.lines(output)) do
        local name, class, now, max = line:match("^([^,]+),([^,]+),(%d+),[^,]*,(%d+)$")
        if name and class == "backlight" then
            local light = light_of(name, tonumber(now), tonumber(max))
            if light then
                return light
            end
        end
    end
    return nil
end

local function read_sys(name)
    local dir = brightnessctl.SYS .. name .. "/"
    return light_of(name, tonumber(tiny.read_file(dir .. "brightness") or ""),
        tonumber(tiny.read_file(dir .. "max_brightness") or ""))
end

function brightnessctl.read(done)
    local light = known and read_sys(known)
    if light then
        return done(light)
    end
    model.run({"brightnessctl", "-m", "-c", "backlight", "info"}, function(output)
        light = output and brightnessctl.parse(output)
        if not light then
            known = nil
            return done(nil, "brightnessctl found no backlight")
        end
        known = light.name
        done(light)
    end)
end

function brightnessctl.set(light, level, done)
    local value = math.floor(level * light.max + 0.5)
    model.run({"brightnessctl", "-q", "-d", light.name, "set", tostring(value)}, function(output, why)
        done(not output and why or nil)
    end)
end

return brightnessctl
