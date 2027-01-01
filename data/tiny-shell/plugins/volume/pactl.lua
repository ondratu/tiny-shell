-- The sound through PulseAudio, also the one of PipeWire (pipewire-pulse): the
-- program pactl with its output in JSON.

local model = require("model")

local FULL = 65536 -- the number of pactl for 100 %

local pactl = {name = "pactl"}

function pactl.found()
    return tiny.which("pactl") ~= nil
end

-- The numbers must be written with a point, whatever the language of the user
-- is (LC_ALL wins over LC_NUMERIC), and the names of the devices in UTF-8
local function command(...)
    return {"env", "LC_ALL=C.UTF-8", "pactl", ...}
end

local function json(what, done)
    local argv = command("-f", "json")
    for word in what:gmatch("%S+") do
        argv[#argv + 1] = word
    end
    model.run(argv, function(output, why)
        if not output then
            return done(nil, why)
        end
        local value = tiny.json.decode(output)
        if type(value) ~= "table" then
            return done(nil, "pactl does not write JSON")
        end
        done(value)
    end)
end

local function text(value)
    return type(value) == "string" and value ~= "" and model.clean(value) or nil
end

-- The volume of every channel, in the order of the channel map
local function channels(item)
    local volume = type(item.volume) == "table" and item.volume or {}
    local names = {}
    for name in tostring(item.channel_map or ""):gmatch("[^,%s]+") do
        names[#names + 1] = name
    end
    if #names == 0 then
        for name in pairs(volume) do
            names[#names + 1] = name
        end
        table.sort(names)
    end
    local out = {}
    for _, name in ipairs(names) do
        local one = volume[name]
        if type(one) == "table" and type(one.value) == "number" then
            out[#out + 1] = one.value / FULL
        end
    end
    return out
end

-- True for a device with sockets of which none has something in it
local function unplugged(item)
    local ports = type(item.ports) == "table" and item.ports or {}
    for _, port in ipairs(ports) do
        if port.availability ~= "not available" then
            return false
        end
    end
    return #ports > 0
end

local function is_monitor(item)
    local of = item.monitor_source
    local properties = type(item.properties) == "table" and item.properties or {}
    return (type(of) == "string" and of ~= "" and of ~= "n/a")
        or properties["device.class"] == "monitor"
        or tostring(item.name):find("%.monitor$") ~= nil
end

-- The outputs or inputs, and the one in use
local function devices(list, kind, default)
    local all, used = {}, nil
    for _, item in ipairs(list or {}) do
        local volumes = channels(item)
        local is_default = item.name == default
        if #volumes > 0 and not (kind == "source" and is_monitor(item))
            and (is_default or not unplugged(item)) then
            local dev = {
                kind = kind, id = item.name, volumes = volumes,
                label = text(item.description) or item.name,
                muted = item.mute == true, default = is_default,
            }
            all[#all + 1] = dev
            if is_default then
                used = dev
            end
        end
    end
    return all, used
end

-- The state of the answers of `info` and of the lists
function pactl.parse(info, sinks, sources, inputs)
    local state = {streams = {}, controls = {}, can_select = true}
    state.outputs, state.output = devices(sinks, "sink", info.default_sink_name)
    state.inputs, state.input = devices(sources, "source", info.default_source_name)
    inputs = inputs and (inputs.sink_inputs or inputs) or {}
    for _, item in ipairs(inputs) do
        local volumes = channels(item)
        if #volumes > 0 and type(item.index) == "number" then
            local properties = type(item.properties) == "table" and item.properties or {}
            state.streams[#state.streams + 1] = {
                kind = "stream", id = string.format("%d", item.index), volumes = volumes,
                muted = item.mute == true,
                label = text(properties["application.name"]) or text(properties["media.name"]) or "Program",
            }
        end
    end
    return state
end

-- On FreeBSD the sound is often the one of the system, and asking pactl would
-- start a PulseAudio server that nobody wanted: it is asked only when one runs
local function when_served(done, run)
    if tiny.platform ~= "freebsd" then
        return run()
    end
    model.run({"pgrep", "-x", "pulseaudio|pipewire-pulse"}, function(output)
        if not output then
            return done(nil, "No PulseAudio server runs")
        end
        run()
    end)
end

local function ask_quick(done)
    json("info", function(info, why)
        if not info then
            return done(nil, why)
        end
        json("list sinks", function(sinks, problem)
            if not sinks then
                return done(nil, problem)
            end
            local _, used = devices(sinks, "sink", info.default_sink_name)
            done(used)
        end)
    end)
end

-- Only the output in use, for the icon
function pactl.quick(done)
    when_served(done, function() ask_quick(done) end)
end

-- `pactl subscribe` writes a line for every change: "Event 'change' on sink
-- #1". Also every run of pactl is one ("on client"), so only what the mixer
-- shows counts, or the plugin would answer itself for ever.
local SHOWN = {sink = true, source = true, ["sink-input"] = true, server = true, card = true}

function pactl.watch()
    -- LANGUAGE: a translated line would not be understood
    return {"env", "LC_ALL=C.UTF-8", "LANGUAGE=", "pactl", "subscribe"}, function(line)
        return SHOWN[line:match(" on ([%a-]+) #") or ""] == true
    end
end

function pactl.master(done)
    pactl.quick(done)
end

local function ask_all(done)
    json("info", function(info, why)
        if not info then
            return done(nil, why)
        end
        json("list sinks", function(sinks, problem)
            if not sinks then
                return done(nil, problem)
            end
            json("list sources", function(sources)
                json("list sink-inputs", function(inputs)
                    done(pactl.parse(info, sinks, sources, inputs))
                end)
            end)
        end)
    end)
end

function pactl.read(done)
    when_served(done, function() ask_all(done) end)
end

local function change(argv, done)
    model.run(argv, function(output, why)
        done(not output and why or nil)
    end)
end

local NOUN = {sink = "sink", source = "source", stream = "sink-input"}

function pactl.set_volume(dev, volumes, done)
    local argv = command("set-" .. NOUN[dev.kind] .. "-volume", dev.id)
    for _, volume in ipairs(volumes) do
        argv[#argv + 1] = tostring(math.floor(volume * FULL + 0.5))
    end
    change(argv, done)
end

function pactl.set_mute(dev, muted, done)
    change(command("set-" .. NOUN[dev.kind] .. "-mute", dev.id, muted and "1" or "0"), done)
end

-- The programs that play are moved to the new output: PulseAudio does not do
-- it by itself
function pactl.set_default(dev, state, done)
    change(command("set-default-" .. NOUN[dev.kind], dev.id), function(why)
        if why or dev.kind ~= "sink" then
            return done(why)
        end
        local streams, index = state.streams or {}, 0
        local function move()
            index = index + 1
            if index > #streams then
                return done(nil)
            end
            -- a program that does not let itself be moved stays where it is
            change(command("move-sink-input", streams[index].id, dev.id), move)
        end
        move()
    end)
end

return pactl
