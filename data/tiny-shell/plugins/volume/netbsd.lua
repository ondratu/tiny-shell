-- The sound of NetBSD: the program mixerctl (the controls of the card, from 0
-- to 255). The cards are listed by audiocfg, which also changes the one in use
-- when the user may (the administrator only, as a rule); mixerctl then has the
-- controls of that one. No program tells of changes.

local model = require("model")

local FULL = 255
local MAX_CONTROLS = 10
local OUTPUTS = {"outputs.master", "outputs.speaker", "outputs.hp", "outputs.headphones", "outputs.lineout",
    "outputs.dac", "inputs.dac"}
-- only what records: "inputs.mic" is how loud the microphone is played
local INPUTS = {"record", "record.volume", "record.record", "record.mic"}

-- the names that are not just written with a capital
local SOURCES = {cd = "CD", dac = "DAC"}

local netbsd = {name = "mixerctl"}

function netbsd.found()
    return tiny.which("mixerctl") ~= nil
end

-- The controls of `mixerctl -a -v` that have a volume
local function read_controls(output)
    local list, known, mutes = {}, {}, {}
    for _, line in ipairs(model.lines(output)) do
        local name, value = line:match("^([^=]+)=(%S*)")
        if name then
            local of = name:match("^(.*)%.mute$")
            if of then
                mutes[of] = value
            elseif line:find("%svolume") then
                local volumes = {}
                for number in value:gmatch("%d+") do
                    volumes[#volumes + 1] = math.min(FULL, tonumber(number)) / FULL
                end
                if #volumes > 0 then
                    local raw = {}
                    for i, volume in ipairs(volumes) do
                        raw[i] = math.floor(volume * FULL + 0.5)
                    end
                    known[name] = {name = name, volumes = volumes, raw = raw,
                        delta = tonumber(line:match("delta=(%d+)")) or 1}
                    list[#list + 1] = known[name]
                end
            end
        end
    end
    for name, control in pairs(known) do
        control.can_mute = mutes[name] ~= nil
        control.muted = mutes[name] == "on"
    end
    return list, known
end

local function device(control, kind, label)
    return {
        kind = kind, id = control.name, label = model.clean(label),
        volumes = control.volumes, muted = control.muted, can_mute = control.can_mute,
        raw = control.raw, delta = control.delta,
    }
end

-- "inputs.line" is how loud the line input is played, not recorded; the name
-- of the system is kept for the tooltip
local function other(control)
    local source = control.name:match("^inputs%.([^%.]+)$")
    if not source then
        return device(control, "control", control.name)
    end
    local out = device(control, "control",
        (SOURCES[source] or source:sub(1, 1):upper() .. source:sub(2)) .. " playback")
    out.tooltip = model.clean(control.name)
    return out
end

local function pick(known, names)
    for _, name in ipairs(names) do
        if known[name] then
            return known[name]
        end
    end
    return nil
end

-- The cards of `audiocfg list`: "0: [*] audio0 @ hdafg0: vendor 1af4 ..."
function netbsd.parse_cards(output)
    local list = {}
    for _, line in ipairs(model.lines(output)) do
        local number, mark, name = line:match("^(%d+):%s*%[(.)%]%s*(.*)$")
        if number then
            list[#list + 1] = {kind = "sink", id = number, label = model.clean(name), default = mark == "*",
                volumes = {}}
        end
    end
    return list
end

-- The state of the output of `mixerctl -a -v`
function netbsd.parse(output, cards)
    local list, known = read_controls(output)
    local state = {outputs = netbsd.parse_cards(cards or ""), inputs = {}, streams = {}, controls = {},
        can_select = false}
    state.can_select = #state.outputs > 1
    local main, input = pick(known, OUTPUTS), pick(known, INPUTS)
    if main then
        state.output = device(main, "sink", "Output")
        state.output.default = true
        for _, card in ipairs(state.outputs) do
            if card.default then
                state.output.label = card.label
            end
        end
    end
    if input then
        state.input = device(input, "source", "Recording")
        state.input.default = true
    end
    for _, control in ipairs(list) do
        if control ~= main and control ~= input and #state.controls < MAX_CONTROLS then
            state.controls[#state.controls + 1] = other(control)
        end
    end
    return state
end

function netbsd.read(done)
    model.run({"mixerctl", "-a", "-v"}, function(output, why)
        if not output then
            return done(nil, why)
        end
        model.run({"audiocfg", "list"}, function(cards)
            local state = netbsd.parse(output, cards)
            -- with more cards the list is kept: one without a volume may be
            -- the one in use, and another one must stay to be chosen
            if not state.output and not state.input and not state.can_select then
                return done(nil, "No sound card with a volume")
            end
            done(state)
        end)
    end)
end

function netbsd.quick(done)
    netbsd.read(function(state, why)
        done(state and state.output, why)
    end)
end

netbsd.master = netbsd.quick

function netbsd.set_default(dev, _, done)
    model.run({"audiocfg", "default", dev.id}, function(output)
        done(not output and "Only the administrator may change the device" or nil)
    end)
end

-- mixerctl ends with the status 0 also for a value that it does not take; what
-- it did it writes as "name: old -> new"
local function change(value, done)
    model.run({"mixerctl", "-w", value}, function(output, why)
        if output and output:find("->", 1, true) then
            return done(nil)
        end
        done(why or "mixerctl did not change it")
    end)
end

-- The card moves in steps of `delta` and cuts what is between them, so a change
-- is of one step at least
function netbsd.set_volume(dev, volumes, done)
    local raw = {}
    for i, volume in ipairs(volumes) do
        local to = math.floor(math.min(1, volume) * FULL + 0.5)
        local from = dev.raw and dev.raw[i]
        if from and dev.delta and to > from then
            to = math.min(FULL, math.max(to, from + dev.delta))
        elseif from and dev.delta and to < from then
            to = math.max(0, math.min(to, from - dev.delta))
        end
        raw[i] = to
    end
    dev.raw = raw
    local words = {}
    for i, value in ipairs(raw) do
        words[i] = string.format("%d", value)
    end
    change(dev.id .. "=" .. table.concat(words, ","), done)
end

function netbsd.set_mute(dev, muted, done)
    change(dev.id .. ".mute=" .. (muted and "on" or "off"), done)
end

return netbsd
