-- What the plugin knows about the sound, and the rules that do not depend on
-- the system: the balance, the steps of the wheel, the icons.
--
-- A device is a table made by a backend (an output, an input, a program that
-- plays, or another control of the card):
--   kind = "sink" | "source" | "stream" | "control"
--   id = what the backend knows it by, label = its name for the user
--   volumes = {0..1, ...} one per channel (over 1 is amplified)
--   muted = true | false, can_mute = false when it has no switch
--   default = true for the output or input that is used
--
-- The state that a backend reads:
--   output, input = the devices in use, or nil
--   streams = the programs that play, controls = other controls
--   outputs, inputs = the devices to choose from
--   can_select = true when the backend can change the device in use

local model = {}

-- A name that a program chose: without the control characters
function model.clean(text)
    return text and (text:gsub("%c", " ")) or nil
end

function model.lines(text)
    local list = {}
    for line in ((text or "") .. "\n"):gmatch("(.-)\r?\n") do
        list[#list + 1] = line
    end
    return list
end

-- Runs a program; `done(output)`, or `done(nil, why)` when it did not work
function model.run(argv, done)
    local name = argv[1] == "env" and argv[3] or argv[1]
    tiny.exec(argv, function(result)
        if result.ok and not result.truncated then
            return done(result.stdout)
        end
        local why = " failed"
        if result.timed_out then
            why = " does not answer"
        elseif result.truncated then
            why = " says too much"
        end
        done(nil, name .. why)
    end, {timeout = 5000})
end

-- The level of a device: its loudest channel
function model.level(dev)
    local level = 0
    for _, volume in ipairs(dev.volumes) do
        level = math.max(level, volume)
    end
    return level
end

function model.percent(level)
    return math.floor(level * 100 + 0.5)
end

-- The balance of two channels: -1 only the left one, 0 both the same, 1 only
-- the right one; nil when it can't be told (other channels, or silence)
function model.balance(volumes)
    if #volumes ~= 2 then
        return nil
    end
    local left, right = volumes[1], volumes[2]
    if math.max(left, right) <= 0 then
        return nil
    end
    if left > right then
        return right / left - 1
    end
    return 1 - left / right
end

-- Two channels of a level and a balance: the balance makes one side weaker
function model.balanced(level, balance)
    return {level * (balance > 0 and 1 - balance or 1), level * (balance < 0 and 1 + balance or 1)}
end

-- The channels moved to a level, with their ratios kept; `balance` is what two
-- silent channels had before
function model.scaled(volumes, level, balance)
    local before = model.level({volumes = volumes})
    if before <= 0 and #volumes == 2 then
        return model.balanced(level, balance or 0)
    end
    local out = {}
    for i, volume in ipairs(volumes) do
        out[i] = before > 0 and volume * level / before or level
    end
    return out
end

-- All the channels at one level
function model.flat(volumes, level)
    local out = {}
    for i = 1, math.max(1, #volumes) do
        out[i] = level
    end
    return out
end

-- The level after `delta`: the wheel does not go over the full volume, and
-- what something else set higher is not cut by a step up
function model.step(level, delta)
    local to = level + delta
    if delta > 0 then
        to = math.max(level, math.min(1, to))
    else
        to = math.max(0, to)
    end
    return math.floor(to * 10000 + 0.5) / 10000
end

-- The icon of the output and the one that is drawn dimmed under it; without a
-- device (no sound) only the dimmed one
function model.icon(dev)
    if not dev then
        return nil, "audio-volume-muted"
    end
    local level = model.level(dev)
    if dev.muted or model.percent(level) == 0 then
        return "audio-volume-muted", nil
    elseif level < 0.34 then
        return "audio-volume-low", "audio-volume-high"
    elseif level < 0.67 then
        return "audio-volume-medium", "audio-volume-high"
    end
    return "audio-volume-high", nil
end

return model
