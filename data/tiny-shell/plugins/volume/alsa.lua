-- The sound of ALSA without a sound server: the program amixer. Its controls
-- are the ones of the card; there are no programs that play and no choice of
-- the device.

local model = require("model")

local MAX_CONTROLS = 10

local alsa = {name = "amixer"}

function alsa.found()
    return tiny.which("amixer") ~= nil
end

local function has(capabilities, word)
    return capabilities:find(" " .. word .. " ", 1, true) ~= nil
end

-- The controls of the output of `amixer scontents`
local function read_controls(output)
    local list, control = {}, nil
    for _, line in ipairs(model.lines(output)) do
        local name, index = line:match("^Simple mixer control '(.*)',(%d+)")
        if name then
            control = {name = name, index = index, caps = " ", playback = {}, capture = {}}
            list[#list + 1] = control
        elseif control then
            local caps = line:match("^%s+Capabilities:(.*)")
            if caps then
                control.caps = caps .. " "
            elseif not line:find("channels:", 1, true) and not line:find("Limits:", 1, true) then
                local values = line:match("^%s+[^:]+:%s*(.+)$")
                if values then
                    local playback = values:match("Playback (.-)Capture") or values:match("Playback (.*)")
                    local capture = values:match("Capture (.*)")
                    if not playback and not capture then
                        playback = values -- one volume for both
                    end
                    for _, side in ipairs({{"playback", playback}, {"capture", capture}}) do
                        local part = side[2]
                        local percent = part and part:match("%[(%d+)%%%]")
                        if percent then
                            local channels = control[side[1]]
                            channels[#channels + 1] = tonumber(percent) / 100
                        end
                        if part and part:find("[off]", 1, true) then
                            control[side[1] .. "_off"] = true
                        end
                    end
                end
            end
        end
    end
    return list
end

local function device(control, side)
    local capture = side == "capture"
    local plain = not has(control.caps, "pvolume") and not has(control.caps, "cvolume")
    local label = control.name
    if control.index ~= "0" then
        label = label .. " " .. control.index
    end
    return {
        kind = "control", capture = capture,
        id = control.name .. "," .. control.index,
        side = not plain and side or nil,
        label = model.clean(label),
        volumes = control[side],
        muted = control[side .. "_off"] == true,
        can_mute = has(control.caps, capture and "cswitch" or "pswitch") or has(control.caps, "switch"),
    }
end

-- The first control of one of the names that has a volume on the side
local function pick(list, side, ...)
    for _, name in ipairs({...}) do
        for _, control in ipairs(list) do
            if control.name == name and #control[side] > 0 then
                return control
            end
        end
    end
    return nil
end

-- The state of the output of `amixer -M scontents`
function alsa.parse(output)
    local list = read_controls(output)
    local state = {outputs = {}, inputs = {}, streams = {}, controls = {}}
    local main = pick(list, "playback", "Master", "PCM", "Speaker", "Headphone")
    local input = pick(list, "capture", "Capture", "Mic")
    if main then
        state.output = device(main, "playback")
        state.output.kind, state.output.default = "sink", true
    end
    if input then
        -- not a "control": the same one may also have a volume of playback
        state.input = device(input, "capture")
        state.input.kind, state.input.label = "source", "Microphone"
    end
    for _, control in ipairs(list) do
        if control ~= main and #control.playback > 0 and #state.controls < MAX_CONTROLS then
            state.controls[#state.controls + 1] = device(control, "playback")
        end
    end
    return state
end

function alsa.read(done)
    model.run({"amixer", "-M", "scontents"}, function(output, why)
        if not output then
            return done(nil, why)
        end
        local state = alsa.parse(output)
        if not state.output and not state.input then
            return done(nil, "The sound card has no volume")
        end
        done(state)
    end)
end

-- `alsactl monitor` writes a line "node hw:0, #1 (...) VALUE" for a change of
-- the card; it is often in a directory that is not in PATH
function alsa.watch()
    return {tiny.which("alsactl") or "/usr/sbin/alsactl", "monitor"}, function(line)
        return line:find("^node ") ~= nil
    end
end

function alsa.quick(done)
    alsa.read(function(state, why)
        done(state and state.output, why)
    end)
end

alsa.master = alsa.quick

local function change(dev, value, done)
    local argv = {"amixer", "-M", "-q", "sset", dev.id}
    if dev.side then
        argv[#argv + 1] = dev.side
    end
    argv[#argv + 1] = value
    model.run(argv, function(output, why)
        done(not output and why or nil)
    end)
end

function alsa.set_volume(dev, volumes, done)
    local percent = {}
    for i, volume in ipairs(volumes) do
        percent[i] = model.percent(math.min(1, volume)) .. "%"
    end
    change(dev, table.concat(percent, ","), done)
end

function alsa.set_mute(dev, muted, done)
    if dev.capture then
        return change(dev, muted and "nocap" or "cap", done)
    end
    change(dev, muted and "mute" or "unmute", done)
end

return alsa
