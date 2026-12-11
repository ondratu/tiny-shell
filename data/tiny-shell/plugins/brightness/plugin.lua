-- The brightness of the screen: the keys of the brightness change it and show
-- it on the screen, and an icon in the panel (it can be switched off) changes
-- it by the wheel and opens a slider on a click. The icon is made when a
-- backlight is found, so a computer without one shows nothing.
--
-- The backends read the backlight and change it by running a program, so
-- nothing is linked (model.lua says what they give):
--   sysfs.lua          Linux (/sys/class/backlight; a change by logind or
--                      brightnessctl)
--   xbacklight.lua     any system where X has the backlight (RandR)
--   backlight.lua      FreeBSD (backlight)
--   wsconsctl.lua      OpenBSD (wsconsctl display.brightness)
--   acpiout.lua        NetBSD (sysctl hw.acpi.acpiout<N>.brightness)
-- The first one that finds a backlight is used; when it stops to answer they
-- are all asked again. view.lua makes the icon, the window and the display.

local model = require("model")
local view = require("view")

local NAMES = {
    linux = {"sysfs", "xbacklight"},
    freebsd = {"backlight", "xbacklight"},
    openbsd = {"xbacklight", "wsconsctl"},
    netbsd = {"acpiout", "xbacklight"},
}

