-- Any system where the driver of X has the backlight of the screen (RandR):
-- xbacklight, of X.Org or of acpilight. It counts in percent.

local model = require("model")

local xbacklight = {}

function xbacklight.found()
    return tiny.which("xbacklight") ~= nil
end

-- `xbacklight -get`: the percent of every backlight, one a line; the first one
function xbacklight.parse(output)
    for _, line in ipairs(model.lines(output)) do
        local level = model.parse_percent(line)
        if level then
            return {level = level, unit = 0.01}
        end
    end
    return nil
end

function xbacklight.read(done)
    model.run({"xbacklight", "-get"}, function(output)
        local light = output and xbacklight.parse(output)
        if not light then
            return done(nil, "xbacklight found no backlight")
        end
        done(light)
    end)
end

function xbacklight.set(_, level, done)
    model.run({"xbacklight", "-set", tostring(model.percent(level))}, function(output, why)
        done(not output and why or nil)
    end)
end

return xbacklight
