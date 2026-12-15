-- Check 4B-1' fixture: Lua Object Runtime & 4B-1d / 4B-1f Objects
-- Exercises:
--   1. Custom Lua objects with inter-object messaging (relay_switch -> teleporter_pad)
--   2. Rule 13 verbs on `sa3.objects`: add, overwrite, replace, disable, get, list, info
--   3. `sa3.collision` overlap & solid helpers using `player.collision` (req #9)
--   4. Deterministic `sa3.rng` & `sa3.mp` queries

local helpers = require("lib/object_helpers")

local results = {
    verbs_ok = false,
    messages_received = 0,
    teleports = 0,
    rng_deterministic = false,
    collision_ok = false,
}

-- Custom object 1: Receiver pad that accepts Lua messages from relay switches
sa3.objects.add("objects_4b1.teleporter_pad", {
    persist = true,
    auto_cull = false,
    on_spawn = function(self, props)
        self.channel = props.channel or "default"
        self.dest_x = props.dest_x or (self.x + 128)
        self.dest_y = props.dest_y or self.y
        self.armed = props.armed ~= false
        self.width = props.width or 24
        self.height = props.height or 24
    end,

    -- Direct Lua method called by another object
    on_signal = function(self, sender, payload)
        results.messages_received = results.messages_received + 1
        self.armed = true
        self.last_payload = payload
    end,

    on_update = function(self)
        if not self.armed then return end
        local hw = self.width * 0.5
        local hh = self.height * 0.5
        helpers.for_each_player(function(p)
            if helpers.overlap_player(p, self.x - hw, self.y - hh, self.width, self.height) then
                p.x = self.dest_x
                p.y = self.dest_y
                self.armed = false
                results.teleports = results.teleports + 1
                if sa3.audio and sa3.audio.play then
                    sa3.audio.play("se.dash_ring")
                end
            end
        end)
    end,
})

-- Custom object 2: Relay switch that discovers teleporter pads and sends Lua table messages
sa3.objects.add("objects_4b1.relay_switch", {
    persist = false,
    auto_cull = true,
    on_spawn = function(self, props)
        self.channel = props.channel or "default"
        self.pressed = false
        self.width = props.width or 24
        self.height = props.height or 12
    end,

    on_update = function(self)
        if self.pressed then return end
        local hw = self.width * 0.5
        local hh = self.height * 0.5
        helpers.for_each_player(function(p)
            if self.pressed then return end
            local hit = helpers.solid_box(p, self.x - hw, self.y - hh, self.width, self.height, {
                one_way = true,
                apply = true,
            })
            if hit and hit.side == "top" then
                self.pressed = true
                local target = sa3.objects.find(function(obj)
                    return obj.id == "objects_4b1.teleporter_pad" and obj.channel == self.channel
                end)
                if target and target.on_signal then
                    target:on_signal(self, { activated_by = p.index or 0 })
                end
            end
        end)
    end,
})

-- Exercise Rule 13 verbs on vanilla objects (overwrite, replace, disable, get, list, info)
if sa3.objects.get("trampoline") ~= nil then
    sa3.objects.overwrite("trampoline", { launch_vy = -11.5 })
    assert(sa3.objects.get("trampoline").launch_vy == -11.5, "sa3.objects.overwrite failed")
end

if sa3.objects.get("toy_balloon") ~= nil then
    sa3.objects.replace("toy_balloon", {
        bounce_vy = -7.5,
        custom_replaced = true,
        on_spawn = function(self, props)
            self.radius = props.radius or 14
        end,
        on_update = function(self) end,
    })
    assert(sa3.objects.get("toy_balloon").custom_replaced == true, "sa3.objects.replace failed")
end

if sa3.objects.get("waggle_coil") ~= nil then
    sa3.objects.disable("waggle_coil")
    local found_disabled = false
    for _, id in ipairs(sa3.objects.list()) do
        if id == "waggle_coil" then
            found_disabled = true
        end
    end
    assert(not found_disabled, "sa3.objects.disable failed")
end

assert(sa3.objects.info("objects_4b1.teleporter_pad") ~= nil, "sa3.objects.info failed")
results.verbs_ok = true

-- Verify deterministic sa3.rng and sa3.collision geometry primitives
if sa3.rng then
    sa3.rng.seed(12345)
    local a1, a2 = sa3.rng.next(), sa3.rng.range(1, 100)
    sa3.rng.seed(12345)
    local b1, b2 = sa3.rng.next(), sa3.rng.range(1, 100)
    results.rng_deterministic = (a1 == b1 and a2 == b2)
end

if sa3.collision then
    local r_ok = sa3.collision.overlap_rect(0, 0, 10, 10, 5, 5, 10, 10)
        and not sa3.collision.overlap_rect(0, 0, 10, 10, 20, 20, 10, 10)
    local c_ok = sa3.collision.overlap_circle(0, 0, 10, 12, 0, 5)
        and not sa3.collision.overlap_circle(0, 0, 5, 20, 0, 5)
    local l_ok = sa3.collision.overlap_line(0, 0, 10, 10, 0, 10, 10, 0)
    results.collision_ok = (r_ok and c_ok and l_ok)
end

sa3.export({
    results = results,
    spawn_pair = function(x, y)
        local pad = sa3.objects.spawn("objects_4b1.teleporter_pad", x + 64, y, {
            channel = "alpha",
            armed = false,
            dest_x = x + 192,
            dest_y = y,
        })
        local sw = sa3.objects.spawn("objects_4b1.relay_switch", x, y, {
            channel = "alpha",
        })
        return sw, pad
    end,
})
