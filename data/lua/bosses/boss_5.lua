-- Zone 5 Boss: Egg Chaser (Twinkle Snow) — Full GBA-faithful Lua port
-- Ported from src/game/sa3/bosses/boss_5.c.
--
-- GBA C sprites (CreateEggChaserBoss / Boss5_RenderParts / Boss5Platform_TaskStandable):
--   - gear_1, gear_2:    boss_5_gear (1242, var 0 idle / 1-2 spin), ox = +/-120, oy = 0, OAM 10, prio 0
--   - rail_l, rail_r:    boss_5_rail (1243, var 0, normal + flip_h), ox = 0, oy = 0, OAM 18, prio 0
--   - rail_seg_1..23:    boss_5_rail (1243, var 1), ox = -92 + (i-1)*8, oy = 0, OAM 18, prio 0
--   - cockpit_l, _r:     boss_5_cockpit (1239, var 0..3, normal + flip_h), ox = osc, oy = 0, OAM 17, prio 0
--   - eggman:            boss_5_eggman (1244, var 0 idle / 1 laugh / 2 hit), ox = osc, oy = 0, OAM 16, prio 0
--   - mace_node_1..8:    boss_5_mace_node (1241, var 1), OAM 19, prio 0 (visible only when cockpit var == 2)
--   - mace_head:         boss_5_mace (1240, var 0), OAM 19, prio 0 (visible only when cockpit var == 2)
--   - plat_1..N:         boss_5_falling_platform (1247, var 0), OAM 24, prio 1, solid climbable platforms

local escape = require("bosses/eggman_escape")

local TWO_PI = math.pi * 2.0
local INVULN_FRAMES = 122 -- 0x7A in boss_5.c:1032
local ARENA_HALF_W = 148 -- [1152..1448] around spawn 1300
local GEAR_X_OFF = 120 -- boss_5.c:830,835,1328,1330
local RAIL_SEG_COUNT = 23 -- boss_5.c:879-886: -0x5C (-92), step +8
local CHAIN_NODE_COUNT = 8
local INITIAL_PLATFORMS = 4 -- initial platforms spawned on boss creation (boss_5.c:299)
local MACE_MAX_EXT = 140.0 -- 0x8C00 / 256 in boss_5.c:737
local MACE_STEP_SPD = 4.0 -- 0x400 / 256 in boss_5.c:704

-- Exact kBoss5AttackDelay[hp] open-cockpit durations (frames) from baserom_sa3.gba @ 0x0D58CC
local OPEN_DUR_BY_HP = {
    [0] = 180,
    [1] = 180,
    [2] = 180,
    [3] = 300,
    [4] = 300,
    [5] = 300,
    [6] = 480,
    [7] = 480,
    [8] = 480,
}

-- Exact sEggChaserBossPlatformPositions table from boss_5.c:118-136: { worldX, deltaY }
local PLATFORM_TABLE = {
    { 1336, -16 },
    { 1224, -56 },
    { 1296, -48 },
    { 1392, -16 },
    { 1224, -48 },
    { 1320, -48 },
    { 1392, -48 },
    { 1296, -40 },
    { 1224, -56 },
    { 1200, -40 },
    { 1272, -40 },
    { 1360, -16 },
    { 1240, -48 },
    { 1384, -8  },
    { 1240, -64 },
    { 1312, -32 },
    { 1208, -64 },
}

