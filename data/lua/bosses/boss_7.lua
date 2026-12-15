-- Zone 7 Boss: Egg Gravity (Chaos Angel) — Full GBA-faithful Lua port
-- Ported from src/game/sa3/bosses/boss_7.c.
--
-- GBA C sprites (CreateEggGravity / sub_8076328 / Task_4C_A_8076618 / Task_100_8076B58):
--   - cockpit:       boss_7_cockpit (1256, var 0..3), ox=0, oy=0, OAM 21, prio 1 (attack box)
--   - eggman:        boss_7_eggman_rotated (1259), boss_7_eggman (1260),
--                    boss_7_eggman_y_flipped (1261), ox=0, oy=0, OAM 20, prio 1
--   - gemerl:        boss_7_gemerl (1257, var 0..4), docked to sphere floor, OAM 22, prio 1 (hurtbox)
--   - chain_0..20:   boss_7_rail_chain (1258, var 0), 21-link spring floor [872..1192], OAM 23, prio 1
--   - tube_1..4:     boss_7_tunnel (962, var 0) at gUnknown_080D59EC, OAM 8, prio 0

local escape = require("bosses/eggman_escape")

local MS_GRAVITY_SWITCHED = 0x00010000
local MS_IGNORE_INPUT = 0x08000000
local MS_DEAD = 0x00000100
local ARENA_HALF_W = 200 -- [832..1232] around spawn (1032, 585)
local CHAIN_COUNT = 21 -- indices 0..20 spanning origin_x - 160 .. origin_x + 160 (step 16)
local HURT_FLASH_FRAMES = 58 -- 0x3A in boss_7.c:711-712

-- Corner gravity tube offsets relative to (1032, 585) matching gUnknown_080D59EC:
-- (852, 553), (852, 615), (1211, 553), (1211, 615)
local TUBE_OFFSETS = {
    { -180, -32 },
    { -180,  30 },
    {  179, -32 },
    {  179,  30 },
}

-- Exact gUnknown_080D5954[hp] / 256 horizontal patrol speeds (px/f)
local PATROL_SPEED_BY_HP = {
    [0] = 0.0,
    [1] = 1.75, -- 448 / 256
    [2] = 1.5,  -- 384 / 256
    [3] = 1.25, -- 320 / 256
    [4] = 1.25, -- 320 / 256
    [5] = 1.0,  -- 256 / 256
    [6] = 1.0,  -- 256 / 256
    [7] = 1.0,  -- 256 / 256
    [8] = 1.0,  -- 256 / 256
}

-- Exact gUnknown_080D5940[hp] action check cooldowns (frames)
local ACTION_CD_BY_HP = {
    [0] = 60,
    [1] = 60,
    [2] = 120,
    [3] = 120,
    [4] = 120,
    [5] = 120,
    [6] = 180,
    [7] = 180,
    [8] = 180,
}

-- Exact gUnknown_080D5978 distance bands: { max_dx, act_prob/10000, slam_prob/10000 }
local ACTION_TABLE = {
    {   32, 6000, 5000 },
    {   64, 8000, 5000 },
    {   96, 8000, 6000 },
    { 1000, 6000, 7000 },
}

-- Exact gUnknown_080D5904 Eggman animation table (0-indexed matching boss_7.c)
local EGGMAN_ANIMS = {
    [0] = { "boss_7_eggman_rotated", 0 },   -- idle normal
    [1] = { "boss_7_eggman_rotated", 1 },   -- idle inverted
    [2] = { "boss_7_eggman_rotated", 2 },   -- 90-deg flip inverted -> normal
    [3] = { "boss_7_eggman_rotated", 3 },   -- 90-deg flip normal -> inverted
    [4] = { "boss_7_eggman", 0 },           -- laugh normal
    [5] = { "boss_7_eggman", 1 },           -- hit normal
    [6] = { "boss_7_eggman", 2 },           -- defeat normal
    [7] = { "boss_7_eggman_y_flipped", 0 }, -- laugh inverted
    [8] = { "boss_7_eggman_y_flipped", 1 }, -- hit inverted
    [9] = { "boss_7_eggman_y_flipped", 2 }, -- defeat inverted
}

