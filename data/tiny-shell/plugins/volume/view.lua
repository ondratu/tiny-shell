-- The icon of the panel, the on-screen display and the window with the mixer,
-- made from what model.lua describes.

local model = require("model")

local MAX_FADERS = 24
local MAX_ROWS = 40

local view = {}

-- The button of the panel; `dev` is the output in use, nil without sound
function view.panel(dev, options)
    local icon, under = model.icon(dev)
    local text = ""
    if dev and options and options.percent then
        text = model.percent(model.level(dev)) .. "%"
    end
    return {icon = icon, under = under, text = text}
end

function view.osd(dev)
    local icon, under = model.icon(dev)
    if not dev then
        return {icon_under = under, text = "No sound"}
    end
    return {
        icon = icon, icon_under = under,
        level = math.min(1, model.level(dev)),
        text = dev.muted and "Muted" or model.percent(model.level(dev)) .. "%",
    }
end

-- A column of the mixer. Only the output in use has the balance; the sliders
-- of the others move all the channels together
local function fader(dev, id, label, ui, balance)
    local out = {
        id = id, label = label, level = model.level(dev), muted = dev.muted,
        on_level = function(level) ui.on.level(dev, level) end,
        on_mute = dev.can_mute ~= false and function(muted) ui.on.mute(dev, muted) end or nil,
    }
    if dev.kind == "source" or dev.capture then
        out.icon = "audio-input-microphone"
    end
    if balance and #dev.volumes == 2 then
        out.balance = model.balance(dev.volumes) or ui.balance_of(dev) or 0
        out.on_balance = function(value) ui.on.balance(dev, value) end
    end
    return out
end

local function faders(list, prefix, ui)
    local out = {}
    for i = 1, math.min(MAX_FADERS, #list) do
        local dev = list[i]
        out[i] = fader(dev, prefix .. dev.id, dev.label, ui)
    end
    return out
end

local function device_rows(list, prefix, can_select, ui)
    local rows = {}
    for i = 1, math.min(MAX_ROWS, #list) do
        local dev = list[i]
        local usable = can_select and not dev.default
        rows[i] = {
            id = prefix .. dev.id, label = dev.label, value = dev.default and "✓" or "",
            on_click = usable and function() ui.on.select(dev) end or nil,
        }
    end
    return rows
end

-- The window: `state` is nil without sound, `reason` says why
function view.popup(state, reason, ui)
    local sections = {}
    if ui.message then
        sections[#sections + 1] = {rows = {{label = ui.message, id = "message"}}}
    end
    if not state then
        sections[#sections + 1] = {rows = {{label = reason or "Reading the mixer…", id = "reason"}}}
        return {icon = "audio-volume-muted", title = "Sound",
            subtitle = reason and "Not available" or "", sections = sections}
    end

    local main = {}
    if state.output then
        main[#main + 1] = fader(state.output, "output", "Output", ui, true)
    end
    if state.input then
        main[#main + 1] = fader(state.input, "input", "Microphone", ui)
    end
    if #main > 0 then
        sections[#sections + 1] = {faders = main}
    else
        sections[#sections + 1] = {rows = {{label = "No sound device", id = "none"}}}
    end
    if state.streams and #state.streams > 0 then
        sections[#sections + 1] = {heading = "Applications", faders = faders(state.streams, "app:", ui)}
    end
    if state.controls and #state.controls > 0 then
        sections[#sections + 1] = {heading = "Other controls", faders = faders(state.controls, "ctl:", ui)}
    end
    if state.outputs and #state.outputs > 0 then
        sections[#sections + 1] = {heading = "Output device",
            rows = device_rows(state.outputs, "out:", state.can_select, ui)}
    end
    if state.inputs and #state.inputs > 0 then
        sections[#sections + 1] = {heading = "Input device",
            rows = device_rows(state.inputs, "in:", state.can_select, ui)}
    end

    local out = state.output
    local icon, under = model.icon(out)
    local value = ""
    if out then
        value = out.muted and "Muted" or model.percent(model.level(out)) .. "%"
    end
    return {
        icon = icon or under, title = "Sound",
        subtitle = out and out.label or "No output",
        value = value, value_samples = {"100%", "Muted"}, sections = sections,
    }
end

return view
