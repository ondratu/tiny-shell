-- What the plugin shows: the icon of the panel and the window of a click, made
-- from a state (see bluez.lua). Nothing here talks to the system, so the
-- tests look at the results.

local view = {}

local ON, OFF = "bluetooth-active", "bluetooth-disabled"

-- The icon of a device by the `Icon` that BlueZ gives; what the shell has
local ICONS = {
    ["audio-headset"] = "audio-headphones",
    ["audio-headphones"] = "audio-headphones",
    ["input-keyboard"] = "input-keyboard",
    ["input-mouse"] = "input-mouse",
    ["input-tablet"] = "input-touchpad",
}

view.NAME_LIMIT = 40  -- characters of the name of a device in the window

-- A name is the choice of the device: not too long for the window
function view.shorten(text, limit)
    local length = utf8.len(text)
    if length and length > limit then
        return text:sub(1, utf8.offset(text, limit + 1) - 1) .. "…"
    elseif not length and #text > limit then -- not UTF-8: by the bytes
        return text:sub(1, limit) .. "…"
    end
    return text
end

local function device_icon(device, has_icon)
    local name = ICONS[device.icon or ""]
    if name and has_icon(name) then
        return name
    end
    return ON
end

local function count_connected(state)
    local count = 0
    for _, device in ipairs(state.devices) do
        if device.connected then
            count = count + 1
        end
    end
    return count
end

-- The icon, the dimmed icon under it and the text of the panel; without a
-- state (nothing to show) only the dimmed icon
function view.panel(state, options)
    if not state then -- grey: the icon is only drawn dimmed
        return {under = ON, text = ""}
    end
    local count = count_connected(state)
    local text = (options and options.count and state.powered and count > 0) and tostring(count) or ""
    return {icon = state.powered and ON or OFF, text = text}
end

local function summary(state)
    if not state then
        return "Not Available"
    elseif not state.powered then
        return "Off"
    end
    local count = count_connected(state)
    if count == 0 then
        return "On"
    end
    return count == 1 and "1 device connected" or string.format("%d devices connected", count)
end

local function device_value(device)
    local parts = {}
    if device.connected then
        parts[1] = "Connected"
    end
    if device.battery then
        parts[#parts + 1] = string.format("%d %%", device.battery)
    end
    return table.concat(parts, " · ")
end

-- The window: the switch of the controller and its paired devices; a click on
-- a device connects it or disconnects it. `ui.busy` is true while a change
-- runs: nothing else is started then.
function view.popup(state, ui, has_icon)
    has_icon = has_icon or function() return true end
    local sections = {}
    if ui.message then
        sections[#sections + 1] = {rows = {{label = ui.message, id = "message"}}}
    end
    if state then
        sections[#sections + 1] = {rows = {{
            icon = state.powered and ON or OFF,
            label = state.powered and "Turn off" or "Turn on", id = "power",
            dim = ui.busy or nil,
            on_click = (not ui.busy) and function() ui.on.power(not state.powered) end or nil,
        }}}
    end
    if state and state.powered then
        local rows = {}
        for _, device in ipairs(state.devices) do
            rows[#rows + 1] = {
                icon = device_icon(device, has_icon), label = view.shorten(device.name, view.NAME_LIMIT),
                value = device_value(device), id = "device:" .. device.address,
                marked = device.connected or nil,
                dim = ui.busy or nil,
                on_click = (not ui.busy) and function() ui.on.toggle(device) end or nil,
            }
        end
        if #rows == 0 then
            rows[1] = {label = "No paired devices", dim = true}
        end
        sections[#sections + 1] = {heading = "Devices", rows = rows}
    end
    -- the devices around that are not paired, when the controller looks for them
    if state and state.powered and state.nearby then
        local rows = {}
        for _, device in ipairs(state.nearby) do
            rows[#rows + 1] = {
                icon = device_icon(device, has_icon), label = view.shorten(device.name, view.NAME_LIMIT),
                value = "Pair", id = "nearby:" .. device.address,
                dim = ui.busy or nil,
                on_click = (not ui.busy) and function() ui.on.pair(device) end or nil,
            }
        end
        if #rows == 0 then
            rows[1] = {label = state.discovering and "Looking for devices…" or "No new devices found", dim = true}
        end
        sections[#sections + 1] = {heading = "Nearby", rows = rows}
    end
    if not state then
        sections[#sections + 1] = {rows = {{label = ui.reason or "Bluetooth is not available", dim = true}}}
    end
    return {
        icon = state and (state.powered and ON or OFF) or ON,
        title = "Bluetooth", subtitle = summary(state),
        sections = sections,
    }
end

return view
