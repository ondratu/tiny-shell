-- The sound through PipeWire without its PulseAudio side: wpctl (WirePlumber)
-- for the icon, the mute and the choice of the device, pw-dump for the whole
-- mixer, and pw-cli for the volumes, which it sets channel by channel.

local model = require("model")

local NODE = "PipeWire:Interface:Node"
local DEVICE = "PipeWire:Interface:Device"
local METADATA = "PipeWire:Interface:Metadata"

local wp = {name = "wpctl"}

function wp.found()
    return tiny.which("wpctl") ~= nil and tiny.which("pw-dump") ~= nil and tiny.which("pw-cli") ~= nil
end

-- "Volume: 0.38 [MUTED]" (with a comma in some languages)
function wp.parse_volume(output)
    local number = output:match("Volume:%s*([%d%.,]+)")
    local volume = number and tonumber((number:gsub(",", ".")))
    if not volume then
        return nil
    end
    return {kind = "sink", id = "@DEFAULT_AUDIO_SINK@", volumes = {volume},
        label = "Output", muted = output:find("[MUTED]", 1, true) ~= nil, default = true}
end

local function text(value)
    return type(value) == "string" and value ~= "" and model.clean(value) or nil
end

local function first_with_volumes(list)
    for _, one in ipairs(list or {}) do
        if type(one.channelVolumes) == "table" then
            return one
        end
    end
    return nil
end

-- PipeWire keeps the cube of what the sliders show
local function levels(linear)
    local out = {}
    for i, volume in ipairs(linear) do
        out[i] = type(volume) == "number" and math.max(0, volume) ^ (1 / 3) or 0
    end
    return out
end

-- The route of the card that a node plays through, and whether the node can be
-- used: a card with routes has none for a socket with nothing in it
local function route_of(devices, props, direction)
    local card = devices[props["device.id"] or false]
    local routes = card and card.params and card.params.Route
    if not routes or #routes == 0 then
        return nil, true
    end
    for _, route in ipairs(routes) do
        if route.device == props["card.profile.device"] and route.direction == direction then
            return route, route.available ~= "no"
        end
    end
    return nil, false
end

local function node_device(object, kind, devices, defaults)
    local info = object.info
    local props = info.props
    local volume = first_with_volumes(info.params and info.params.Props)
    local route, usable
    if kind ~= "stream" then
        route, usable = route_of(devices, props, kind == "sink" and "Output" or "Input")
        if route and route.props and type(route.props.channelVolumes) == "table" then
            volume = route.props
        end
    end
    if not volume then
        return nil
    end
    local is_default = kind ~= "stream" and props["node.name"] == defaults[kind]
    if kind ~= "stream" and not usable and not is_default then
        return nil
    end
    return {
        kind = kind, id = string.format("%d", object.id), volumes = levels(volume.channelVolumes),
        muted = volume.mute == true, default = is_default,
        label = kind == "stream"
            and (text(props["application.name"]) or text(props["node.name"]) or "Program")
            or (text(props["node.description"]) or text(props["node.nick"]) or text(props["node.name"]) or "Device"),
        route = route and {card = props["device.id"], index = route.index, device = route.device} or nil,
    }
end

local CLASSES = {["Audio/Sink"] = "sink", ["Audio/Source"] = "source", ["Stream/Output/Audio"] = "stream"}

