-- OpenBSD: the brightness of the console display, `display.brightness` of
-- wsconsctl. It counts in percent; the user needs the right to /dev/ttyC0.

local model = require("model")

local wsconsctl = {}

local function program()
    return model.program("wsconsctl", "/sbin/wsconsctl")
end

function wsconsctl.found()
    return true -- in the base system
end

-- `display.brightness=50.00%`
function wsconsctl.parse(output)
    for _, line in ipairs(model.lines(output)) do
        local value = line:match("^display%.brightness=(.*)$")
        local level = value and model.parse_percent(value)
        if level then
            return {level = level, unit = 0.01, name = "display"}
        end
    end
    return nil
end

function wsconsctl.read(done)
    model.run({program(), "display.brightness"}, function(output, why)
        local light = output and wsconsctl.parse(output)
        if not light then
            return done(nil, output and "The display has no backlight" or why)
        end
        done(light)
    end)
end

function wsconsctl.set(_, level, done)
    model.run({program(), "display.brightness=" .. model.percent(level)}, function(output, why)
        done(not output and why or nil)
    end)
end

return wsconsctl
