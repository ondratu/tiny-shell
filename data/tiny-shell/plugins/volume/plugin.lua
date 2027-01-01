-- The volume in the panel: the icon of the output in use, the wheel over it
-- changes the volume (and shows it on the screen), and a click opens a mixer:
-- the output with its balance, the microphone and the programs that play; a
-- click on the name of the output or of the microphone chooses the device.
-- Without sound the icon is there, dimmed, and the window says why. The keys
-- of the volume do what the wheel does, the mute keys mute the output and the
-- microphone.
--
-- The mixer is made from a state that a backend gives (model.lua says what is
-- in it); the backends are
--   pactl.lua  PulseAudio and PipeWire (the program pactl)
--   wp.lua     PipeWire without pactl (wpctl, pw-dump, pw-cli)
--   alsa.lua   Linux without a sound server (amixer)
--   mixer.lua  FreeBSD (mixer)
--   sndio.lua  OpenBSD (sndioctl)
--   netbsd.lua NetBSD (mixerctl, audiocfg)
-- The first one that answers is used; when it stops to answer they are all
-- asked again. A change made elsewhere is seen at once where the backend has a
-- program that tells of changes (`watch`), else at the next look. view.lua
-- makes the icon and the window. Nothing is linked: the plugin only runs
-- programs, so the shell does not need a library for it.

local model = require("model")
local view = require("view")

local NAMES = {
    linux = {"pactl", "wp", "alsa"},
    freebsd = {"pactl", "mixer"},
    openbsd = {"sndio"},
    netbsd = {"netbsd"},
}

