-- The theme in the panel: an icon of the style in use (the moon for dark, the
-- sun for light) and a click that changes to the other one. It changes the
-- colors of the shell and of the programs that follow it until the shell
-- restarts; the style that stays is in `[theme] style` (tiny-settings).

local model = require("model")

local button

local function show()
    button:set_icon(model.icon(tiny.theme()))
end

button = tiny.panel.button{
    icon = model.icon(tiny.theme()),
    on_click = function()
        tiny.set_theme(model.other(tiny.theme()))
        show()
    end,
}

-- the style changed in tiny-settings or in the file
tiny.on_config(show)