-- Parts affected by ANIMATION_PALETTE_BOSS_5_A (recolors boss_5_cockpit & boss_1_hammer_head)
local FLASH_BODY_PARTS = {
    "cockpit_l", "cockpit_r",
    "gear_1", "gear_2",
    "rail_l", "rail_r",
    "mace_head",
}
for i = 1, CHAIN_NODE_COUNT do
    FLASH_BODY_PARTS[#FLASH_BODY_PARTS + 1] = "mace_node_" .. i
end
for i = 1, RAIL_SEG_COUNT do
    FLASH_BODY_PARTS[#FLASH_BODY_PARTS + 1] = "rail_seg_" .. i
end

local MS_DEAD = 0x00000100
local MS_IGNORE_INPUT = 0x08000000

local function gba_rand32()
    if sa3 and sa3.int and sa3.int.rand32 then
        return sa3.int.rand32()
    end
    return math.random(0, 0x7FFFFFFF)
end

-- Exact signed angular difference (MathInterp_GetShortestAngleDelta, math.c:793) in 0..1023
local function angle_diff_1024(a, b)
    local d = (b - a) % 1024
    if d > 512 then
        d = d - 1024
    end
    return d
end

local function set_players_ignore_input(players, locked)
    local I = sa3 and sa3.int
    if not I then
        return
    end
    for i = 1, #players do
        local p = players[i]
        if p then
            local ms = p.move_state or 0
            if locked then
                p.move_state = I.bor(ms, MS_IGNORE_INPUT)
            else
                p.move_state = I.band(ms, I.bnot(MS_IGNORE_INPUT))
            end
        end
    end
end

local function is_easy_mode()
    return sa3 and sa3.stage and sa3.stage.difficulty ~= nil and sa3.stage.difficulty ~= 0
end

local function get_players()
    if sa3 and sa3.players and sa3.players.list then
        return sa3.players.list(true) or {}
    end
    return {}
end

local function apply_hit_flash(self, step_flash)
    local active = (self.hurt_anim_timer or 0) > 0
    local show_a = true
    if active and step_flash then
        if (self.flash_qdelay or 0) > 0 then
            self.flash_qdelay = self.flash_qdelay - 160
        else
            self.flash_qdelay = (self.flash_qdelay or 0) + 512 - 160
            self.flash_phase = not self.flash_phase
        end
        show_a = self.flash_phase
    elseif active then
        show_a = self.flash_phase
    end

    local want_state = active and (show_a and "a" or "b") or "off"
    if self.flash_applied == want_state then
        return
    end
    self.flash_applied = want_state

    local body_col = active and (show_a and "palette_boss_1_hammer_hit" or "boss_1_hammer_head") or nil
    for i = 1, #FLASH_BODY_PARTS do
        local p = self:get_part(FLASH_BODY_PARTS[i])
        if p then
            p:set_colors(body_col)
        end
    end

    local eg = self:get_part("eggman")
    if eg then
        eg:set_colors(active and (show_a and "palette_boss_2_b" or "boss_3_eggman") or nil)
    end
end

local function update_cockpit_attack(self)
    -- GBA boss_5.c:1379 + boss_5_cockpit.lua: ONLY variant 0 has hurtbox {-23,-32,23,-4}
    local cl = self:get_part("cockpit_l")
    if not cl then
        return
    end
    if self.combat_started and not self.defeated and self.cockpit_var == 0 then
        cl:set_box("attack", { x1 = -23, y1 = -32, x2 = 23, y2 = -4 })
    else
        cl:set_box("attack", nil)
    end
end

local function set_cockpit_variant(self, var)
    self.cockpit_var = var
    local cl = self:get_part("cockpit_l")
    local cr = self:get_part("cockpit_r")
    if cl then cl:set_anim("boss_5_cockpit", var) end
    if cr then cr:set_anim("boss_5_cockpit", var) end
    update_cockpit_attack(self)

    local eg = self:get_part("eggman")
    if eg then
        eg:set_visible(var == 0)
    end

    local mace_vis = (var == 2)
    local mace = self:get_part("mace_head")
    if mace then
        mace:set_visible(mace_vis)
        if mace_vis then
            mace:set_box("attack", { x1 = -16, y1 = -16, x2 = 16, y2 = 16 })
        else
            mace:set_box("attack", nil)
        end
    end
    -- GBA boss_5_mace_node.lua var 1 has NO hurtbox (hitboxes[0].index == -1)
    for i = 1, CHAIN_NODE_COUNT do
        local node = self:get_part("mace_node_" .. i)
        if node then
            node:set_visible(mace_vis)
            node:set_box("attack", nil)
        end
    end
end

local function sync_cockpit_x(self)
    local ox = self.cockpit_ox or 0.0
    local cl = self:get_part("cockpit_l")
    local cr = self:get_part("cockpit_r")
    local eg = self:get_part("eggman")
    if cl then cl:set_offset(ox, 0) end
    if cr then cr:set_offset(ox, 0) end
    if eg then eg:set_offset(ox, 0) end
end

local function sync_mace_parts(self)
    local base_x = self.cockpit_ox or 0.0
    local base_y = -24.0
    local ext_q = self.mace_ext_q or math.floor((self.mace_ext or 0.0) * 256.0 + 0.5)
    local ang = (self.mace_angle or 768) % 1024
    local I = sa3 and sa3.int

    if ext_q ~= 0 and I and I.cos and I.sin then
        local cos_a = I.cos(ang)
        local sin_a = I.sin(ang)
        local step_q = I.div(ext_q, CHAIN_NODE_COUNT)
        local step_x = I.div(cos_a * step_q, 0x4000) / 256.0
        local step_y = I.div(sin_a * step_q, 0x4000) / 256.0
        for i = 1, CHAIN_NODE_COUNT do
            local node = self:get_part("mace_node_" .. i)
            if node then
                node:set_offset(base_x + step_x * (i - 1), base_y + step_y * (i - 1))
            end
        end
        local mace = self:get_part("mace_head")
        if mace then
            local head_x = I.div(cos_a * ext_q, 0x4000) / 256.0
            local head_y = I.div(sin_a * ext_q, 0x4000) / 256.0
            mace:set_offset(base_x + head_x, base_y + head_y)
        end
    else
        for i = 1, CHAIN_NODE_COUNT do
            local node = self:get_part("mace_node_" .. i)
            if node then
                node:set_offset(base_x, base_y)
            end
        end
        local mace = self:get_part("mace_head")
        if mace then
            mace:set_offset(base_x, base_y)
        end
    end
end

local function enable_combat_hazards(self, enabled)
    -- GBA boss_5.c:194 leaves sprGears hitboxes[0].index == -1 (visual only); only cockpit var 0 hurts on contact
    self.combat_started = enabled
    update_cockpit_attack(self)
end

local function spawn_next_platform(self)
    local slot = nil
    for i = 1, #self.platforms do
        if not self.platforms[i].active then
            slot = self.platforms[i]
            break
        end
    end
    if not slot then
        local idx = #self.platforms + 1
        local name = "plat_" .. idx
        slot = {
            name = name,
            active = false,
            x = self.origin_x,
            y = self.origin_y,
            vx = 0.0,
            vy = 0.0,
            stepped = false,
            falling = false,
            bounced = false,
            bounce_timer = 0,
        }
        self.platforms[idx] = slot
        self:add_part(name, {
            anim = "boss_5_falling_platform",
            variant = 0,
            x = self.origin_x,
            y = self.origin_y,
            visible = false,
            oam_order = 24,
            priority = 1,
        })
    end

    local entry = PLATFORM_TABLE[self.plat_table_idx]
    local x_off = entry[1] - 1300
    slot.active = true
    slot.x = self.origin_x + x_off
    slot.y = self.plat_next_y
    slot.vx = 0.0
    slot.vy = 0.0
    slot.stepped = false
    slot.falling = false
    slot.bounced = false
    slot.defeat_flicker = false
    slot.bounce_timer = 0

    self.plat_next_y = self.plat_next_y + entry[2]
    self.plat_table_idx = self.plat_table_idx + 1
    if self.plat_table_idx > #PLATFORM_TABLE then
        self.plat_table_idx = 1
    end

    local part = self:get_part(slot.name)
    if part then
        part:set_pos(slot.x, slot.y)
        part:set_visible(true)
        part:set_box("solid", { x1 = -23, y1 = -8, x2 = 24, y2 = 8, one_way = true })
    end
    return true
end

local function free_platform(self, slot)
    slot.active = false
    slot.falling = false
    slot.stepped = false
    slot.bounced = false
    slot.defeat_flicker = false
    local part = self:get_part(slot.name)
    if part then
        part:set_visible(false)
        part:set_box("solid", nil)
    end
end

local function update_platforms(self, players, allow_spawn, allow_damage)
    local cam_y = (sa3 and sa3.camera and sa3.camera.y) or 0
    local view_h = (sa3 and sa3.camera and sa3.camera.view_height) or 160

    -- Spawn all platforms ahead of the rising camera (Boss5_SpawnPlatformIfNeeded, boss_5.c:1402-1412)
    while allow_spawn and self.plat_next_y > cam_y - 48 do
        if not spawn_next_platform(self) then
            break
        end
    end

    local cockpit_x = self.x + (self.cockpit_ox or 0.0)
    local cockpit_y = self.y
    local cockpit_open = (self.cockpit_var == 0)
    local lead = players[1]
    local lead_was_air = self.prev_lead_in_air
    if lead then
        self.prev_lead_in_air = lead.in_air
    end

    for i = 1, #self.platforms do
        local slot = self.platforms[i]
        if slot.active then
            local part = self:get_part(slot.name)
            if slot.bounced then
                slot.vy = slot.vy + 0.125
                slot.x = slot.x + slot.vx
                slot.y = slot.y + slot.vy
                slot.bounce_timer = slot.bounce_timer - 1
                if part then
                    part:set_pos(slot.x, slot.y)
                    part:set_visible((slot.bounce_timer % 4) < 2)
                end
            elseif slot.falling then
                slot.vy = slot.vy + 0.125 -- +0x20 / 256 (boss_5.c:1191)
                slot.y = slot.y + slot.vy
                if part then
                    part:set_pos(slot.x, slot.y)
                    if slot.defeat_flicker then
                        part:set_visible(((self.timer % 4) < 2))
                    end
                end
                -- Falling platform hitting open cockpit damages Egg Chaser (boss_5.c:1194-1211)
                -- Platform box {-23,-8,24,8} vs Cockpit box {-23,-32,23,-4}
                if allow_damage and cockpit_open and not self.defeated and self.hurt_anim_timer == 0 then
                    local dx = slot.x - cockpit_x
                    local dy = slot.y - cockpit_y
                    if dx >= -47 and dx <= 46 and dy >= -40 and dy <= 4 then
                        slot.bounced = true
                        slot.vy = -slot.vy
                        slot.vx = (slot.x < cockpit_x) and -1.5 or 1.5
                        slot.bounce_timer = 30
                        self:damage(1, nil, "falling_platform")
                    end
                end
            else
                -- Lead player standing & moving (or landing) on platform top face primes it to drop (boss_5.c:1138-1147)
                local occupied = false
                if lead and not lead.dead and not lead.in_air and lead.standing_on_object then
                    local hw = lead.half_width or 8
                    local hh = lead.half_height or 16
                    local grav = lead.gravity_flipped
                    local foot_y = grav and (lead.y - hh) or (lead.y + hh)
                    local surf_y = grav and (slot.y + 8) or (slot.y - 8)
                    if (lead.x + hw) >= (slot.x - 23) and (lead.x - hw) <= (slot.x + 24)
                        and math.abs(foot_y - surf_y) <= 3 then
                        occupied = true
                        if lead_was_air or (lead.speed_x or 0) ~= 0 or (lead.speed_y or 0) ~= 0 or (lead.ground_speed or 0) ~= 0 then
                            slot.stepped = true
                        end
                    end
                end
                if (slot.stepped and not occupied) or self.defeated then
                    slot.falling = true
                    slot.defeat_flicker = self.defeated and true or false
                    slot.stepped = false
                    slot.vy = 0.0
                    if part then
                        part:set_box("solid", nil)
                    end
                end
                if part then
                    local jitter = (slot.stepped and not slot.falling) and (((self.timer % 4) < 2) and 1 or -1) or 0
                    part:set_pos(slot.x + jitter, slot.y)
                end
            end

            -- Cull platforms outside viewport (boss_5.c:1153,1214,1236)
            local screen_y = slot.y - cam_y
            local span_h = math.max(view_h, 160)
            if screen_y < -span_h or screen_y > span_h + 40 then
                free_platform(self, slot)
            end
        end
    end
end

-- Exact GBA upward-aimed extending mace attack (Boss5_UpdateMaceAttack, boss_5.c:667-808)
local function tick_mace_attack(self, lead)
    if self.cockpit_var ~= 2 then
        return
    end
    local I = sa3 and sa3.int

    if self.mace_phase == 0 then
        self.mace_timer = 60 -- 0x3C
        self.mace_phase = 10
        self.cockpit_timer = 1000 -- 0x3E8
        self.mace_ext = 0.0
        self.mace_ext_q = 0
        self.mace_spd = MACE_STEP_SPD
        self.mace_angle = 768 -- 0x300 = straight up (-90 deg)
        self.mace_rot_disp = 0
    elseif self.mace_phase == 10 then
        self.mace_timer = self.mace_timer - 1
        if self.mace_timer <= 0 then
            self:play_sound("se.boss_5.ice") -- SFX_BOSS5_MACE_ATTACK
            self.mace_timer = 10
            self.mace_phase = 100
        end
        if lead and not lead.dead and lead.y < (self.y - 24.0) then
            local x_i = I and I.i(I.q(self.x + (self.cockpit_ox or 0.0))) or math.floor(self.x + (self.cockpit_ox or 0.0))
            local y_i = math.floor(self.y) - 24
            local lx_i = (I and lead.x_q) and I.i(lead.x_q) or math.floor(lead.x)
            local ly_i = (I and lead.y_q) and I.i(lead.y_q) or math.floor(lead.y)
            local ang
            if I and I.atan2_1024 then
                ang = I.atan2_1024(ly_i - y_i, lx_i - x_i) % 1024
            else
                ang = math.floor((math.atan(ly_i - y_i, lx_i - x_i) * 1024.0 / TWO_PI) + 0.5) % 1024
            end
            self.mace_angle = ang
            local target_disp = (ang - 256) % 1024
            if angle_diff_1024(self.mace_rot_disp or 0, target_disp) < 0 then
                self.mace_rot_disp = ((self.mace_rot_disp or 0) + 4) % 1024
            else
                self.mace_rot_disp = ((self.mace_rot_disp or 0) - 4) % 1024
            end
        end
    elseif self.mace_phase == 100 then
        if self.mace_timer > 0 then
            self.mace_timer = self.mace_timer - 1
        else
            self.mace_ext_q = (self.mace_ext_q or 0) + 0x400
            self.mace_ext = self.mace_ext_q / 256.0
            if self.mace_ext_q >= 0x8C00 then
                self.mace_ext_q = 0x8C00
                self.mace_ext = MACE_MAX_EXT
                self.mace_timer = 60 -- 0x3C
                self.mace_phase = 200
            end
        end
    elseif self.mace_phase == 200 then
        self.mace_timer = self.mace_timer - 1
        if self.mace_timer <= 0 then
            self.mace_phase = 300
        end
    elseif self.mace_phase == 300 then
        self.mace_ext_q = (self.mace_ext_q or 0) - 0x400
        self.mace_ext = self.mace_ext_q / 256.0
        if self.mace_ext_q <= 0 then
            self.mace_ext_q = 0
            self.mace_ext = 0.0
            self.mace_spd = 0.0
            self.mace_phase = 1000
            self.cockpit_timer = 120 -- 0x78
        end
    elseif self.mace_phase == 1000 then
        local d = self.mace_rot_disp or 0
        if d ~= 0 then
            if d > 512 then
                d = d + 8
            else
                d = d - 8
            end
            if d > 1024 or d < 0 then
                d = 0
            end
            self.mace_rot_disp = d
        end
    end

    sync_mace_parts(self)
end

-- Exact GBA vertical shaft ascent cadence (Boss5_UpdateClimb, boss_5.c:889-980)
local function tick_vertical_climb(self, lead)
    if not self.vertical_climb then
        return
    end
    if lead and lead.dead then
        return
    end

    if self.climb_state == 0 then
        self.climb_step = 0
        self.climb_timer = 60 -- 0x3C
        self.climb_state = 20
    elseif self.climb_state == 20 then
        self.climb_timer = self.climb_timer - 1
        if self.climb_timer <= 0 then
            local g1 = self:get_part("gear_1")
            local g2 = self:get_part("gear_2")
            if g1 then g1:set_anim("boss_5_gear", 1) end
            if g2 then g2:set_anim("boss_5_gear", 2) end
            self.climb_timer = 1
            self.climb_state = 10
        end
    elseif self.climb_state == 10 then
        self.climb_timer = self.climb_timer - 1
        if self.climb_timer <= 0 then
            local boss_y_i = math.floor(self.y)
            local lead_y_i = (lead and sa3 and sa3.int and lead.y_q) and sa3.int.i(lead.y_q) or (lead and math.floor(lead.y) or boss_y_i)
            local dy = math.abs(boss_y_i - lead_y_i)
            if dy > 100 then -- 0x64
                self.climb_state = 150
            else
                self.climb_state = 100
            end
            self.climb_step = 0
            self:play_sound("se.boss_5.cannon") -- SFX_BOSS5_CLIMB
        end
    elseif self.climb_state == 100 or self.climb_state == 150 then
        self.y = self.y - ((self.climb_state == 150) and 1.0 or 0.5)
        self.climb_step = self.climb_step + 16
        if self.climb_step > 0x154 then
            self.climb_step = 0
            self.climb_timer = 1
            self.climb_state = 10
        end
    end
end

local def = {
    style = "arena",
    hp = 8,
    invuln_frames = INVULN_FRAMES,
    music = "mus.vs.boss",
    pinch_music = "mus.vs.boss_pinch",

    on_intro = function(self)
        self.origin_x = math.floor(self.x + 0.5)
        self.origin_y = math.floor(self.y + 0.5)
        self.min_x = self.origin_x - ARENA_HALF_W
        self.max_x = self.origin_x + ARENA_HALF_W
        self.orig_cam_max_y = (sa3 and sa3.camera and sa3.camera.max_y) or 1536
        self.timer = 0
        self.state_timer = 0
        self.combat_frames = 0
        self.hit_count = 0
        self.hurt_anim_timer = 0
        self.flash_qdelay = 0
        self.flash_phase = false
        self.flash_applied = nil
        self.cockpit_var = 0
        self.cockpit_timer = 0
        self.cockpit_angle = 0
        self.cockpit_ox = 0.0
        self.mace_phase = 0
        self.mace_timer = 0
        self.mace_ext = 0.0
        self.mace_ext_q = 0
        self.mace_spd = 0.0
        self.mace_angle = 768
        self.mace_rot_disp = 0
        self.climb_state = 0
        self.climb_timer = 0
        self.climb_step = 0
        self.combat_started = false
        self.prev_lead_in_air = false
        self.state = "wait_trigger"
        self.prev_y = self.y

        self.pinch_hp = is_easy_mode() and 3 or 4
        if is_easy_mode() and self.hp == 8 then
            self.hp = 6
        end

        if self.y > 0x300 and self.set_vertical_loop then
            self.vertical_climb = true
            self:set_vertical_loop(0x361, 0x200)
        end

        -- Drive gears at exact GBA +/-120, oy=0 (boss_5.c:183-200,830-838)
        self:add_part("gear_1", {
            anim = "boss_5_gear",
            variant = 0,
            ox = -GEAR_X_OFF,
            oy = 0,
            oam_order = 10,
            priority = 0,
        })
        self:add_part("gear_2", {
            anim = "boss_5_gear",
            variant = 0,
            ox = GEAR_X_OFF,
            oy = 0,
            oam_order = 10,
            priority = 0,
        })

        -- Horizontal rail end-caps mirrored left/right (boss_5.c:871-877)
        self:add_part("rail_l", {
            anim = "boss_5_rail",
            variant = 0,
            ox = 0,
            oy = 0,
            flip_h = false,
            oam_order = 18,
            priority = 0,
        })
        self:add_part("rail_r", {
            anim = "boss_5_rail",
            variant = 0,
            ox = 0,
            oy = 0,
            flip_h = true,
            oam_order = 18,
            priority = 0,
        })
        -- 23 repeating 8px rail segments spanning [-92..+84] (boss_5.c:879-886)
        for i = 1, RAIL_SEG_COUNT do
            self:add_part("rail_seg_" .. i, {
                anim = "boss_5_rail",
                variant = 1,
                ox = -92 + (i - 1) * 8,
                oy = 0,
                oam_order = 18,
                priority = 0,
            })
        end

        -- Mirrored full-width cockpit (boss_5.c:856-862 draws flip_h=true + flip_h=false)
        self:add_part("cockpit_l", {
            anim = "boss_5_cockpit",
            variant = 0,
            ox = 0,
            oy = 0,
            flip_h = false,
            oam_order = 17,
            priority = 0,
        })
        self:add_part("cockpit_r", {
            anim = "boss_5_cockpit",
            variant = 0,
            ox = 0,
            oy = 0,
            flip_h = true,
            oam_order = 17,
            priority = 0,
        })

        -- Eggman pilot at cockpit origin (boss_5_eggman origin={16,28}, boss_5.c:864-869)
        self:add_part("eggman", {
            anim = "boss_5_eggman",
            variant = 0,
            ox = 0,
            oy = 0,
            oam_order = 16,
            priority = 0,
        })

        -- Upward-extending mace chain + head (hidden until cockpit var == 2, boss_5.c:840-855)
        for i = 1, CHAIN_NODE_COUNT do
            self:add_part("mace_node_" .. i, {
                anim = "boss_5_mace_node",
                variant = 1,
                ox = 0,
                oy = -24,
                visible = false,
                oam_order = 19,
                priority = 0,
            })
        end
        self:add_part("mace_head", {
            anim = "boss_5_mace",
            variant = 0,
            ox = 0,
            oy = -24,
            visible = false,
            oam_order = 19,
            priority = 0,
        })

        -- Real climbable falling platforms (4 initial platforms from y=0x568, boss_5.c:297-302)
        self.platforms = {}
        self.plat_table_idx = 1
        self.plat_next_y = self.vertical_climb and 0x568 or (self.origin_y - 40)
        for _ = 1, INITIAL_PLATFORMS do
            spawn_next_platform(self)
        end
    end,

    on_update = function(self)
        local players = get_players()
        local lead = players[1]
        local I = sa3 and sa3.int

        if self.defeated then
            self.timer = (self.timer or 0) + 1
            apply_hit_flash(self, false)
            update_platforms(self, players, false, false)

            local st = self.defeat_stage
            if st == "fall_1" then
                set_players_ignore_input(players, true)
                self.defeat_timer = self.defeat_timer + 1
                self.defeat_vy = math.min(4.0, self.defeat_vy + 0.25)
                self.x = self.x + self.defeat_vx
                self.y = self.y + self.defeat_vy
                if self.defeat_vx < 0 and math.floor(self.x) <= self.origin_x then
                    self.defeat_vx = 0.0
                elseif self.defeat_vx > 0 and math.floor(self.x) >= self.origin_x then
                    self.defeat_vx = 0.0
                end
                if (self.defeat_timer % 2) == 1 then
                    local ang = gba_rand32() % 1024
                    local rad = gba_rand32() % 48
                    local ex = (I and I.cos) and (I.asr(I.cos(ang) * rad, 14)) or (math.cos(ang * TWO_PI / 1024.0) * rad)
                    local ey = (I and I.sin) and (I.asr(I.sin(ang) * rad, 14)) or (math.sin(ang * TWO_PI / 1024.0) * rad)
                    escape.spawn_effect_particle(self, 7, self.x + ex, self.y + ey, 0x400, ang, 0x14, 0x80)
                end
                if (self.defeat_timer % 64) == 0 then
                    self:play_sound("se.boss_hit") -- SFX_BOSS_EXPLOSION
                end
                if math.floor(self.y) > 0x596 then -- 1430 (boss_5.c:528)
                    self.defeat_vy = -6.0
                    self:screen_shake(0x800, 4, 0, -1, 0x91)
                    self.defeat_stage = "fall_2"
                end
            elseif st == "fall_2" then
                set_players_ignore_input(players, true)
                self.defeat_timer = self.defeat_timer + 1
                self.defeat_vy = self.defeat_vy + 0.125
                self.x = self.x + self.defeat_vx
                self.y = self.y + self.defeat_vy
                if (self.defeat_timer % 2) == 1 then
                    local ang = gba_rand32() % 1024
                    local rad = gba_rand32() % 32
                    local ex = (I and I.cos) and (I.asr(I.cos(ang) * rad, 14)) or (math.cos(ang * TWO_PI / 1024.0) * rad)
                    local ey = (I and I.sin) and (I.asr(I.sin(ang) * rad, 14)) or (math.sin(ang * TWO_PI / 1024.0) * rad)
                    escape.spawn_effect_particle(self, 7, self.x + ex, self.y + ey, 0x400, ang, 0x14, 0x20)
                end
                if (self.defeat_timer % 64) == 0 then
                    self:play_sound("se.boss_hit") -- SFX_BOSS_EXPLOSION
                end
                if math.floor(self.y) > 1600 then
                    self.defeat_delay = 60 -- 0x3C
                    self.defeat_stage = "pause_bottom"
                end
            elseif st == "pause_bottom" then
                set_players_ignore_input(players, true)
                self.defeat_delay = self.defeat_delay - 1
                if self.defeat_delay <= 0 then
                    self.defeat_delay = 180 -- 0xB4
                    self:play_sound("se.boss_hit") -- SFX_BOSS_EXPLOSION
                    self.defeat_stage = "bottom_explode"
                end
            elseif st == "bottom_explode" then
                set_players_ignore_input(players, true)
                if (self.defeat_delay % 2) == 1 then
                    local ang = (gba_rand32() % 256) + 0x280
                    local rad = gba_rand32() % 48
                    local ex = (I and I.cos) and (I.asr(I.cos(ang) * rad, 14)) or (math.cos(ang * TWO_PI / 1024.0) * rad)
                    local ey = (I and I.sin) and (I.asr(I.sin(ang) * rad, 14)) or (math.sin(ang * TWO_PI / 1024.0) * rad)
                    local spd_q = ((rad % 4) * 256) + 0x400
                    -- Exact GBA boss_5.c:579: bottom pit explosions at (0x514, 0x604) = (1300, 1540)
                    escape.spawn_effect_particle(self, 7, self.origin_x + ex, 0x604 + ey, spd_q, ang, 0x14, 0)
                end
                if (self.defeat_delay % 64) == 0 then
                    self:play_sound("se.boss_hit") -- SFX_BOSS_EXPLOSION
                end
                self.defeat_delay = self.defeat_delay - 1
                if self.defeat_delay <= 0 then
                    for i = 1, #self.platforms do
                        self.platforms[i].active = false
                        self:remove_part(self.platforms[i].name)
                    end
                    self.defeat_stage = "escape"
                    self.y = self.y - 16.0
                    escape.start_escape(self, {
                        zone = 5,
                        exact_c = true,
                        explode_frames = 150,
                        flee_vx = 1.0,
                        flee_vy = 0.0,
                        use_world_exit = true,
                        gemerl_ox = 0,
                        gemerl_oy = 16,
                        unlock_add_x = 480,
                        unlock_max_y = self.orig_cam_max_y,
                    })
                end
            elseif st == "escape" then
                if escape.tick_escape(self) then
                    set_players_ignore_input(players, false)
                    self:destroy()
                end
            end
            return
        end

        self.timer = self.timer + 1

        -- Sync Lua platform coordinates when vertical loop wraps (+0x200 in mod_bosses_runtime.c)
        if self.prev_y and self.y > self.prev_y + 256 then
            local dy = 0x200
            self.plat_next_y = self.plat_next_y + dy
            for i = 1, #self.platforms do
                if self.platforms[i].active then
                    self.platforms[i].y = self.platforms[i].y + dy
                end
            end
        end

        -- Pre-combat trigger wait (Boss5_TaskAwaitPlayers, boss_5.c:313-338)
        if self.state == "wait_trigger" then
            self:check_player_hits()
            update_platforms(self, players, false, false)

            local ready = (self.trigger_phase == nil or self.trigger_phase == 2)
            if ready then
                for i = 1, #players do
                    local p = players[i]
                    if p then
                        local px_i = (I and p.x_q) and I.i(p.x_q) or math.floor(p.x)
                        if px_i <= self.min_x or px_i >= self.max_x then
                            ready = false
                            break
                        end
                    end
                end
            end
            if ready then
                self.orig_cam_max_y = (sa3 and sa3.camera and sa3.camera.max_y) or self.orig_cam_max_y
                self:set_music("mus.vs.boss")
                self.state = "intro"
                self.state_timer = 0
            end
            self.prev_y = self.y
            return

        -- 180-frame intro taunt (Boss5_TaskIntro, boss_5.c:335-368)
        elseif self.state == "intro" then
            self.state_timer = self.state_timer + 1
            local eg = self:get_part("eggman")
            if self.state_timer == 60 and eg then
                eg:set_anim("boss_5_eggman", 1)
            elseif self.state_timer == 120 and eg then
                eg:set_anim("boss_5_eggman", 0)
            elseif self.state_timer >= 180 then
                self.state = "combat"
                self.state_timer = 0
                self.combat_frames = 0
                self.cockpit_timer = OPEN_DUR_BY_HP[self.hp] or 480
                self.climb_state = 0
                self.climb_timer = 1
                self.mace_phase = 0
                enable_combat_hazards(self, true)
                if self.vertical_climb and self.set_vertical_cam_span then
                    self:set_vertical_cam_span(0x513, 180, 200, 20)
                end
            end
            self:check_player_hits()
            update_platforms(self, players, true, false)
            self.prev_y = self.y
            return
        end

        -- Active combat (Boss5_TaskBattle, boss_5.c:370-472)
        self.combat_frames = self.combat_frames + 1
        tick_vertical_climb(self, lead)

        local eg = self:get_part("eggman")
        if self.hurt_anim_timer > 0 then
            self.hurt_anim_timer = self.hurt_anim_timer - 1
            apply_hit_flash(self, true)
            if self.hurt_anim_timer == 0 then
                apply_hit_flash(self, false)
                if eg then eg:set_anim("boss_5_eggman", 0) end
            end
            if self.cockpit_timer > 0 then
                self.cockpit_timer = self.cockpit_timer - 1
            end
        else
            -- Decrement cockpit timer & advance mace attack while closed (boss_5.c:403-439)
            local transition = false
            if self.cockpit_timer <= 0 then
                transition = true
            else
                self.cockpit_timer = self.cockpit_timer - 1
                tick_mace_attack(self, lead)
                if self.cockpit_timer <= 0 then
                    transition = true
                end
            end

            if transition then
                if self.cockpit_var == 0 then
                    self.cockpit_timer = 8
                    set_cockpit_variant(self, 1)
                elseif self.cockpit_var == 1 then
                    self.cockpit_timer = 0x104
                    self.mace_phase = 0
                    self.mace_ext = 0.0
                    self.mace_ext_q = 0
                    self.mace_spd = 0.0
                    self.mace_angle = 768
                    self.mace_rot_disp = 0
                    set_cockpit_variant(self, 2)
                    sync_mace_parts(self)
                elseif self.cockpit_var == 2 then
                    self.cockpit_timer = 8
                    set_cockpit_variant(self, 3)
                else
                    self.cockpit_timer = OPEN_DUR_BY_HP[self.hp] or 180
                    set_cockpit_variant(self, 0)
                    if eg then eg:set_anim("boss_5_eggman", 0) end
                end
            end

            -- Horizontal cockpit oscillation along rail when open (Boss5_UpdateHover, boss_5.c:1414-1420)
            if self.cockpit_var == 0 then
                local step = math.floor(((9 - (self.hp or 8)) * 3) / 2)
                self.cockpit_angle = (self.cockpit_angle + step) % 1024
                if I and I.sin and I.asr then
                    self.cockpit_ox = I.asr(I.sin(self.cockpit_angle) * 31, 5) / 256.0
                else
                    self.cockpit_ox = math.sin(self.cockpit_angle * TWO_PI / 1024.0) * 62.0
                end
                sync_cockpit_x(self)
            end
        end

        self:check_player_hits()
        update_platforms(self, players, true, true)

        -- Bottom-of-camera death check during active vertical climb combat (boss_5.c:456-467)
        if self.vertical_climb and self.combat_frames > 1
            and sa3 and sa3.stage and sa3.stage.state == 3 then
            local p = sa3.player()
            if p and not p.dead and sa3.camera and math.floor(p.y) > sa3.camera.max_y then
                local ms = p.move_state or 0
                if sa3.int.band(ms, 0x01000000) == 0 then
                    p:kill()
                end
            end
        end

        self.prev_y = self.y
    end,

    on_hit = function(self, player, part)
        self.hit_count = (self.hit_count or 0) + 1
        self.hurt_anim_timer = INVULN_FRAMES
        self.flash_qdelay = 0
        self.flash_phase = false
        apply_hit_flash(self, true)
        local eg = self:get_part("eggman")
        if eg then eg:set_anim("boss_5_eggman", 2) end
        self:play_sound("se.boss_hit")
        escape.play_hit_voice(self, self.hit_count)
        escape.check_pinch(self, self.pinch_hp or 4, "mus.vs.boss_pinch")
    end,

    on_defeat = function(self)
        self.hurt_anim_timer = 0
        apply_hit_flash(self, false)
        enable_combat_hazards(self, false)
        self.vertical_climb = false
        if self.set_vertical_loop then
            self:set_vertical_loop(false)
        end
        if sa3 and sa3.camera and self.orig_cam_max_y then
            sa3.camera.max_y = self.orig_cam_max_y
        end

        -- Boss5_FreezePlayersForDefeat (boss_5.c:988-1016): lock player input, halve speed, clear DEAD, eject to spin_launch_rise
        local players = get_players()
        local I = sa3 and sa3.int
        for i = 1, #players do
            local p = players[i]
            if p then
                p.ground_speed = (p.ground_speed or 0) * 0.5
                p.speed_x = (p.speed_x or 0) * 0.5
                if I then
                    local ms = I.bor(p.move_state or 0, MS_IGNORE_INPUT)
                    p.move_state = I.band(ms, I.bnot(MS_DEAD))
                end
                if p.set_state and I and I.band(p.move_state or 0, 4) == 0 then
                    p:set_state("spin_launch_rise")
                end
            end
        end
        self:screen_shake(0x800, 0x40, 0, -1, 0x91)

        -- Drop & flicker all standing platforms immediately (boss_5.c:1158-1166)
        for i = 1, #self.platforms do
            local slot = self.platforms[i]
            if slot.active and not slot.falling then
                slot.falling = true
                slot.defeat_flicker = true
                slot.stepped = false
                slot.vy = 0.0
                local part = self:get_part(slot.name)
                if part then
                    part:set_box("solid", nil)
                end
            end
        end

        -- Boss5_TaskDefeated (boss_5.c:492-608): detach cockpit from rail & hide gears/rails/mace
        for _, name in ipairs({ "gear_1", "gear_2", "rail_l", "rail_r", "mace_head" }) do
            local pt = self:get_part(name)
            if pt then
                pt:set_visible(false)
                pt:set_box("attack", nil)
            end
        end
        for i = 1, RAIL_SEG_COUNT do
            local pt = self:get_part("rail_seg_" .. i)
            if pt then pt:set_visible(false) end
        end
        for i = 1, CHAIN_NODE_COUNT do
            local pt = self:get_part("mace_node_" .. i)
            if pt then
                pt:set_visible(false)
                pt:set_box("attack", nil)
            end
        end

        self.x = self.x + (self.cockpit_ox or 0.0)
        self.cockpit_ox = 0.0
        sync_cockpit_x(self)

        local eg = self:get_part("eggman")
        if eg then
            eg:set_visible(self.cockpit_var == 0)
            eg:set_anim("boss_5_eggman", 2)
        end

        self.defeat_vx = (math.floor(self.x) > self.origin_x) and -1.0 or 1.0
        self.defeat_vy = -4.0
        self.defeat_timer = 0
        self.defeat_delay = 0
        self.defeat_stage = "fall_1"
    end,

    on_despawn = function(self)
        set_players_ignore_input(get_players(), false)
    end,
}

if sa3 and sa3.bosses and sa3.bosses.add then
    sa3.bosses.add("boss_5", def)
end

return def
