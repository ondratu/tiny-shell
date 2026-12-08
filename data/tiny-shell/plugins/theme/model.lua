-- What does not depend on the shell: which icon says which style, and what a
-- click changes to. The moon is the dark style and the sun is the light one,
-- so the icon shows the style in use, not what the click would do.

local model = {}

local icons = {dark = "weather-clear-night", light = "weather-clear"}

-- the icon of a style; the dark one for a name that is not known
function model.icon(style)
    return icons[style] or icons.dark
end

-- the style that a click changes to
function model.other(style)
    return style == "light" and "dark" or "light"
end

return model