local function gba_rand32()
    if sa3 and sa3.int and sa3.int.rand32 then
        return sa3.int.rand32()
    end
    return math.random(0, 0x7FFFFFFF)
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

local function set_eggman_anim(self, idx)
    local entry = EGGMAN_ANIMS[idx]
    local eg = self:get_part("eggman")
    if eg and entry then
        eg:set_anim(entry[1], entry[2])
    end
end

-- Exact GBA 58-frame (0x3A) hit flash (ANIM_PALETTE_BOSS_7_A/B, boss_7.c:711-712)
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

    local cp = self:get_part("cockpit")
    if cp then
        cp:set_colors(active and (show_a and "palette_boss_7_a" or "palette_boss_7_a_2") or nil)
    end
    local eg = self:get_part("eggman")
    if eg then
        eg:set_colors(active and (show_a and "palette_boss_2_b" or "boss_3_eggman") or nil)
    end
end

-- Map world X to sphere-chain link index [0..20] (boss_7.c:1167-1178,1837-1848)
local function world_x_to_chain_idx(self, wx)
    local base_x = self.origin_x - 168 -- 1032 - 168 = 864 (0x360)
    local idx = math.floor((wx - base_x) / 16)
    if idx < 0 then idx = 0 elseif idx > CHAIN_COUNT - 1 then idx = CHAIN_COUNT - 1 end
    return idx
end

local function is_chain_settled(self)
    for i = 0, CHAIN_COUNT - 1 do
        if math.abs(self.chain_y[i]) > 0.25 or math.abs(self.chain_vy[i]) > 0.05 then
            return false
        end
    end
    return true
end

-- Trigger cosine-interpolated spring shockwave on the 21-link sphere floor (sub_8077238)
local function trigger_chain_wave(self, dir_down, wx, impulse, bounces)
    local idx = world_x_to_chain_idx(self, wx)
    if idx < 1 then idx = 1 elseif idx > CHAIN_COUNT - 2 then idx = CHAIN_COUNT - 2 end

    for i = 0, CHAIN_COUNT - 1 do
        self.chain_vy[i] = 0.0
    end
    self.chain_pivot = idx
    self.chain_bounces = bounces or 3
    if dir_down then
        self.chain_vy[idx] = impulse
        self.chain_acc = -0.5 -- -0x80 / 256
    else
        self.chain_vy[idx] = -impulse
        self.chain_acc = 0.5 -- +0x80 / 256
    end
end

-- Step the 21-link sphere-chain spring physics & sync sprites (sub_8076DD4 / Task_100_8076B58)
local function tick_chain_floor(self, players)
    if self.chain_broken then
        return
    end

    local sp0 = self.chain_pivot
    if sp0 and sp0 >= 1 and sp0 <= CHAIN_COUNT - 2 and math.abs(self.chain_vy[sp0]) > 0.001 then
        local prev_y = self.chain_y[sp0]
        self.chain_vy[sp0] = self.chain_vy[sp0] + self.chain_acc
        self.chain_y[sp0] = self.chain_y[sp0] + self.chain_vy[sp0]

        local crossed = (prev_y < 0 and self.chain_y[sp0] >= 0) or (prev_y > 0 and self.chain_y[sp0] <= 0)
        if crossed then
            if self.chain_bounces > 0 then
                self.chain_vy[sp0] = self.chain_vy[sp0] * 0.5
                self.chain_acc = -self.chain_acc
                self.chain_bounces = self.chain_bounces - 1
            else
                self.chain_vy[sp0] = 0.0
                self.chain_y[sp0] = 0.0
                self.chain_pivot = nil
            end
        end

        -- Cosine bell interpolation across left [1..sp0-1] and right [sp0+1..19] spans
        local peak = self.chain_y[sp0]
        for i = 1, sp0 - 1 do
            local frac = (sp0 - i) / sp0
            self.chain_y[i] = peak * 0.5 * (1.0 + math.cos(math.pi * frac))
        end
        local right_span = (CHAIN_COUNT - 1) - sp0
        for i = sp0 + 1, CHAIN_COUNT - 2 do
            local frac = (i - sp0) / right_span
            self.chain_y[i] = peak * 0.5 * (1.0 + math.cos(math.pi * frac))
        end
    else
        for i = 0, CHAIN_COUNT - 1 do
            self.chain_y[i] = 0.0
            self.chain_vy[i] = 0.0
        end
        self.chain_pivot = nil
    end

    self.chain_y[0] = 0.0
    self.chain_y[CHAIN_COUNT - 1] = 0.0

    -- Slam knockup on player standing near active wave pivot on opposite gravity side (boss_7.c:2001-2019)
    if self.chain_locked and self.chain_pivot and self.hp > 0 then
        local lead = players[1]
        if lead and not lead.dead and not lead.in_air and sa3 and sa3.int then
            local p_inv = (sa3.int.band(lead.move_state or 0, MS_GRAVITY_SWITCHED) ~= 0)
            local opposite = (self.inverted and not p_inv) or (not self.inverted and p_inv)
            local p_idx = world_x_to_chain_idx(self, lead.x)
            if opposite and math.abs(p_idx - self.chain_pivot) <= 3 then
                if lead.set_state then
                    lead:set_state("eject_spin_jump")
                end
                lead.speed_y = p_inv and 4.0 or -4.0
            end
        end
    end

    -- Sync all 21 sphere-chain link sprites
    local start_x = self.origin_x - 160 -- 1032 - 160 = 872
    for i = 0, CHAIN_COUNT - 1 do
        local link = self:get_part("chain_" .. i)
        if link then
            link:set_pos(start_x + i * 16, self.origin_y + self.chain_y[i])
        end
    end
