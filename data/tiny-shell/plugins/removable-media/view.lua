-- What the plugin shows: the menu of the icon of a drive, made from the state
-- (see udisks.lua). Nothing here talks to the system, so the tests look at the
-- results.

local view = {}

local ICON = "drive-removable-media"

-- A name is the choice of the device: not too long for the menu
function view.shorten(text, limit)
    local length = utf8.len(text)
    if length and length > limit then
        return text:sub(1, utf8.offset(text, limit + 1) - 1) .. "…"
    end
    return text
end

-- Whether there is anything to show: there is an icon for every drive
function view.present(state)
    return state ~= nil and #state.drives > 0
end

-- What is known of a volume: "8 GB · Mounted · Read only"
function view.volume_value(volume)
    local parts = {}
    if volume.size_text then
        parts[1] = volume.size_text
    end
    if volume.mount then
        parts[#parts + 1] = "Mounted"
    end
    if volume.read_only then
        parts[#parts + 1] = "Read only"
    end
    return table.concat(parts, " · ")
end

-- The menu of the right button on the icon of a drive: its name and what is
-- known of the volume, "Open" (a drive with several volumes has one line for
-- each, with its name), and "Eject" when the drive can be switched off or
-- ejected, else "Unmount" while something is mounted. The lines that only tell
-- something have no `on_click`.
function view.menu(drive, actions)
    local items = {{text = view.shorten(drive.name, 40)}}
    local volumes = drive.volumes
    if #volumes == 1 then
        local volume = volumes[1]
        local value = view.volume_value(volume)
        items[#items + 1] = {text = view.shorten(volume.name, 28) .. (value ~= "" and " · " .. value or "")}
        items[#items + 1] = {text = "Open", on_click = function() actions.open(volume) end}
    else
        for _, volume in ipairs(volumes) do
            local value = view.volume_value(volume)
            items[#items + 1] = {
                text = "Open " .. view.shorten(volume.name, 28) .. (value ~= "" and " · " .. value or ""),
                on_click = function() actions.open(volume) end,
            }
        end
    end
    if drive.can_remove or drive.mounted then
        items[#items + 1] = {
            text = drive.can_remove and "Eject" or "Unmount",
            on_click = function() actions.remove(drive) end,
        }
    end
    return items
end

-- What the icon of a drive shows
function view.look(drive, actions)
    return {
        icon = ICON, title = view.shorten(drive.name, 40), marked = drive.mounted,
        menu = view.menu(drive, actions),
    }
end

view.ICON = ICON

return view