local candidates = {}
for _, name in ipairs(NAMES[tiny.platform] or {}) do
    candidates[#candidates + 1] = require(name)
end
if #candidates == 0 then
    tiny.log("no mixer is known for " .. tiny.platform)
    return
end

local LOOK_EVERY = 2000 -- milliseconds between the looks while the window is open
local STALE = 40        -- seconds after which a look that did not end is forgotten
local BETTER_EVERY = 30 -- seconds after which a better backend is asked again

local step = tiny.setting("step") / 100
local options = {percent = tiny.setting("percent")}

local widget
local backend            -- the one that answers, nil before and without sound
local found_at = 0       -- when it was chosen
local master             -- the output in use, nil without one
local state              -- all of the mixer, nil until the window was opened
local reason             -- why there is no sound
local waiting            -- the functions of the look that runs, nil when none runs
local looking_since = 0
local changes = 0        -- grows with every change that the user makes
local slots = {}         -- the changes that are being made
local running = 0        -- how many of them
local balances = {}      -- the balance of a device that is silent now
local window_timer
local wheel_device       -- the output in use as it was changed the last time
local mic_device         -- the microphone as a mute key changed it the last time
local ui = {on = {}}

function ui.balance_of(dev)
    return balances[dev.id]
end

local NOTICE_AFTER = 100 -- milliseconds: one look for a burst of changes
local WATCH_AGAIN = 30   -- seconds before a monitor that ended is started again
local look               -- defined below
local noticed            -- the timer of a look that was asked for by the monitor
local monitor            -- the program that tells of changes, nil without one
local watched            -- the backend that it was started for
local ended = {}         -- when the monitor of a backend ended, by its name

-- Something changed: look now, not only at the next turn
local function notice()
    if noticed then
        return
    end
    noticed = tiny.after(NOTICE_AFTER, function()
        noticed = nil
        -- a look that runs may have read what was before the change
        if waiting then
            return notice()
        end
        -- the monitor tells of the changes of the plugin too; when the last of
        -- them ends, a look is asked for anyway
        if running == 0 then
            look(function() end)
        end
    end)
end

-- Runs the monitor of the backend in use, where it has one
local function follow()
    if monitor and watched == backend then
        return
    end
    if monitor then
        monitor:stop()
        monitor = nil
    end
    local use = backend
    if not use or not use.watch or os.time() - (ended[use.name] or 0) < WATCH_AGAIN then
        return
    end
    local argv, changed = use.watch()
    watched = use
    monitor = tiny.watch(argv, function(line)
        if changed(line) then
            notice()
        end
    end, function()
        monitor, ended[use.name] = nil, os.time()
    end)
    if not monitor then
        ended[use.name] = os.time()
    end
end

local function render_panel()
    local panel = view.panel(master, options)
    widget:set_icon(panel.icon, panel.under)
    widget:set_text(panel.text)
end

local function show_window()
    widget:popup(view.popup(state, reason, ui))
end

-- A late answer changes the window only when it is still open
local function refresh_window()
    if widget:popup_open() then
        show_window()
    end
end

-- Asks the backends one after the other which of them answers
local function detect(done)
    local index, first_why = 0, nil
    local function try()
        index = index + 1
        local one = candidates[index]
        if not one then
            return done(nil, nil, first_why or "No mixer program was found")
        end
        if not one.found() then
            return try()
        end
        one.quick(function(dev, why)
            if why then
                first_why = first_why or why
                return try()
            end
            done(one, dev)
        end)
    end
    try()
end

-- One look at a time; what is asked for meanwhile gets the same answer. An
-- answer that is older than a change of the user is thrown away.
function look(done)
    if waiting and os.time() - looking_since < STALE then
        waiting[#waiting + 1] = done
        return
    end
    -- who waits for a look that is forgotten gets the answer of this one
    local mine = {}
    for _, fn in ipairs(waiting or {}) do
        mine[#mine + 1] = fn
    end
    mine[#mine + 1] = done
    waiting, looking_since = mine, os.time()
    local asked = changes

    local function finish()
        if waiting ~= mine then
            return -- forgotten
        end
        waiting = nil
        follow()
        render_panel()
        refresh_window()
        local function tell()
            for _, fn in ipairs(mine) do
                fn()
            end
        end
        -- the answer was thrown away, and nothing runs that would ask again
        if asked ~= changes and running == 0 then
            return look(tell)
        end
        tell()
    end

    local function lost(why)
        backend, master, state, reason = nil, nil, nil, why
        finish()
    end

    -- one that is not the first choice may be there only because the sound
    -- server was not ready: the others are asked again now and then
    if backend and backend ~= candidates[1] and running == 0 and not widget:popup_open()
        and os.time() - found_at >= BETTER_EVERY then
        backend = nil
    end
    if not backend then
        return detect(function(found, dev, why)
            if not found then
                return lost(why)
            end
            backend, reason, found_at = found, nil, os.time()
            if asked == changes then
                master = dev
            end
            finish()
        end)
    end
    if widget:popup_open() then
        return backend.read(function(read, why)
            if not read then
                return lost(why)
            end
            if asked == changes and running == 0 then
                state, master = read, read.output
            end
            finish()
        end)
    end
    backend.quick(function(dev, why)
        if why then
            return lost(why)
        end
        if asked == changes and running == 0 then
            master, state = dev, nil
        end
        finish()
    end)
end

-- Runs a change; while it runs, only the newest one that waits is kept, so a
-- slider that is dragged does not start a program for every pixel
local function send(key, run)
    local slot = slots[key]
    if slot then
        slot.next = run
        return
    end
    slot = {}
    slots[key] = slot
    running = running + 1
    run(function(why)
        slots[key] = nil
        running = running - 1
        if slot.next then
            return send(key, slot.next)
        end
        -- what went wrong is not wiped by another change that worked
        if why then
            ui.message = why
        elseif ui.message == "Switching…" then
            ui.message = nil
        end
        if running == 0 then
            changes = changes + 1 -- a look that began before this is old
            look(function() end)
        end
    end)
end

-- Every copy of the device that the plugin has
local function copies(dev, fn)
    fn(dev)
    local function same(other)
        if other and other ~= dev and other.id == dev.id and other.kind == dev.kind then
            fn(other)
        end
    end
    if dev.default and dev.kind == "sink" and master and master ~= dev then
        fn(master)
    end
    if state then
        same(state.output)
        same(state.input)
    end
end

local function set_volumes(dev, volumes)
    changes = changes + 1
    if dev.default and dev.kind == "sink" then
        wheel_device = dev
    end
    -- silence has no balance: the one of before is kept
    local balance = model.balance(dev.volumes)
    if balance then
        balances[dev.id] = balance
    end
    balance = model.balance(volumes)
    if balance then
        balances[dev.id] = balance
    end
    copies(dev, function(one) one.volumes = volumes end)
    local use = backend
    if use then
        send("volume:" .. dev.kind .. dev.id, function(done) use.set_volume(dev, volumes, done) end)
    end
    render_panel()
end

local function set_mute(dev, muted)
    changes = changes + 1
    if dev.default and dev.kind == "sink" then
        wheel_device = dev
    elseif dev.kind == "source" or dev.capture then
        mic_device = dev
    end
    copies(dev, function(one) one.muted = muted end)
    local use = backend
    if use then
        send("mute:" .. dev.kind .. dev.id, function(done) use.set_mute(dev, muted, done) end)
    end
    render_panel()
end

function ui.on.level(dev, level)
    ui.message = nil
    local volumes
    if dev.default and dev.kind == "sink" then
        volumes = model.scaled(dev.volumes, level, balances[dev.id])
    else
        volumes = model.flat(dev.volumes, level)
    end
    set_volumes(dev, volumes)
    refresh_window()
end

function ui.on.balance(dev, balance)
    ui.message = nil
    set_volumes(dev, model.balanced(model.level(dev), balance))
    balances[dev.id] = balance -- silence does not tell it
    refresh_window()
end

function ui.on.mute(dev, muted)
    ui.message = nil
    set_mute(dev, muted)
    refresh_window()
end

-- A click on a name opens the list of its devices, a next one closes it
function ui.on.choose(kind)
    ui.chooser = ui.chooser ~= kind and kind or nil
    show_window()
end

function ui.on.select(dev)
    if not backend or not backend.set_default then
        return
    end
    ui.chooser = nil
    ui.message = "Switching…"
    changes = changes + 1
    wheel_device = nil
    local use, now = backend, state
    send("default:" .. dev.kind, function(done) use.set_default(dev, now, done) end)
    show_window()
end

-- The window looks often while it is open
local function keep_looking()
    if window_timer then
        return
    end
    window_timer = tiny.every(LOOK_EVERY, function()
        if not widget:popup_open() then
            window_timer:cancel()
            window_timer = nil
            return
        end
        look(function() end)
    end)
end

local function open_window()
    ui.message, ui.chooser = nil, nil
    show_window()
    keep_looking()
    -- a look that runs now may be the short one, so one more is asked after it
    look(function()
        if backend and not state and widget:popup_open() then
            look(function() end)
        end
    end)
end

local wheel, wheel_waits = 0, false

local function turn(dev)
    local steps = wheel
    wheel = 0
    if dev and steps ~= 0 then
        ui.message = nil
        if steps > 0 and dev.muted then
            set_mute(dev, false)
        end
        local level = model.step(model.level(dev), steps * step)
        if level ~= model.level(dev) then
            set_volumes(dev, model.scaled(dev.volumes, level, balances[dev.id]))
        end
        refresh_window()
    end
    tiny.osd(view.osd(dev))
end

-- True while the system does not have all that the plugin set to the output
local function changing(dev)
    local key = dev.kind .. dev.id
    return slots["volume:" .. key] ~= nil or slots["mute:" .. key] ~= nil
end

-- While changes of the output run, the wheel goes on from what the plugin set
local function scrolled(direction)
    wheel = wheel + direction
    if wheel_waits then
        return
    end
    if wheel_device and changing(wheel_device) then
        return turn(wheel_device)
    end
    wheel_waits = true
    local function ask()
        if not backend then
            wheel_waits, wheel = false, 0
            return tiny.osd(view.osd(nil))
        end
        backend.master(function(dev)
            wheel_waits = false
            if not dev then
                wheel = 0
                return tiny.osd(view.osd(nil))
            end
            master = dev
            turn(dev)
        end)
    end
    if backend then
        ask()
    else
        look(ask)
    end
end

-- The output in use as the system has it now (as the plugin set it while its
-- changes run), or nil without sound
local function with_output(fn)
    if wheel_device and changing(wheel_device) then
        return fn(wheel_device)
    end
    local function ask()
        if not backend then
            return fn(nil)
        end
        backend.master(function(dev)
            if dev then
                master = dev
            end
            fn(dev)
        end)
    end
    if backend then
        ask()
    else
        look(ask)
    end
end

-- The input in use (as the plugin set it while its changes run), or nil
-- without one
local function with_input(fn)
    if mic_device and changing(mic_device) then
        return fn(mic_device)
    end
    local function ask()
        if not backend then
            return fn(nil)
        end
        backend.read(function(read)
            fn(read and read.input)
        end)
    end
    if backend then
        ask()
    else
        look(ask)
    end
end

-- A mute key switches the device that `with` finds; the presses made while
-- it is being found are counted, so two quick presses leave it as it was
-- (two late answers would both switch what the first one saw). A held key
-- would switch it on and off: its repeats are ignored.
local function toggler(with, osd)
    local presses, finding = 0, false
    return function(repeat_)
        if repeat_ then
            return
        end
        presses = presses + 1
        if finding then
            return
        end
        finding = true
        with(function(dev)
            finding = false
            local switch = presses % 2 == 1
            presses = 0
            if switch and dev and dev.can_mute ~= false then
                ui.message = nil
                set_mute(dev, not dev.muted)
                refresh_window()
            end
            tiny.osd(osd(dev))
        end)
    end
end

local toggle_output = toggler(with_output, view.osd)
local toggle_input = toggler(with_input, view.mic_osd)

-- The system changed it on its own (the kernel of OpenBSD does): the plugin
-- only shows what it is now, a moment later
local SHOW_AFTER = 150 -- milliseconds

local function show_output()
    tiny.after(SHOW_AFTER, function()
        with_output(function(dev)
            render_panel()
            tiny.osd(view.osd(dev))
        end)
    end)
end

local function show_input()
    tiny.after(SHOW_AFTER, function()
        with_input(function(dev) tiny.osd(view.mic_osd(dev)) end)
    end)
end

-- The keys of the volume: `change` changes it and shows it, `show` only shows
-- what the system did, `no` leaves the keys to other programs
local KEYS = {
    change = {
        XF86AudioRaiseVolume = function() scrolled(1) end,
        XF86AudioLowerVolume = function() scrolled(-1) end,
        XF86AudioMute = toggle_output,
        XF86AudioMicMute = toggle_input,
    },
    show = {
        XF86AudioRaiseVolume = show_output,
        XF86AudioLowerVolume = show_output,
        XF86AudioMute = show_output,
        XF86AudioMicMute = show_input,
    },
}

-- the kernel of OpenBSD changes it on its own: changed twice would be two
-- steps for one press
local key_mode = tiny.setting("keys")
if key_mode == "auto" then
    key_mode = tiny.platform == "openbsd" and "show" or "change"
end
for name, fn in pairs(KEYS[key_mode] or {}) do
    local ok, why = tiny.on_key(name, fn)
    if not ok then
        tiny.log("the key " .. name .. " is not taken: " .. why)
    end
end

local first = view.panel(nil, options)
widget = tiny.panel.button{
    icon = first.icon or "", icon_under = first.under,
    text = "", sample = options.percent and "100%" or "",
    on_click = open_window,
    on_scroll = scrolled,
}

look(function() end)
tiny.every(tiny.setting("interval") * 1000, function() look(function() end) end)
