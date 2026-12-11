-- What the plugin knows about the brightness, and the rules that do not
-- depend on the system: the steps, the text and the icon.
--
-- A backend reads a backlight into a table:
--   level = 0..1, the brightness now
--   unit = the smallest step that the system has (1 / the number of its
--          levels; 0.01 when it counts in percent)
--   name = what the system calls it, or nil

local model = {}

-- The keys and the wheel stop here: a screen that is black can't be seen to
-- make it bright again
model.LOWEST = 0.01

model.ICON = "display-brightness"

function model.lines(text)
    local list = {}
    for line in ((text or "") .. "\n"):gmatch("(.-)\r?\n") do
        list[#list + 1] = line
    end
    return list
end

-- Runs a program; `done(output)`, or `done(nil, why)` when it did not work
function model.run(argv, done)
    local name = argv[1]:match("[^/]+$")
    tiny.exec(argv, function(result)
        if result.ok and not result.truncated then
            return done(result.stdout)
        end
        local why = " failed"
        if result.timed_out then
            why = " does not answer"
        elseif result.error then
            why = " can't be started"
        end
        done(nil, name .. why)
    end, {timeout = 5000})
end

-- The program in the PATH, or where the system keeps it (/sbin is not in the
-- PATH of every user)
function model.program(name, where)
    return tiny.which(name) or where
end

function model.percent(level)
    return math.floor(level * 100 + 0.5)
end

-- A number of percent in the text ("50", "50.00%", "brightness: 50") as a
-- level, or nil
function model.parse_percent(text)
    local number = tonumber((text or ""):match("(%d+%.?%d*)"))
    if not number then
        return nil
    end
    return math.max(0, math.min(1, number / 100))
end

-- The level after `delta`, on the levels that the system has: a step moves by
-- a level at least, does not go over the full brightness, and stops at the
-- lowest one that is not dark (unless it is lower already)
function model.step(level, delta, unit)
    unit = unit or 0.01
    local to = math.floor((level + delta) / unit + 0.5) * unit
    if delta > 0 and to <= level then
        to = level + unit
    elseif delta < 0 and to >= level then
        to = level - unit
    end
    if delta < 0 then
        to = math.max(math.min(level, math.max(model.LOWEST, unit)), to)
    end
    to = math.max(0, math.min(1, to))
    return math.floor(to * 10000 + 0.5) / 10000
end

return model
