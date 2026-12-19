-- The warning of a low battery: when to tell and what. Nothing here shows
-- anything, so the tests look at the results.

local alert = {}

alert.LOW = 15      -- percent, where UPower does not give the level itself
alert.CRITICAL = 5

-- "low", "critical" or nil for an info of plugin.lua. The level that UPower
-- gives is believed, because it knows the time left too; without it the charge
-- decides. A computer on mains has no warning.
function alert.level(info)
    if not info or info.state ~= "discharging" then
        return nil
    end
    if info.warning then
        return info.warning >= 4 and "critical" or info.warning == 3 and "low" or nil
    end
    if info.percent <= alert.CRITICAL then
        return "critical"
    end
    return info.percent <= alert.LOW and "low" or nil
end

-- Whether the level is worse than the one that was told last: a warning is
-- shown once, and again when it gets worse. `last` is nil after the charger
-- was connected or the charge recovered.
function alert.worse(last, level)
    if not level then
        return false
    end
    return last == nil or (last == "low" and level == "critical")
end

alert.GRACE = 30 -- seconds between the warning and the sleep
alert.RETRY = 10 -- seconds until a sleep that did not start is tried again
alert.AFTER = 60 -- seconds after a sleep until a critical charge is warned of again

local verbs = {suspend = "suspends", hibernate = "hibernates"}

-- What to do at a critical level: "suspend", "hibernate" or nil. `choice` is
-- the setting; `level` the one of alert.level().
function alert.action(choice, level)
    if level == "critical" and verbs[choice] then
        return choice
    end
    return nil
end

-- What the display shows: {level, text} (the icon is the one of the panel).
-- `action` is what is going to happen when the charger is not connected.
function alert.content(level, info, action)
    local text = (level == "critical" and "Battery almost empty: " or "Battery low: ") .. info.percent .. " %"
    if action then
        text = text .. ", " .. verbs[action] .. " in " .. alert.GRACE .. " s"
    end
    return {level = info.percent / 100, text = text}
end

return alert