-- The state of the objects that pw-dump wrote
function wp.parse(objects)
    local devices, nodes, defaults = {}, {}, {}
    for _, object in ipairs(objects) do
        if object.type == DEVICE and object.info then
            devices[object.id] = object.info
        elseif object.type == NODE and object.info and object.info.props then
            nodes[#nodes + 1] = object
        elseif object.type == METADATA and object.props and object.props["metadata.name"] == "default" then
            for _, entry in ipairs(object.metadata or {}) do
                local name = type(entry.value) == "table" and entry.value.name
                if entry.key == "default.audio.sink" then
                    defaults.sink = name
                elseif entry.key == "default.audio.source" then
                    defaults.source = name
                end
            end
        end
    end
    table.sort(nodes, function(a, b) return a.id < b.id end)
    local state = {outputs = {}, inputs = {}, streams = {}, controls = {}, can_select = true}
    local lists = {sink = state.outputs, source = state.inputs, stream = state.streams}
    for _, object in ipairs(nodes) do
        local kind = CLASSES[object.info.props["media.class"]]
        local dev = kind and node_device(object, kind, devices, defaults)
        if dev then
            lists[kind][#lists[kind] + 1] = dev
            if dev.default then
                state[kind == "sink" and "output" or "input"] = dev
            end
        end
    end
    return state
end

-- `pw-mon` writes "added:", "changed:" or "removed:" with the id and the type
-- of the object below (no type for a removed one). The programs of the plugin
-- are objects too (clients), so only the nodes and the cards count. A change of
-- the default device is not there: the next look sees it.
function wp.watch()
    local event, id
    local shown = {}
    return {"pw-mon", "--no-colors", "--hide-props", "--hide-params"}, function(line)
        local word = line:match("^(%a+):$")
        if word then
            event, id = word, nil
            return false
        end
        local number = line:match("^%s+id: (%d+)$")
        if number then
            id = number
            if event ~= "removed" then
                return false
            end
            local was = shown[id] == true
            shown[id] = nil
            return was
        end
        local kind = line:match("^%s+type: PipeWire:Interface:(%a+)")
        if id and (kind == "Node" or kind == "Device") then
            shown[id] = true
            return true
        end
        return false
    end
end

function wp.quick(done)
    model.run({"wpctl", "get-volume", "@DEFAULT_AUDIO_SINK@"}, function(output, why)
        if not output then
            return done(nil, why)
        end
        local dev = wp.parse_volume(output)
        done(dev, not dev and "wpctl does not tell the volume" or nil)
    end)
end

-- Only what the mixer needs is asked for: the whole dump of a busy system is
-- more than a plugin may read
local WANTED = {"Node", "Device", "default"}

function wp.read(done)
    local objects, index = {}, 0
    local function ask()
        index = index + 1
        if not WANTED[index] then
            return done(wp.parse(objects))
        end
        model.run({"pw-dump", "--no-colors", WANTED[index]}, function(output, why)
            if not output then
                return done(nil, why)
            end
            local list = tiny.json.decode(output)
            if type(list) ~= "table" then
                return done(nil, "pw-dump does not write JSON")
            end
            for _, object in ipairs(list) do
                objects[#objects + 1] = object
            end
            ask()
        end)
    end
    ask()
end

-- The output in use with its channels, which a change needs
function wp.master(done)
    wp.read(function(state, why)
        done(state and state.output, why)
    end)
end

local function change(argv, done)
    model.run(argv, function(output, why)
        done(not output and why or nil)
    end)
end

function wp.set_volume(dev, volumes, done)
    local linear = {}
    for i, volume in ipairs(volumes) do
        linear[i] = string.format("%.6f", volume ^ 3)
    end
    local list = "[ " .. table.concat(linear, ", ") .. " ]"
    if dev.route then
        -- the card keeps the volume of its socket, so it is set there
        change({"pw-cli", "set-param", string.format("%d", dev.route.card), "Route",
            string.format('{ "index": %d, "device": %d, "props": { "channelVolumes": %s }, "save": true }',
                dev.route.index, dev.route.device, list)}, done)
    else
        change({"pw-cli", "set-param", dev.id, "Props", '{ "channelVolumes": ' .. list .. " }"}, done)
    end
end

function wp.set_mute(dev, muted, done)
    change({"wpctl", "set-mute", dev.id, muted and "1" or "0"}, done)
end

function wp.set_default(dev, _, done)
    change({"wpctl", "set-default", dev.id}, done)
end

return wp
