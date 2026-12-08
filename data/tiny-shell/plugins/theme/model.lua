-- What does not depend on the shell: which icon says which mode, and what a
-- click changes to. The moon is the dark style, the sun is the light one and
-- the half circle is the style that follows the time of day, so the icon shows
-- the mode in use, not what the click would do.

local model = {}

local icons = {
    dark = "weather-clear-night",
    light = "weather-clear",
    auto = "theme-auto",
}

-- the icon of a mode ("dark", "light" or "auto"); the dark one for a name that
-- is not known
function model.icon(mode)
    return icons[mode] or icons.dark
end

-- the mode that a click changes to. With `auto` on the click goes through the
-- dark, the light and the automatic one; without it, between the first two.
function model.other(mode, auto)
    if auto then
        if mode == "dark" then
            return "light"
        elseif mode == "light" then
            return "auto"
        end
        return "dark"
    end
    return mode == "light" and "dark" or "light"
end

return model
