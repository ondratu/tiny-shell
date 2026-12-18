-- What the plugin shows: the icon of the panel and the window of a click, made
-- from a state (see udisks.lua). Nothing here talks to the system, so the
-- tests look at the results.

local view = {}

local ICON, EJECT = "drive-harddisk", "media-eject"

-- A name is the choice of the device: not too long for the window
function view.shorten(text, limit)
    local length = utf8.len(text)
    if length and length > limit then
        return text:sub(1, utf8.offset(text, limit + 1) - 1) .. "…"
    end
    return text
end

-- Whether there is anything to show: the icon is in the panel only then
function view.present(state)
    return state ~= nil and #state.drives > 0
end

local function summary(state)
    if not state then
        return "Not Available"
    end
    local count = #state.drives
    if count == 0 then
        return "Nothing plugged in"
    end
    return count == 1 and "1 device" or string.format("%d devices", count)
end

local function volume_value(volume)
    local parts = {}
    if volume.mount then
        parts[1] = "Mounted"
    end
    if volume.size_text then
        parts[#parts + 1] = volume.size_text
    end
    if volume.read_only then
        parts[#parts + 1] = "Read only"
    end
    return table.concat(parts, " · ")
end

-- The window: a section for every drive, with a row for every volume (a click
-- mounts it and opens its folder, or opens the folder when it is mounted) and a
-- row that removes the drive. `ui.busy` is true while a change runs: nothing
-- else is started then.
function view.popup(state, ui)
    local sections = {}
    if ui.message then
        sections[#sections + 1] = {rows = {{label = ui.message, id = "message"}}}
    end
    if state then
        for _, drive in ipairs(state.drives) do
            local rows = {}
            for _, volume in ipairs(drive.volumes) do
                rows[#rows + 1] = {
                    icon = ICON, label = view.shorten(volume.name, 40), value = volume_value(volume),
                    id = "volume:" .. volume.path, marked = volume.mount ~= nil or nil,
                    dim = ui.busy or nil,
                    on_click = (not ui.busy) and function() ui.on.volume(volume) end or nil,
                }
            end
            if drive.can_remove or drive.mounted then
                rows[#rows + 1] = {
                    icon = EJECT, label = "Safely remove", id = "remove:" .. drive.path,
                    dim = ui.busy or nil,
                    on_click = (not ui.busy) and function() ui.on.remove(drive) end or nil,
                }
            end
            sections[#sections + 1] = {heading = view.shorten(drive.name, 40), rows = rows}
        end
    end
    if not state or #state.drives == 0 then
        sections[#sections + 1] = {rows = {{label = ui.reason or "Nothing is plugged in", dim = true}}}
    end
    return {
        icon = ICON, title = "Removable media", subtitle = summary(state),
        sections = sections,
    }
end

view.ICON = ICON

return view