end

local function update_cockpit_attack_box(self, enabled)
    local cp = self:get_part("cockpit")
    if not cp then
        return
    end
    if not enabled or self.defeated then
        cp:set_box("attack", nil)
        return
    end
    if self.inverted then
        cp:set_box("attack", { x1 = -22, y1 = 14, x2 = 22, y2 = 58 })
    else
        cp:set_box("attack", { x1 = -22, y1 = -58, x2 = 22, y2 = -14 })
    end
end

-- Apply steady normal (0) or inverted (1) orientation to cockpit, eggman, and docked gemerl
local function apply_orientation(self, inverted)
    self.inverted = inverted
    local idx = inverted and 1 or 0
    local cp = self:get_part("cockpit")
    local gm = self:get_part("gemerl")
    if cp then cp:set_anim("boss_7_cockpit", idx) end
    if gm then
        gm:set_anim("boss_7_gemerl", idx)
        gm:set_flip(false, false)
    end
    if (self.hurt_anim_timer or 0) == 0 then
        set_eggman_anim(self, idx)
    end
    update_cockpit_attack_box(self, self.state ~= "wait_trigger" and self.state ~= "wait_drop" and self.state ~= "intro")
end

-- Start 12-frame (0xC) 90-degree rotated gravity flip transition (boss_7.c:614-645)
local function start_flip_anim(self, to_inverted)
    self.inverted = to_inverted
    local var = to_inverted and 3 or 2
    local cp = self:get_part("cockpit")
    local gm = self:get_part("gemerl")
    if cp then cp:set_anim("boss_7_cockpit", var) end
    if gm then
        gm:set_anim("boss_7_gemerl", var)
        gm:set_flip(false, false)
    end
    set_eggman_anim(self, var)
end

-- Sync cockpit/eggman to (boss_x, rail_y + launch_y) and docked gemerl to (boss_x, rail_y) (sub_8076328)
local function sync_boss_to_chain(self)
    local idx = world_x_to_chain_idx(self, self.boss_x)
    local rail_y = self.origin_y + (self.chain_y[idx] or 0.0)
    self.x = self.boss_x
    self.y = rail_y + self.launch_y

    local gm = self:get_part("gemerl")
    if gm then
        gm:set_pos(self.boss_x, rail_y)
    end
end

-- Move Egg Gravity horizontally along the center rail within +/-140px (sub_80778D0, boss_7.c:2416-2436)
local function step_patrol_x(self, speed_override)
    local spd = speed_override or (PATROL_SPEED_BY_HP[self.hp] or 1.0)
    self.boss_x = self.boss_x + self.patrol_dir * spd
    if self.boss_x < self.origin_x - 140 then
        self.boss_x = self.origin_x - 140
        self.patrol_dir = 1
    elseif self.boss_x > self.origin_x + 140 then
        self.boss_x = self.origin_x + 140
        self.patrol_dir = -1
    end
