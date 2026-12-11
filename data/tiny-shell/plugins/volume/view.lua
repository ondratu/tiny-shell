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

-- The on-screen display of the microphone; `dev` is the input in use, nil
-- without one
function view.mic_osd(dev)
    if not dev then
        return {icon_under = "audio-input-microphone", text = "No microphone"}
    end
    if dev.muted then
        return {icon_under = "audio-input-microphone", text = "Microphone off"}
    end
    return {icon = "audio-input-microphone", text = "Microphone on"}
end

-- A column of the mixer. Only the output in use has the balance; the sliders
-- of the others move all the channels together
local function fader(dev, id, label, ui, balance)
    local out = {
        id = id, label = label, tooltip = dev.tooltip or dev.label,
        level = model.level(dev), muted = dev.muted,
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

local function faders(list, prefix, ui, limit)
    local out = {}
    for i = 1, math.min(limit or MAX_FADERS, #list) do
        local dev = list[i]
        out[i] = fader(dev, prefix .. dev.id, dev.label, ui)
    end
    return out
end

-- The devices, the one in use marked; a click on it only closes the list, a
-- click on another one chooses it where the system can
local function device_rows(list, kind, can_select, ui)
    local rows = {}
    for i = 1, math.min(MAX_ROWS, #list) do
        local dev = list[i]
        local click
        if dev.default then
            click = function() ui.on.choose(kind) end
        elseif can_select then
            click = function() ui.on.select(dev) end
        end
        rows[i] = {id = kind .. ":" .. dev.id, label = dev.label,
            marked = dev.default == true, on_click = click}
    end
    return rows
end

local function more_than_one(list)
    return list ~= nil and #list > 1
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

    -- the name of the output and of the microphone opens the list of devices
    local function choosable(out, kind, list)
        if more_than_one(list) then
            out.on_label = function() ui.on.choose(kind) end
        end
        return out
    end
    local main = {}
    if state.output then
        main[#main + 1] = choosable(fader(state.output, "output", "Output", ui, true),
            "output", state.outputs)
    end
    if state.input then
        main[#main + 1] = choosable(fader(state.input, "input", "Microphone", ui),
            "input", state.inputs)
    end
    -- the other controls of the card stand beside them, after a line
    local controls = state.controls or {}
    local beside = #main > 0
    if beside then
        for i, out in ipairs(faders(controls, "ctl:", ui, MAX_FADERS - #main)) do
            out.divider = i == 1 or nil
            main[#main + 1] = out
        end
    end
    if #main > 0 then
        sections[#sections + 1] = {faders = main}
    else
        sections[#sections + 1] = {rows = {{label = "No sound device", id = "none"}}}
    end
    -- the list that is open; without a device in use there is no name to click,
    -- so it is shown by itself
    for _, one in ipairs({
        {kind = "output", heading = "Output device", list = state.outputs, used = state.output},
        {kind = "input", heading = "Input device", list = state.inputs, used = state.input},
    }) do
        local lost = not one.used and #(one.list or {}) > 0
        if lost or ui.chooser == one.kind and more_than_one(one.list) then
            sections[#sections + 1] = {heading = one.heading,
                rows = device_rows(one.list, one.kind, state.can_select, ui)}
        end
    end
    if state.streams and #state.streams > 0 then
        sections[#sections + 1] = {heading = "Applications", faders = faders(state.streams, "app:", ui)}
    end
    if not beside and #controls > 0 then
        sections[#sections + 1] = {heading = "Other controls", faders = faders(controls, "ctl:", ui)}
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
