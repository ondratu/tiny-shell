-- The theme in the panel: an icon of the mode in use (the moon for dark, the
-- sun for light, a half circle for the style that follows the time of day) and
-- a click that changes to the next one. It changes the colors of the shell
-- and of the programs that follow it until the shell restarts; the style that
-- stays, and the times of the day for `auto`, are in `[theme]` (tiny-settings).

local model = require("model")

local button

local function show()
    button:set_icon(model.icon(tiny.theme_mode()))
end

button = tiny.panel.button{
    icon = model.icon(tiny.theme_mode()),
    on_click = function()
        tiny.set_theme(model.other(tiny.theme_mode(), tiny.setting("auto") == "yes"))
        show()
    end,
}

-- the style changed in tiny-settings or in the file
tiny.on_config(show)