end

-- Check player/Cheese hitting Gemerl's docked center clamp to launch Eggman (sub_8076420, boss_7.c:1199-1239)
local function check_gemerl_anchor_hit(self, players)
    if self.defeated or self.hp <= 0 then
        return false
    end
    local idx = world_x_to_chain_idx(self, self.boss_x)
    local rail_y = self.origin_y + (self.chain_y[idx] or 0.0)
    local x1 = self.boss_x - 11
    local x2 = self.boss_x + 11
    local y1, y2
    if self.inverted then
        y1 = rail_y - 23
        y2 = rail_y - 10
    else
        y1 = rail_y + 10
        y2 = rail_y + 23
    end

    if self.check_attack_overlap then
        local attacker, is_cheese = self:check_attack_overlap(x1, y1, x2, y2)
        if attacker then
            if not is_cheese then
                attacker.speed_y = self.inverted and -4.0 or 4.0
            end
            return true
        end
    end

    -- Non-attacking player touching Gemerl's anchor takes contact damage (boss_7.c:1230)
    if self.hurt_player then
        for i = 1, #players do
            local p = players[i]
            if p and not p.dead then
                if p.x + 8 >= x1 and p.x - 8 <= x2 and p.y + 16 >= y1 and p.y - 16 <= y2 then
                    self:hurt_player(p)
                    break
                end
            end
        end
    end
    return false
end

-- Ceiling/floor spike hazard during combat (Task_100_8076B58, boss_7.c:1530-1560)
local function check_spike_bounds(self, players)
    if not self.hurt_player or self.defeated then
        return
    end
    for i = 1, #players do
        local p = players[i]
        if p and not p.dead then
            if p.y > 0x2C8 or p.y < 0x1C8 then -- > 712 or < 456
                self:hurt_player(p)
            end
        end
    end
end

-- 4 corner gravity tubes toggling MOVESTATE_GRAVITY_SWITCHED (Task_4C_A_8076618, boss_7.c:1275-1425)
local function tick_gravity_tubes(self, players)
    local I = sa3 and sa3.int
    if not I then
        return
    end
    local left_x = self.origin_x - 168  -- 864
    local right_x = self.origin_x + 167 -- 1199
    local mid_y = self.origin_y - 1     -- 584
    local min_y = self.arena_min_y      -- 440

    for i = 1, #players do
        local p = players[i]
        if p and not p.dead then
            local idx = p.index or i
            local cd = self.tube_cd[idx] or 0
            if cd > 0 then
                self.tube_cd[idx] = cd - 1
                if self.tube_cd[idx] == 0 and not self.defeated then
                    p.move_state = I.band(p.move_state or 0, I.bnot(MS_IGNORE_INPUT))
                end
            elseif I.band(p.move_state or 0, MS_IGNORE_INPUT) == 0 and p.y >= min_y then
                local entered = false
                local exit_dir = 0
                local new_grav = false

                if p.x <= left_x then
                    entered = true
                    exit_dir = 1
                    new_grav = (p.y < mid_y)
                elseif p.x >= right_x then
                    entered = true
                    exit_dir = -1
                    new_grav = (p.y < mid_y)
                end

                if entered then
                    if new_grav then
                        p.move_state = I.bor(p.move_state or 0, MS_GRAVITY_SWITCHED)
                    else
                        p.move_state = I.band(p.move_state or 0, I.bnot(MS_GRAVITY_SWITCHED))
                    end
                    p.facing_left = (exit_dir < 0)
                    local dy = mid_y - p.y
                    if dy > 32 then dy = 32 elseif dy < -32 then dy = -32 end
                    p.y = mid_y + dy
                    p.x = (exit_dir > 0) and (left_x + 10) or (right_x - 10)
                    p.speed_x = exit_dir * 2.0
                    p.ground_speed = exit_dir * 2.0
                    p.speed_y = 0
                    p.move_state = I.bor(p.move_state or 0, MS_IGNORE_INPUT)
                    self.tube_cd[idx] = 4 -- 4 frames in boss_7.c:1350
                end
            end
        end
    end
end

