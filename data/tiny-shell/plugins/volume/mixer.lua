-- The sound of FreeBSD (OSS): the program mixer. The volumes are the ones of
-- the card in use; another card can be chosen when the user may change the
-- default one of the system.

local model = require("model")

local MAX_CONTROLS = 10

local mixer = {name = "mixer"}

function mixer.found()
    return tiny.which("mixer") ~= nil
end

-- The cards of `mixer -a`, each with its controls
local function read_cards(output)
    local cards, card = {}, nil
    for _, line in ipairs(model.lines(output)) do
        local name, rest = line:match("^(pcm%d+):mixer:%s*(.*)$")
        if name then
            local description, flags = rest:match("^<(.*)>(.*)$")
            card = {
                name = name, label = model.clean(description) or name,
                plays = (flags or rest):find("play", 1, true) ~= nil,
                default = (flags or rest):find("(default)", 1, true) ~= nil,
                controls = {},
            }
            cards[#cards + 1] = card
        elseif card then
            local control, left, right, words = line:match("^%s+([%w_]+)%s*=%s*([%d%.]+):([%d%.]+)(.*)$")
            if control then
                card.controls[#card.controls + 1] = {
                    name = control, volumes = {tonumber(left) or 0, tonumber(right) or 0},
                    muted = (" " .. words .. " "):find("%smute%s") ~= nil,
                }
            end
        end
    end
    return cards
end

local function device(card, control, kind)
    return {
        kind = kind, id = card.name .. "." .. control.name, label = control.name,
        card = card.name, control = control.name,
        volumes = control.volumes, muted = control.muted,
    }
end

local function pick(card, ...)
    for _, name in ipairs({...}) do
        for _, control in ipairs(card.controls) do
            if control.name == name then
                return control
            end
        end
    end
    return nil
end

-- The state of the output of `mixer -a`
function mixer.parse(output)
    local cards = read_cards(output)
    local state = {outputs = {}, inputs = {}, streams = {}, controls = {}, can_select = true}
    local used = cards[1]
    for _, card in ipairs(cards) do
        if card.default then
            used = card
        end
    end
    for _, card in ipairs(cards) do
        if card.plays then
            state.outputs[#state.outputs + 1] = {
                kind = "sink", id = card.name, label = card.label, default = card == used, volumes = {},
            }
        end
    end
    if not used then
        return state
    end
    local main = pick(used, "vol", "pcm")
    -- "mic" is how loud the microphone is played, not what is recorded
    local input = pick(used, "rec")
    if main then
        state.output = device(used, main, "sink")
        state.output.label, state.output.default = used.label, true
    end
    if input then
        state.input = device(used, input, "source")
        state.input.label = "Recording"
    end
    for _, control in ipairs(used.controls) do
        if control ~= main and control ~= input and #state.controls < MAX_CONTROLS then
            state.controls[#state.controls + 1] = device(used, control, "control")
        end
    end
    return state
end

function mixer.read(done)
    model.run({"mixer", "-a"}, function(output, why)
        if not output then
            return done(nil, why)
        end
        local state = mixer.parse(output)
        if not state.output and not state.input then
            return done(nil, "No sound card with a mixer")
        end
        done(state)
    end)
end

function mixer.quick(done)
    mixer.read(function(state, why)
        done(state and state.output, why)
    end)
end

mixer.master = mixer.quick

-- mixer ends with the status 0 also when it could not change anything; what it
-- did it writes as "name: old -> new"
local function run_change(argv, done, why_not)
    model.run(argv, function(output, why)
        if output and output:find("->", 1, true) then
            return done(nil)
        end
        done(why_not or why or "mixer did not change it")
    end)
end

local function change(dev, value, done)
    local unit = dev.card:match("%d+")
    run_change({"env", "LC_NUMERIC=C", "mixer", "-f", "/dev/mixer" .. unit, dev.control .. "." .. value}, done)
end

function mixer.set_volume(dev, volumes, done)
    local left = math.min(1, volumes[1])
    local right = math.min(1, volumes[2] or volumes[1])
    change(dev, string.format("volume=%.2f:%.2f", left, right), done)
end

function mixer.set_mute(dev, muted, done)
    change(dev, muted and "mute=on" or "mute=off", done)
end

function mixer.set_default(dev, _, done)
    run_change({"mixer", "-d", dev.id}, done, "Only the administrator may change the device")
end

return mixer
