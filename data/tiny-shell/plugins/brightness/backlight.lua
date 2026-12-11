-- FreeBSD 13 and newer: backlight(8), on /dev/backlight/backlight0. It counts
-- in percent; the user needs the right to the device (the group video).

local model = require("model")

local backlight = {}

function backlight.found()
    return tiny.which("backlight") ~= nil
end

function backlight.read(done)
    model.run({"backlight", "-q"}, function(output, why)
        local level = model.parse_percent(output)
        if not level then
            return done(nil, output and "backlight found no backlight" or why)
        end
        done({level = level, unit = 0.01, name = "backlight0"})
    end)
end

function backlight.set(_, level, done)
    model.run({"backlight", tostring(model.percent(level))}, function(output, why)
        done(not output and why or nil)
    end)
end

return backlight