local function clear_all_player_flags(players, clear_grav)
    local I = sa3 and sa3.int
    if not I then
        return
    end
    for i = 1, #players do
        local p = players[i]
        if p then
            local ms = I.band(p.move_state or 0, I.bnot(MS_IGNORE_INPUT))
            if clear_grav then
                ms = I.band(ms, I.bnot(MS_GRAVITY_SWITCHED))
            end
            p.move_state = ms
        end
    end
end

local def = {
    style = "arena",
    hp = 8,
    invuln_frames = HURT_FLASH_FRAMES, -- 0x3A (58f) in boss_7.c:711-712
    music = "mus.vs.7_boss",
    pinch_music = "mus.vs.7_boss_pinch",

    on_intro = function(self)
        self.origin_x = self.x -- 1032 (0x408)
        self.origin_y = self.y -- 585  (0x249)
        self.min_x = self.origin_x - ARENA_HALF_W -- 832
        self.max_x = self.origin_x + ARENA_HALF_W -- 1232
        self.arena_min_y = 440 -- 0x1B8
        self.arena_max_y = 728 -- 0x2D8
        self.boss_x = self.origin_x
        self.launch_y = 0.0
        self.launch_vy = 0.0
        self.patrol_dir = 1
        self.inverted = false
        self.state = "wait_trigger" -- wait_trigger -> wait_drop -> intro -> patrol / flip / slam / hit_launch / rapid_spin
        self.state_timer = 0
        self.sub_phase = 0
        self.action_cd = 0
        self.spin_step = 0
        self.spin_timer = 0
        self.spin_speed = 1.0
        self.hurt_anim_timer = 0
        self.flash_qdelay = 0
        self.flash_phase = false
        self.flash_applied = nil
        self.hit_count = 0
        self.tube_cd = {}
        self.chain_broken = false
        self.chain_locked = false
        self.chain_pivot = nil
        self.chain_acc = 0.0
        self.chain_bounces = 0
        self.chain_y = {}
        self.chain_vy = {}
        for i = 0, CHAIN_COUNT - 1 do
            self.chain_y[i] = 0.0
            self.chain_vy[i] = 0.0
        end

        self.pinch_hp = is_easy_mode() and 3 or 4
        if is_easy_mode() and self.hp == 8 then
            self.hp = 6
        end

        -- 4 corner gravity tubes (ANIM_BOSS_7_TUNNEL, OAM 8, priority 0 so they render in front of walls!)
        for i = 1, 4 do
            self:add_part("tube_" .. i, {
                anim = "boss_7_tunnel",
                variant = 0,
                x = self.origin_x + TUBE_OFFSETS[i][1],
                y = self.origin_y + TUBE_OFFSETS[i][2],
                oam_order = 8,
                priority = 0,
            })
        end

        -- Full 21-link solid sphere-chain floor spanning [872..1192] (Task_100_8076B58, boss_7.c:1494-1603)
        local start_x = self.origin_x - 160
        for i = 0, CHAIN_COUNT - 1 do
            self:add_part("chain_" .. i, {
                anim = "boss_7_rail_chain",
                variant = 0,
                x = start_x + i * 16,
                y = self.origin_y,
                solid = { x1 = -10, y1 = -11, x2 = 10, y2 = 11 },
                oam_order = 23,
                priority = 1,
            })
        end

        -- Main Egg Gravity cockpit (ANIM_BOSS_7_COCKPIT, OAM 21, prio 1; origin={24,60} sits above rail)
        self:add_part("cockpit", {
            anim = "boss_7_cockpit",
            variant = 0,
            ox = 0,
            oy = 0,
            oam_order = 21,
            priority = 1,
        })
        -- Eggman pilot (ANIM_BOSS_7_EGGMAN_ROTATED, OAM 20, prio 1; origin={16,52} shares cockpit origin)
        self:add_part("eggman", {
            anim = "boss_7_eggman_rotated",
            variant = 0,
            ox = 0,
            oy = 0,
            oam_order = 20,
            priority = 1,
        })
        -- Docked Gemerl center-clamp (ANIM_BOSS_7_GEMERL, OAM 22, prio 1; clamped directly to sphere floor!)
        self:add_part("gemerl", {
            anim = "boss_7_gemerl",
            variant = 0,
            x = self.origin_x,
            y = self.origin_y,
            oam_order = 22,
            priority = 1,
        })

        sync_boss_to_chain(self)
    end,

    on_update = function(self)
        if self.defeated then
            apply_hit_flash(self, false)
            if escape.tick_escape(self) then
                self:destroy()
            end
            return
        end

        local players = get_players()
        local lead = players[1]
        local I = sa3 and sa3.int

        -- Countdown 58-frame (0x3A) hit palette flash
        if self.hurt_anim_timer > 0 then
            self.hurt_anim_timer = self.hurt_anim_timer - 1
            apply_hit_flash(self, true)
            if self.hurt_anim_timer == 0 then
                apply_hit_flash(self, false)
            end
        end

        -- 1. Wait for TriggerBossOrGoal camera settle (Task_D8_8077764, boss_7.c:2346-2358)
        if self.state == "wait_trigger" then
            tick_chain_floor(self, players)
            sync_boss_to_chain(self)
            self:check_player_hits()
            if self.trigger_phase == nil or self.trigger_phase == 2 then
                self.state = "wait_drop"
                self.state_timer = 0
            end
            return

        -- 2. Wait for player to drop down the entry shaft (Task_D8_8075064, boss_7.c:414-474)
        elseif self.state == "wait_drop" then
            if I then
                for i = 1, #players do
                    local p = players[i]
                    if p and not p.dead then
                        local ms = p.move_state or 0
                        if I.band(ms, I.bor(MS_IGNORE_INPUT, MS_DEAD)) == 0 then
                            if p.y >= 215 then -- 0xD7 in boss_7.c:425
                                ms = I.bor(ms, MS_IGNORE_INPUT)
                                ms = I.band(ms, I.bnot(0x01000000))
                                p.move_state = ms
                                if p.run_state then
                                    p:run_state("spin_launch_rise") -- Player_800E67C (boss_7.c:433)
                                end
                            end
                        elseif I.band(ms, MS_IGNORE_INPUT) ~= 0 and p.y < 215 then
                            p.move_state = I.band(ms, I.bnot(MS_IGNORE_INPUT))
                        end
                        if p.x > 1190 then -- 0x4A6 in boss_7.c:438
                            p.x = 1190
                            p.speed_x = 0
                            p.ground_speed = 0
                        end
                    end
                end
            end

            tick_chain_floor(self, players)
            sync_boss_to_chain(self)
            self:check_player_hits()

            if lead and not lead.dead and lead.y > 549 then -- 0x225FF in boss_7.c:447
                self:lock_arena(self.min_x, self.max_x, self.arena_min_y, self.arena_max_y)
                self:set_music("mus.vs.7_boss")
                self.state = "intro"
                self.state_timer = 0
            end
            return

        -- 3. 127-frame intro sequence (Task_D8_8075204, boss_7.c:476-527)
        elseif self.state == "intro" then
            self.state_timer = self.state_timer + 1
            if self.state_timer == 30 then
                clear_all_player_flags(players, false)
            elseif self.state_timer == 67 then
                set_eggman_anim(self, 4) -- laugh normal
            elseif self.state_timer >= 127 then
                set_eggman_anim(self, 0) -- idle normal
                self.state = "patrol"
                self.state_timer = 0
                self.action_cd = 0
                update_cockpit_attack_box(self, true)
            end

            if I then
                for i = 1, #players do
                    local p = players[i]
                    if p and not p.dead and I.band(p.move_state or 0, MS_IGNORE_INPUT) ~= 0 and p.x >= 1190 then
                        p.x = 1190
                        p.speed_x = 0
                        p.ground_speed = 0
                    end
                end
            end

            tick_chain_floor(self, players)
            sync_boss_to_chain(self)
            self:check_player_hits()
            return
        end

        -- Active combat states
        tick_chain_floor(self, players)
        check_spike_bounds(self, players)

        -- 4. Patrol along center rail (Task_D8_8075324, boss_7.c:529-663)
        if self.state == "patrol" then
            step_patrol_x(self)
            sync_boss_to_chain(self)

            if check_gemerl_anchor_hit(self, players) then
                self.state = "hit_launch"
                self.sub_phase = 0
            else
                if self.action_cd > 0 then
                    self.action_cd = self.action_cd - 1
                end
                if self.action_cd <= 0 then
                    self.action_cd = ACTION_CD_BY_HP[self.hp] or 120
                    local p_inv = lead and I and (I.band(lead.move_state or 0, MS_GRAVITY_SWITCHED) ~= 0) or false
                    local opposite = (self.inverted and not p_inv) or (not self.inverted and p_inv)
                    if opposite and lead and not lead.dead then
                        local adx = math.abs(lead.x - self.boss_x)
                        local choice = 0
                        for k = 1, #ACTION_TABLE do
                            local band = ACTION_TABLE[k]
                            if adx <= band[1] then
                                if (gba_rand32() % 10000) <= band[2] then
                                    if (gba_rand32() % 10000) <= band[3] then
                                        choice = 1 -- bounce-slam
                                    else
                                        choice = 2 -- 12f gravity flip
                                    end
                                end
                                break
                            end
                        end
                        if choice == 1 then
                            self.state = "slam"
                            self.sub_phase = 0
                        elseif choice == 2 then
                            self.state = "flip"
                            self.state_timer = 12 -- 0xC in boss_7.c:614
                            start_flip_anim(self, not self.inverted)
                        end
                    end
                end
            end

        -- 5. 12-frame 90-degree rotated gravity flip (Task_D8_8075DA4, boss_7.c:950-983)
        elseif self.state == "flip" then
            self.state_timer = self.state_timer - 1
            if self.state_timer <= 0 then
                apply_orientation(self, self.inverted)
                if (gba_rand32() % 10000) < 3000 then
                    self.patrol_dir = -self.patrol_dir
                end
                self.state = "patrol"
            end
            sync_boss_to_chain(self)

        -- 6. Bounce-slam wave attack (Task_D8_8075C40, boss_7.c:884-948)
        elseif self.state == "slam" then
            if self.sub_phase == 0 then
                self.launch_vy = self.inverted and 6.0 or -6.0
                self.chain_locked = true
                self:play_sound("se.boss_7.claw") -- SE_564
                self.sub_phase = 10
            elseif self.sub_phase == 10 then
                if self.inverted then
                    self.launch_vy = self.launch_vy - 0.25
                    self.launch_y = self.launch_y + self.launch_vy
                    if self.launch_y < 0.0 then
                        self.launch_y = 0.0
                        self.launch_vy = 0.0
                        self.sub_phase = 20
                    end
                else
                    self.launch_vy = self.launch_vy + 0.25
                    self.launch_y = self.launch_y + self.launch_vy
                    if self.launch_y > 0.0 then
                        self.launch_y = 0.0
                        self.launch_vy = 0.0
                        self.sub_phase = 20
                    end
                end
            elseif self.sub_phase == 20 then
                if is_chain_settled(self) then
                    self:play_sound("se.boss_7.fire") -- SE_565
                    trigger_chain_wave(self, not self.inverted, self.boss_x, 8.0, 3)
                    self.sub_phase = 30
                end
            elseif self.sub_phase == 30 then
                if is_chain_settled(self) then
                    self.chain_locked = false
                    self.sub_phase = 0
                    self.state = "patrol"
                end
            end
            sync_boss_to_chain(self)

        -- 7. Player hit docked Gemerl anchor -> launch Eggman into spikes! (Task_D8_8075674, boss_7.c:665-795)
        elseif self.state == "hit_launch" then
            if self.sub_phase == 0 then
                local gm = self:get_part("gemerl")
                if gm then
                    gm:set_anim("boss_7_gemerl", 4) -- electric discharge (b7_gba_gravity_gemerl.png)
                    gm:set_flip(false, not self.inverted)
                end
                self.launch_vy = self.inverted and 6.0 or -6.0
                self.chain_locked = true
                self:play_sound("se.boss_7.claw") -- SE_564
                self.sub_phase = 10
            elseif self.sub_phase == 10 then
                self.launch_y = self.launch_y + self.launch_vy
                sync_boss_to_chain(self)
                local hit_spikes = (self.inverted and self.y > 0x2C8) or (not self.inverted and self.y < 456)
                if hit_spikes then
                    self.launch_vy = 0.0
                    self.sub_phase = 11
                    local gm = self:get_part("gemerl")
                    if gm then
                        gm:set_anim("boss_7_gemerl", self.inverted and 1 or 0)
                        gm:set_flip(false, false)
                    end
                    self:damage(1, nil, "spike_slam")
                end
            elseif self.sub_phase == 11 then
                local landed = false
                if self.inverted then
                    self.launch_vy = self.launch_vy - 0.25
                    self.launch_y = self.launch_y + self.launch_vy
                    if self.launch_y < 0.0 then
                        self.launch_y = 0.0
                        landed = true
                    end
                else
                    self.launch_vy = self.launch_vy + 0.25
                    self.launch_y = self.launch_y + self.launch_vy
                    if self.launch_y > 0.0 then
                        self.launch_y = 0.0
                        landed = true
                    end
                end
                if landed then
                    self.launch_vy = 0.0
                    self.sub_phase = 20
                    set_eggman_anim(self, self.inverted and 1 or 0)
                end
            elseif self.sub_phase == 20 then
                if is_chain_settled(self) then
                    self:play_sound("se.boss_7.fire") -- SE_565
                    trigger_chain_wave(self, not self.inverted, self.boss_x, 8.0, 3)
                    self.sub_phase = 30
                end
            elseif self.sub_phase == 30 then
                if is_chain_settled(self) then
                    self.chain_locked = false
                    self.sub_phase = 0
                    if self.hp > 0 and self.hp < 5 then
                        self.state = "rapid_spin"
                        self.spin_step = 0
                        self.spin_timer = 30
                    else
                        self.state = "patrol"
                    end
                end
            end
            sync_boss_to_chain(self)

        -- 8. Pinch rapid-spin patrol across rail (Task_D8_80759B4, boss_7.c:797-882)
        elseif self.state == "rapid_spin" then
            if self.spin_step == 0 then
                self.spin_timer = 1
                self.spin_step = 1
                self.patrol_dir = ((gba_rand32() % 2) == 0) and 1 or -1
                self.spin_speed = (self.hp > 1) and 2.0 or 4.0
            else
                step_patrol_x(self, self.spin_speed)
                self.spin_timer = self.spin_timer - 1
                if self.spin_timer <= 0 then
                    if (self.spin_step % 2) == 1 then
                        self.spin_timer = 12 -- 0xC
                        start_flip_anim(self, not self.inverted)
                    else
                        self.spin_timer = 4
                        apply_orientation(self, self.inverted)
                    end
                    self.spin_step = self.spin_step + 1
                    if self.spin_step > 20 then
                        apply_orientation(self, self.inverted)
                        self.state = "patrol"
                    end
                end
            end
            sync_boss_to_chain(self)
        end

        tick_gravity_tubes(self, players)
        self:check_player_hits()
    end,

    on_hit = function(self, player, part)
        self.hit_count = (self.hit_count or 0) + 1
        self.hurt_anim_timer = HURT_FLASH_FRAMES -- 58f (0x3A in boss_7.c:711-712)
        self.flash_qdelay = 0
        self.flash_phase = false
        apply_hit_flash(self, true)
        set_eggman_anim(self, self.inverted and 8 or 5)
        self:play_sound("se.boss_hit")
        escape.play_hit_voice(self, self.hit_count)
        escape.check_pinch(self, self.pinch_hp or 4, "mus.vs.7_boss_pinch")
    end,

    on_phase_change = function(self, phase)
        self:play_sound("se.boss_warning")
        self:screen_shake(0x800, 0x10, 0x24)
    end,

    on_defeat = function(self)
        self.hurt_anim_timer = 0
        apply_hit_flash(self, false)
        self.chain_broken = true
        for i = 0, CHAIN_COUNT - 1 do
            local link = self:get_part("chain_" .. i)
            if link then
                link:set_visible(false)
                link:set_box("solid", nil)
            end
        end
        self:play_sound("se.boss_7.slam") -- SE_566
        clear_all_player_flags(get_players(), true)
        -- Unlock gCamera.maxY = 980 (boss_7.c:1124) so player can drop to the Goal Ring at (1600, 888)
        escape.start_escape(self, {
            zone = 7,
            explode_frames = 100,
            flee_frames = 120,
            unlock_add_x = 480,
            unlock_max_y = 980,
        })
    end,

    on_despawn = function(self)
        clear_all_player_flags(get_players(), true)
    end,
}

if sa3 and sa3.bosses and sa3.bosses.add then
    sa3.bosses.add("boss_7", def)
end

return def
