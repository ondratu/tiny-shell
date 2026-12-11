-- NetBSD: the backlight of the ACPI video output, the sysctl
-- hw.acpi.acpiout<N>.brightness. It counts in percent; reading is open to
-- everybody, changing it only to root.

local model = require("model")

local acpiout = {}

local function program()
    return model.program("sysctl", "/sbin/sysctl")
end

function acpiout.found()
    return true -- in the base system
end

-- `sysctl hw.acpi`: the first output that has a brightness
function acpiout.parse(output)
    for _, line in ipairs(model.lines(output)) do
        local name, value = line:match("^hw%.acpi%.(acpiout%d+)%.brightness%s*=%s*(%d+)")
        if name then
            return {level = model.parse_percent(value), unit = 0.01, name = name}
        end
    end
    return nil
end

function acpiout.read(done)
    model.run({program(), "hw.acpi"}, function(output, why)
        local light = output and acpiout.parse(output)
        if not light then
            return done(nil, output and "No ACPI backlight was found" or why)
        end
        done(light)
    end)
end

function acpiout.set(light, level, done)
    local key = "hw.acpi." .. light.name .. ".brightness=" .. model.percent(level)
    model.run({program(), "-w", key}, function(output, why)
        done(not output and why or nil)
    end)
end

return acpiout
