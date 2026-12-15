-- Zone 5 Boss: Egg Chaser (Twinkle Snow) — Full GBA-faithful Lua port
-- Ported from src/game/sa3/bosses/boss_5.c.
--
-- GBA C sprites (CreateEggChaserBoss / sub_80728B4 / Task_48_8072EF0):
--   - gear_1, gear_2:    boss_5_gear (1242, var 0 idle / 1-2 spin), ox = +/-120, oy = 0, OAM 10, prio 0
--   - rail_l, rail_r:    boss_5_rail (1243, var 0, normal + flip_h), ox = 0, oy = 0, OAM 18, prio 0
--   - rail_seg_1..23:    boss_5_rail (1243, var 1), ox = -92 + (i-1)*8, oy = 0, OAM 18, prio 0
--   - cockpit_l, _r:     boss_5_cockpit (1239, var 0..3, normal + flip_h), ox = osc, oy = 0, OAM 17, prio 0
--   - eggman:            boss_5_eggman (1244, var 0 idle / 1 laugh / 2 hit), ox = osc, oy = 0, OAM 16, prio 0
--   - mace_node_1..8:    boss_5_mace_node (1241, var 1), OAM 19, prio 0 (visible only when cockpit var == 2)
--   - mace_head:         boss_5_mace (1240, var 0), OAM 19, prio 0 (visible only when cockpit var == 2)
--   - plat_1..12:        boss_5_falling_platform (1247, var 0), OAM 24, prio 1, solid climbable platforms

local escape = require("bosses/eggman_escape")

local TWO_PI = math.pi * 2.0
local INVULN_FRAMES = 122 -- 0x7A in boss_5.c:1032
local ARENA_HALF_W = 148 -- [1152..1448] around spawn 1300
local GEAR_X_OFF = 120 -- boss_5.c:830,835,1328,1330
local RAIL_SEG_COUNT = 23 -- boss_5.c:879-886: -0x5C (-92), step +8
local CHAIN_NODE_COUNT = 8
local MAX_PLATFORMS = 12
local INITIAL_PLATFORMS = 4 -- CHASER_PLATFORMS_MAX_ACTIVE in boss_5.c:19,299
local MACE_MAX_EXT = 140.0 -- 0x8C00 / 256 in boss_5.c:737
local MACE_STEP_SPD = 4.0 -- 0x400 / 256 in boss_5.c:704

-- Exact gUnknown_080D58CC[hp] open-cockpit durations (frames) from baserom_sa3.gba @ 0x0D58CC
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

-- Parts affected by ANIM_PALETTE_BOSS_5_A (recolors boss_5_cockpit & boss_1_hammer_head)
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

local function set_cockpit_variant(self, var)
    self.cockpit_var = var
    local cl = self:get_part("cockpit_l")
    local cr = self:get_part("cockpit_r")
    if cl then cl:set_anim("boss_5_cockpit", var) end
    if cr then cr:set_anim("boss_5_cockpit", var) end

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
    for i = 1, CHAIN_NODE_COUNT do
        local node = self:get_part("mace_node_" .. i)
        if node then
            node:set_visible(mace_vis)
            if mace_vis then
                node:set_box("attack", { x1 = -4, y1 = -4, x2 = 4, y2 = 4 })
            else
                node:set_box("attack", nil)
            end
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
    local rad = (self.mace_angle or 768) * TWO_PI / 1024.0
    local ca = math.cos(rad)
    local sa = math.sin(rad)
    local ext = self.mace_ext or 0.0

    for i = 1, CHAIN_NODE_COUNT do
        local t = (i - 1) / CHAIN_NODE_COUNT
        local node = self:get_part("mace_node_" .. i)
        if node then
            node:set_offset(base_x + ca * ext * t, base_y + sa * ext * t)
        end
    end
    local mace = self:get_part("mace_head")
    if mace then
        mace:set_offset(base_x + ca * ext, base_y + sa * ext)
    end
end

