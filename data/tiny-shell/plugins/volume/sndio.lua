-- The sound of OpenBSD (sndio): the program sndioctl. The output, the
-- microphone, the programs that play and the choice of the device where sndiod
-- has more of them.

local model = require("model")

local MAX_CONTROLS = 10

local sndio = {name = "sndioctl"}

function sndio.found()
    return tiny.which("sndioctl") ~= nil
end

-- The controls of `sndioctl -v` in the order of their first line:
-- "output[0].level=0.500", "app/mpv0.level=1.000", "output.mute=1"
local function read_controls(output)
    local list, known = {}, {}
    for _, line in ipairs(model.lines(output)) do
        local left, value = line:match("^([^=]+)=(.*)$")
        local node, func = (left or ""):match("^(.*)%.([%a_]+)$")
        if node then
            local name, unit = node:match("^(.-)%[(%d+)%]$")
            name = name or node
            local control = known[name]
            if not control then
                control = {name = name, levels = {}, units = {}}
                known[name] = control
                list[#list + 1] = control
            end
            local number = tonumber((value:gsub("%(.*", "")))
            if func == "level" and number then
                control.levels[#control.levels + 1] = number
                control.units[#control.units + 1] = unit or false
            elseif func == "mute" and number then
                control.can_mute = true
                -- muted when every channel is
                control.muted = control.muted ~= false and number ~= 0
            elseif func == "device" then
                control.device = value
            end
        end
    end
    return list, known
end

local function device(control, kind, label)
    return {
        kind = kind, id = control.name, label = model.clean(label),
        volumes = control.levels, units = control.units,
        muted = control.muted == true, can_mute = control.can_mute == true,
    }
end

-- "0(azalia0),1(USB)" -> the numbers and the names of the choices; one may
-- have no name
function sndio.parse_choices(output)
    local list = {}
    local rest = output:match("server%.device=([^\n]*)") or ""
    while true do
        local number = rest:match("^[^,%(]+")
        if not number then
            return list
        end
        rest = rest:sub(#number + 1)
        local name = rest:match("^%b()")
        rest = rest:sub(name and #name + 1 or 1):gsub("^,", "")
        list[#list + 1] = {id = number, label = name and model.clean(name:sub(2, -2)) or "Device " .. number}
    end
end

-- The state of the output of `sndioctl -v`; `choices` is the one of
-- `sndioctl -i server.device`
function sndio.parse(output, choices)
    local list, known = read_controls(output)
    local state = {outputs = {}, inputs = {}, streams = {}, controls = {}, can_select = true}
    local main, input = known.output, known.input
    if main and #main.levels > 0 then
        state.output = device(main, "sink", "Output")
        state.output.default = true
    end
    if input and #input.levels > 0 then
        state.input = device(input, "source", "Microphone")
        state.input.default = true
    end
    for _, control in ipairs(list) do
        local app = control.name:match("^app/(.*)$")
        if #control.levels > 0 and control ~= main and control ~= input then
            if app then
                state.streams[#state.streams + 1] = device(control, "stream", app)
            elseif #state.controls < MAX_CONTROLS then
                state.controls[#state.controls + 1] = device(control, "control", control.name)
            end
        end
    end
    local used = known.server and known.server.device and known.server.device:match("^[^,%(]+")
    for _, choice in ipairs(sndio.parse_choices(choices or "")) do
        local is_used = choice.id == used
        state.outputs[#state.outputs + 1] = {
            kind = "sink", id = choice.id, label = choice.label, default = is_used, volumes = {},
        }
        if is_used and state.output then
            state.output.label = choice.label
        end
    end
    return state
end

function sndio.read(done)
    model.run({"sndioctl", "-v"}, function(output, why)
        if not output then
            -- sndioctl says it on the error output: there is no device
            return done(nil, why)
        end
        local function finish(choices)
            local state = sndio.parse(output, choices)
            if not state.output and not state.input then
                return done(nil, "No sound device with a volume")
            end
            done(state)
        end
        if not output:find("server.device=", 1, true) then
            return finish(nil)
        end
        model.run({"sndioctl", "-i", "server.device"}, finish)
    end)
end

-- `sndioctl -m` writes the controls and then a line for every change
function sndio.watch()
    return {"sndioctl", "-v", "-m"}, function(line)
        return line:find("=", 1, true) ~= nil
    end
end

function sndio.quick(done)
    sndio.read(function(state, why)
        done(state and state.output, why)
    end)
end

sndio.master = sndio.quick

local function change(argv, done)
    model.run(argv, function(output, why)
        done(not output and why or nil)
    end)
end

function sndio.set_volume(dev, volumes, done)
    local argv = {"env", "LC_NUMERIC=C", "sndioctl", "-q"}
    local same = true
    for _, volume in ipairs(volumes) do
        same = same and volume == volumes[1]
    end
    if same then
        argv[#argv + 1] = string.format("%s.level=%.3f", dev.id, math.min(1, volumes[1]))
    else
        for i, volume in ipairs(volumes) do
            argv[#argv + 1] = string.format("%s[%s].level=%.3f", dev.id, dev.units[i] or i - 1,
                math.min(1, volume))
        end
    end
    change(argv, done)
end

function sndio.set_mute(dev, muted, done)
    change({"sndioctl", "-q", dev.id .. ".mute=" .. (muted and "1" or "0")}, done)
end

function sndio.set_default(dev, _, done)
    change({"sndioctl", "-q", "server.device=" .. dev.id}, done)
end

return sndio
