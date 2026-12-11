-- The icon of the panel, the on-screen display and the window, made from
-- what model.lua describes.

local model = require("model")

local view = {}

-- The button of the panel; `light` is nil without a backlight
function view.panel(light, options)
    if not light then
        return {under = model.ICON, text = ""}
    end
    local text = ""
    if options and options.percent then
        text = model.percent(light.level) .. "%"
    end
    return {icon = model.ICON, text = text}
end

-- The on-screen display; `why` says why there is no level
function view.osd(light, why)
    if not light then
        return {icon_under = model.ICON, text = why or "No backlight"}
    end
    return {icon = model.ICON, level = light.level, text = model.percent(light.level) .. "%"}
end

-- The window of a click: the slider of the screen, and what went wrong
function view.popup(light, reason, ui)
    local out = {icon = model.ICON, title = "Brightness"}
    if not light then
        out.subtitle = reason or "No backlight"
        return out
    end
    out.value = model.percent(light.level) .. "%"
    out.subtitle = ui.message or ""
    out.sections = {{faders = {{
        id = "screen", label = "Screen", tooltip = light.name,
        level = light.level,
        on_level = function(level) ui.on.level(level) end,
    }}}}
    return out
end

return view