local function enable_combat_hazards(self, enabled)
    -- GBA boss_5.c:194 leaves sprGears hitboxes[0].index == -1 (visual only); only cockpit hurts on contact
    local cl = self:get_part("cockpit_l")
    if enabled then
        if cl then cl:set_box("attack", { x1 = -23, y1 = -32, x2 = 23, y2 = -4 }) end
    else
        if cl then cl:set_box("attack", nil) end
    end
end

local function spawn_next_platform(self)
    local slot = nil
    for i = 1, MAX_PLATFORMS do
        if not self.platforms[i].active then
            slot = self.platforms[i]
            break
        end
    end
    if not slot then
        return false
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
    local part = self:get_part(slot.name)
    if part then
        part:set_visible(false)
        part:set_box("solid", nil)
    end
end

local function update_platforms(self, players, allow_spawn, allow_damage)
    local cam_y = (sa3 and sa3.camera and sa3.camera.y) or 0
    local view_h = (sa3 and sa3.camera and sa3.camera.view_height) or 160

    -- Spawn platforms ahead of the rising camera (sub_8073570, boss_5.c:1354-1364)
    if allow_spawn and self.plat_next_y > cam_y then
        spawn_next_platform(self)
    end

    local cockpit_x = self.x + (self.cockpit_ox or 0.0)
    local cockpit_y = self.y
    local cockpit_open = (self.cockpit_var == 0)
    local lead = players[1]

    for i = 1, MAX_PLATFORMS do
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
                slot.vy = slot.vy + 0.125 -- +0x20 / 256 (boss_5.c:1148)
                slot.y = slot.y + slot.vy
                if part then
                    part:set_pos(slot.x, slot.y)
                end
                -- Falling platform hitting open cockpit damages Egg Chaser (boss_5.c:1151-1168)
                -- Platform box {-23,-8,24,8} vs Cockpit box {-23,-32,23,-4}
                if cockpit_open and not self.defeated and self.hurt_anim_timer == 0 then
                    local dx = slot.x - cockpit_x
                    local dy = slot.y - cockpit_y
                    if dx >= -47 and dx <= 46 and dy >= -40 and dy <= 4 then
                        slot.bounced = true
                        slot.vy = -math.abs(slot.vy)
                        slot.vx = (slot.x < cockpit_x) and -1.5 or 1.5
                        slot.bounce_timer = 30
                        if allow_damage then
                            self:damage(1, nil, "falling_platform")
                        end
                    end
                end
            else
                -- Lead player standing & moving on platform primes it to drop (boss_5.c:1098-1107)
                local occupied = false
                if lead and not lead.dead and not lead.in_air then
                    if math.abs(lead.x - slot.x) <= 28 and lead.y >= slot.y - 30 and lead.y <= slot.y + 4 then
                        occupied = true
                        if (lead.speed_x or 0) ~= 0 or (lead.speed_y or 0) ~= 0 or (lead.ground_speed or 0) ~= 0 then
                            slot.stepped = true
                        end
                    end
                end
                if slot.stepped and not occupied then
                    slot.falling = true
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

            -- Cull platforms outside viewport (boss_5.c:1111,1190)
            local screen_y = slot.y - cam_y
            local cull_max = math.max(200, view_h + 40)
            if screen_y < -160 or screen_y > cull_max then
                free_platform(self, slot)
            end
        end
    end
end

-- Exact GBA upward-aimed extending mace attack (sub_80725FC, boss_5.c:661-802)
local function tick_mace_attack(self, lead)
    if self.cockpit_var ~= 2 then
        return
    end

    if self.mace_phase == 0 then
        self.mace_timer = 60 -- 0x3C
        self.mace_phase = 10
        self.cockpit_timer = 1000 -- 0x3E8
        self.mace_ext = 0.0
        self.mace_spd = MACE_STEP_SPD
        self.mace_angle = 768 -- 0x300 = straight up (-90 deg)
    elseif self.mace_phase == 10 then
        self.mace_timer = self.mace_timer - 1
        if self.mace_timer <= 0 then
            self:play_sound("se.boss_5.ice") -- SE_560
            self.mace_timer = 10
            self.mace_phase = 100
        end
        if lead and not lead.dead and lead.y < self.y - 24 then
            local dx = lead.x - (self.x + (self.cockpit_ox or 0.0))
            local dy = lead.y - (self.y - 24.0)
            local ang = math.floor((math.atan(dy, dx) * 1024.0 / TWO_PI) + 0.5) % 1024
            self.mace_angle = ang
        end
    elseif self.mace_phase == 100 then
        if self.mace_timer > 0 then
            self.mace_timer = self.mace_timer - 1
        else
            self.mace_ext = self.mace_ext + self.mace_spd
            if self.mace_ext >= MACE_MAX_EXT then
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
        self.mace_ext = self.mace_ext - self.mace_spd
        if self.mace_ext <= 0.0 then
            self.mace_ext = 0.0
            self.mace_spd = 0.0
            self.mace_phase = 1000
            self.cockpit_timer = 120 -- 0x78
        end
    end

    sync_mace_parts(self)