local candidates = {}
for _, name in ipairs(NAMES[tiny.platform] or {}) do
    candidates[#candidates + 1] = require(name)
end
if #candidates == 0 then
    tiny.log("no backlight is known for " .. tiny.platform)
    return
end

local LOOK_EVERY = 5000 -- milliseconds between the checks while there is an icon
local WINDOW_EVERY = 1000 -- and while the window is open
local SHOW_AFTER = 150  -- milliseconds before the display shows what the system did

local options = {icon = tiny.setting("icon"), percent = tiny.setting("percent")}
local step = tiny.setting("step") / 100

local widget          -- the icon, made when a backlight is found
local backend         -- the one that answers, nil before and without a backlight
local light           -- the backlight (model.lua), nil without one
local reason          -- why there is none
local waiting         -- the functions of the look that runs, nil when none runs
local changes = 0     -- grows with every change that the user makes
local sending = false -- a change runs
local next_level      -- the newest level that waits for it
local next_shown      -- and whether its failure is shown in the display
local aimed           -- the last step that worked: from where to where
local window_timer
local ui = {on = {}}

local function show_window()
    widget:popup(view.popup(light, reason, ui))
end

-- A late answer changes the window only when it is still open
local function refresh_window()
    if widget and widget:popup_open() then
        show_window()
    end
end

local open_window, stepped

local function render()
    if not options.icon or (not light and not widget) then
        return
    end
    local panel = view.panel(light, options)
    if not widget then
        widget = tiny.panel.button{
            icon = panel.icon or "", icon_under = panel.under,
            text = panel.text, sample = options.percent and "100%" or "",
            on_click = function() open_window() end,
            on_scroll = function(direction) stepped(direction) end,
        }
    else
        widget:set_icon(panel.icon, panel.under)
        widget:set_text(panel.text)
    end
    refresh_window()
end

-- Asks the backends one after the other which of them finds a backlight
local function detect(done)
    local index, first_why = 0, nil
    local function try()
        index = index + 1
        local one = candidates[index]
        if not one then
            return done(nil, first_why or "No program for the brightness was found")
        end
        if not one.found() then
            return try()
        end
        one.read(function(found, why)
            if not found then
                first_why = first_why or why
                return try()
            end
            backend = one
            found.backend = one -- the one that knows this light
            done(found)
        end)
    end
    try()
end

-- One look at a time; what is asked for meanwhile gets the same answer. An
-- answer that is older than a change of the user is thrown away.
local function look(done)
    if waiting then
        waiting[#waiting + 1] = done
        return
    end
    local mine = {done}
    waiting = mine
    local asked = changes
    local function finish(found, why)
        if asked == changes and not sending then
            light, reason = found, why
        end
        waiting = nil
        render()
        for _, fn in ipairs(mine) do
            fn()
        end
    end
    if not backend then
        return detect(finish)
    end
    local use = backend
    backend.read(function(found)
        if found then
            found.backend = use
            return finish(found)
        end
        backend = nil -- it stopped to answer: all of them again
        detect(finish)
    end)
end

-- Runs a change; while it runs, only the newest level that waits is kept, so
-- the keys that repeat do not start a program for every press. `shown`: the
-- change is of a key or of the wheel, so a failure is shown in the display.
local function send(level, shown)
    if sending then
        next_level, next_shown = level, shown
        return
    end
    local target = light
    local use = target and target.backend
    if not use then
        return
    end
    sending = true
    use.set(target, level, function(why)
        sending = false
        ui.message = why
        if why then
            aimed = nil -- the next step goes from what the system has
            if shown then
                tiny.osd(view.osd(nil, why))
            end
        end
        if next_level then
            local newest = next_level
            next_level = nil
            return send(newest, next_shown)
        end
        changes = changes + 1 -- a look that began before this is old
        look(function() end)  -- what the system made of it
    end)
end

-- `shown` shows the new level before the change runs, so a change that fails
-- at once shows its reason after it
local function set_level(level, shown)
    if not light then
        return
    end
    changes = changes + 1
    light.level = level
    render()
    if shown then
        shown()
    end
    send(level, shown ~= nil)
end

local pending, step_waits = 0, false

local function turn()
    local steps = pending
    pending = 0
    local function show()
        tiny.osd(view.osd(light, reason))
    end
    if light and steps ~= 0 then
        ui.message = nil
        -- a backlight with few levels may round a step back to where it was
        -- (the kernels of OpenBSD and NetBSD take the nearest level): the next
        -- step in that direction goes on from where the last one aimed
        local from = light.level
        if aimed and aimed.from == from and (steps > 0) == (aimed.to > aimed.from) then
            from = aimed.to
        end
        local level = model.step(from, steps * step, light.unit)
        if level ~= light.level then
            aimed = {from = light.level, to = level}
            return set_level(level, show)
        end
    end
    show()
end

-- A step up or down; while a change runs, it goes on from what the plugin set
function stepped(direction)
    pending = pending + direction
    if step_waits then
        return
    end
    if sending then
        return turn()
    end
    step_waits = true
    look(function()
        step_waits = false
        turn()
    end)
end

-- The system changed it on its own: the plugin only shows it, a moment later.
-- Where it can't be read (no right to the device) the change still worked,
-- so nothing is shown and the reason goes to the log once.
local told
local function show_later()
    tiny.after(SHOW_AFTER, function()
        look(function()
            if light then
                return tiny.osd(view.osd(light, reason))
            end
            if reason and reason ~= told then
                told = reason
                tiny.log("the brightness can't be shown: " .. reason)
            end
        end)
    end)
end

function ui.on.level(level)
    ui.message = nil
    if light then
        set_level(math.max(level, math.min(light.level, math.max(model.LOWEST, light.unit))))
    end
    refresh_window()
end

-- The window looks more often while it is open
local function keep_looking()
    if window_timer then
        return
    end
    window_timer = tiny.every(WINDOW_EVERY, function()
        if not widget:popup_open() then
            window_timer:cancel()
            window_timer = nil
            return
        end
        look(function() end)
    end)
end

function open_window()
    ui.message = nil
    show_window()
    keep_looking()
    look(function() end)
end

-- The keys: `change` changes the brightness and shows it, `show` only shows
-- what the system did, `no` leaves the keys to other programs
local KEYS = {
    change = {
        XF86MonBrightnessUp = function() stepped(1) end,
        XF86MonBrightnessDown = function() stepped(-1) end,
    },
    show = {
        XF86MonBrightnessUp = show_later,
        XF86MonBrightnessDown = show_later,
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

if options.icon then
    look(function() end)
    tiny.every(LOOK_EVERY, function()
        if widget then
            look(function() end)
        end
    end)
end
