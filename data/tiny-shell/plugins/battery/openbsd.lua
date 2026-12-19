-- The reader of OpenBSD: apm prints "Battery state: high, 85% remaining, ..."
-- and "AC adapter state: connected". A computer without a battery says
-- "Battery state: absent, 0% remaining", which is no battery, not an empty one.

local M = {}

-- The text of `apm` -> {percent, state} or nil without a battery. The state:
-- charging or full (on mains) or discharging.
function M.parse(text)
    local battery = text:match("Battery state:%s*([^,\n]+)")
    local percent = tonumber(text:match("(%d+)%% remaining"))
    if not battery or not percent or battery:find("absent", 1, true) then
        return nil
    end
    local state = "discharging"
    if text:find("AC adapter state: connected", 1, true) then
        state = percent >= 100 and "full" or "charging"
    end
    return {percent = percent, state = state}
end

return M