end

-- Exact GBA vertical shaft ascent cadence (sub_8072B80, boss_5.c:889-980)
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
            local dy = lead and math.abs(self.y - lead.y) or 0
            if dy > 100 then -- 0x64
                self.climb_state = 150
            else
                self.climb_state = 100
            end
            self.climb_step = 0
            self:play_sound("se.boss_5.cannon") -- SE_559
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
        self.origin_x = self.x
        self.origin_y = self.y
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
        self.mace_spd = 0.0
        self.mace_angle = 768
        self.climb_state = 0
        self.climb_timer = 0
        self.climb_step = 0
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
        for i = 1, MAX_PLATFORMS do
            local name = "plat_" .. i
            self.platforms[i] = {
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
        for _ = 1, INITIAL_PLATFORMS do
            spawn_next_platform(self)
        end
    end,

    on_update = function(self)
        if self.defeated then
            apply_hit_flash(self, false)
            if escape.tick_escape(self) then
                self:destroy()
            end
            return
        end

        self.timer = self.timer + 1

        -- Sync Lua platform coordinates when vertical loop wraps (+0x200 in mod_bosses_runtime.c)
        if self.prev_y and self.y > self.prev_y + 256 then
            local dy = 0x200
            self.plat_next_y = self.plat_next_y + dy
            for i = 1, MAX_PLATFORMS do
                if self.platforms[i].active then
                    self.platforms[i].y = self.platforms[i].y + dy
                end
            end
        end

        local players = get_players()
        local lead = players[1]

        -- Pre-combat trigger wait (Task_Chaser_8071D68, boss_5.c:308-333)
        if self.state == "wait_trigger" then
            self:check_player_hits()
            update_platforms(self, players, false, false)

            local ready = (self.trigger_phase == nil or self.trigger_phase == 2)
            if ready then
                for i = 1, #players do
                    local p = players[i]
                    if p and not p.dead and (p.x <= self.min_x or p.x >= self.max_x) then
                        ready = false
                        break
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

        -- 180-frame intro taunt (Task_Chaser_8071DF8, boss_5.c:335-368)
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

        -- Active combat (Task_Chaser_8071E94, boss_5.c:370-472)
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
                    self.mace_spd = 0.0
                    self.mace_angle = 768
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

            -- Horizontal cockpit oscillation along rail when open (sub_80735C4, boss_5.c:1366-1372)
            if self.cockpit_var == 0 then
                local step = math.floor(((9 - (self.hp or 8)) * 3) / 2)
                self.cockpit_angle = (self.cockpit_angle + step) % 1024
                self.cockpit_ox = math.sin(self.cockpit_angle * TWO_PI / 1024.0) * 62.0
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

    on_phase_change = function(self, phase)
        self:play_sound("se.boss_5.ice")
        self:screen_shake(0x600, 0x10, 0x18)
    end,

    on_defeat = function(self)
        self.hurt_anim_timer = 0
        apply_hit_flash(self, false)
        self.vertical_climb = false
        if self.set_vertical_loop then
            self:set_vertical_loop(false)
        end
        escape.start_escape(self, {
            zone = 5,
            explode_frames = 90,
            flee_frames = 120,
            unlock_add_x = 480,
            unlock_max_y = self.orig_cam_max_y,
        })
    end,
}

if sa3 and sa3.bosses and sa3.bosses.add then
    sa3.bosses.add("boss_5", def)
end

return def
