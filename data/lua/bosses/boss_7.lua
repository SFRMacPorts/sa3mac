-- Zone 7 Boss: Egg Gravity (Chaos Angel) — Full GBA-faithful Lua port
-- Ported from src/game/sa3/bosses/boss_7.c.
--
-- GBA C sprites (Boss7_Create / Boss7_UpdateSprites / Boss7Tube_TaskPlayerEntry / Boss7Chain_TaskUpdate):
--   - cockpit:       boss_7_cockpit (1256, var 0..3), ox=0, oy=0, OAM 21, prio 1 (attack box)
--   - eggman:        boss_7_eggman_rotated (1259), boss_7_eggman (1260),
--                    boss_7_eggman_y_flipped (1261), ox=0, oy=0, OAM 20, prio 1
--   - gemerl:        boss_7_gemerl (1257, var 0..4), docked to sphere floor, OAM 22, prio 1 (hurtbox)
--   - chain_0..20:   boss_7_rail_chain (1258, var 0), 21-link spring floor [872..1192], OAM 23, prio 1
-- The chain's solid surface is the object "boss_7_chain" (objects/boss_7_chain.lua): the links here are pictures.
--   - tube_1..4:     boss_7_tunnel (962, var 0) at kBoss7TubePositions, OAM 8, prio 0

local escape = require("bosses/eggman_escape")

local MS_GRAVITY_SWITCHED = 0x00010000
local MS_IGNORE_INPUT = 0x08000000
local MS_DEAD = 0x00000100
local MS_1000000 = 0x01000000
local MS_TAG_ACTION_CHARGING = 0x00400000
local MS_TAG_ACTION_CHARGED = 0x00800000
local MS_4000 = 0x00004000
local ARENA_HALF_W = 200 -- [832..1232] around spawn (1032, 585)
local CHAIN_COUNT = 21 -- indices 0..20 spanning origin_x - 160 .. origin_x + 160 (step 16)
local HURT_FLASH_FRAMES = 58 -- 0x3A in boss_7.c:709-710

-- Player_CollideSolidSprite result bits: the player is on the surface their gravity pulls them onto, or hit
-- the far side of it with their head. The low byte is the signed push in pixels.
local CONTACT_STANDING = 0x10000
local CONTACT_HEAD = 0x20000
-- A player riding a link is pushed this far into it each frame before the collision sets them back on its
-- surface, so a link moving away never leaves them behind (boss_7.c:2191-2198).
local CHAIN_RIDE_PUSH_Q = 0x400
local TWO_PI = math.pi * 2.0

-- Exact kBoss7ChainImpulses[0..20] downward/upward spring impulses from baserom_sa3.gba @ 0x0D5998
local CHAIN_IMPULSE_TABLE = {
    [0] = 0,
    768, 1024, 1280, 1536, 1536, 1536, 1536, 1536, 1536, 1536,
    1536, 1536, 1536, 1536, 1536, 1536, 1280, 1024, 768, 0,
}

-- Corner gravity tube offsets relative to (1032, 585) matching kBoss7TubePositions:
-- (852, 553), (852, 615), (1211, 553), (1211, 615)
local TUBE_OFFSETS = {
    { -180, -32 },
    { -180,  30 },
    {  179, -32 },
    {  179,  30 },
}

-- Exact kBoss7SwingSpeeds[hp] / 256 horizontal patrol speeds (px/f)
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

-- Exact kBoss7AttackIntervals[hp] action check cooldowns (frames)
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

-- Exact kBoss7AttackChances distance bands: { max_dx, act_prob/10000, slam_prob/10000 }
local ACTION_TABLE = {
    {   32, 6000, 5000 },
    {   64, 8000, 5000 },
    {   96, 8000, 6000 },
    { 1000, 6000, 7000 },
}

-- Exact kBoss7AnimsEggman Eggman animation table (0-indexed matching boss_7.c)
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

-- PlayerTag_AbortCharge: drop a tag-action charge in progress and a completed one (the partner rejoins the leader)
local function abort_tag_charge(p)
    local I = sa3.int
    p:tag_effect_advance()
    p:stop_sound("tag_charging")
    if I.band(p.move_state, MS_TAG_ACTION_CHARGING) ~= 0 then
        p.tag_charge = 0
        p.move_state = I.band(p.move_state, I.bnot(MS_TAG_ACTION_CHARGING))
    end
    if I.band(p.move_state, MS_TAG_ACTION_CHARGED) ~= 0 then
        local partner = p.partner
        p.move_state = I.band(p.move_state, I.bnot(MS_TAG_ACTION_CHARGED))
        if partner then
            partner.x_q = p.x_q
            partner.y_q = p.y_q
            partner.move_state = I.band(partner.move_state, I.bnot(MS_1000000))
        end
    end
end

local function set_eggman_anim(self, idx)
    local entry = EGGMAN_ANIMS[idx]
    local eg = self:get_part("eggman")
    if eg and entry then
        eg:set_anim(entry[1], entry[2])
    end
end

-- Exact GBA 58-frame (0x3A) hit flash (ANIMATION_PALETTE_BOSS_7_A/B, boss_7.c:711-712)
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

-- Map world X to sphere-chain link index [0..20] (boss_7.c:1165-1178,1816-1828)
local function world_x_to_chain_idx(self, wx)
    local base_x = math.floor(self.origin_x) - 168 -- 1032 - 168 = 864 (0x360)
    local I = sa3 and sa3.int
    local idx
    if I and I.div then
        idx = I.div(math.floor(wx) - base_x, 16)
    else
        idx = math.floor((wx - base_x) / 16)
    end
    if idx < 0 then idx = 0 elseif idx > CHAIN_COUNT - 1 then idx = CHAIN_COUNT - 1 end
    return idx
end

-- Exact Boss7Chain_IsSettled (boss_7.c:1745-1802)
local function is_chain_settled(self)
    local zero_y = 0
    local zero_vy = 0
    for i = 0, CHAIN_COUNT - 1 do
        if self.chain_y_q[i] == 0 then
            zero_y = zero_y + 1
        end
        if self.chain_vy_q[i] == 0 then
            zero_vy = zero_vy + 1
        end
    end
    if zero_y == CHAIN_COUNT then
        self.chain_launch_link = 0
        return true
    end
    if zero_vy == CHAIN_COUNT then
        local max_abs = 0
        local max_idx = 0
        for i = 0, CHAIN_COUNT - 1 do
            local ay = math.abs(self.chain_y_q[i])
            if ay > max_abs then
                max_abs = ay
                max_idx = i
            end
        end
        if self.chain_y_q[max_idx] < 0 then
            self.chain_vy_q[max_idx] = 0x20
        else
            self.chain_vy_q[max_idx] = -0x20
        end
    end
    return false
end

-- Trigger cosine-interpolated spring shockwave on the 21-link sphere floor (Boss7Chain_ApplyImpulse, boss_7.c:1804-1845)
local function trigger_chain_wave(self, dir_down, wx, impulse_q, bounces)
    local idx = world_x_to_chain_idx(self, wx)
    for i = 0, CHAIN_COUNT - 1 do
        if i ~= idx then
            self.chain_vy_q[i] = 0
        end
    end
    self.chain_bounces = bounces or 3
    self.chain_launch_link = idx
    if dir_down then
        self.chain_vy_q[idx] = impulse_q + 1
        self.chain_acc_q = -0x80
    else
        self.chain_vy_q[idx] = -impulse_q + 1
        self.chain_acc_q = 0x80
    end
end

-- The leader's weight on the chain (the second half of Boss7Chain_HandlePlayer, boss_7.c:2246-2311): a link
-- sinks under them, the press moves with them from link to link, and the link they leave springs back.
local function update_chain_press(self, pl, idx, standing, fast_fall)
    local flipped = (pl.move_state & MS_GRAVITY_SWITCHED) ~= 0
    local prev_idx = self.chain_standing_idx

    if not standing then
        if prev_idx ~= -1 and self.chain_y_q[prev_idx] ~= 0 then
            for k = 0, CHAIN_COUNT - 1 do
                if k ~= prev_idx then
                    self.chain_vy_q[k] = 0
                end
            end
            if self.chain_vy_q[prev_idx] == 0 then
                self.chain_vy_q[prev_idx] = flipped and -0x20 or 0x20
            end
        end
        self.chain_standing_idx = -1
        return
    end

    local is_end_link = (idx == 0 or idx == CHAIN_COUNT - 1)
    if prev_idx == idx then
        -- Still on the same link: start it sinking, or hold it where it has settled.
        if not is_end_link and math.abs(self.chain_vy_q[idx]) <= 0x80 and math.abs(self.chain_y_q[idx]) <= 0xE00 then
            if self.chain_y_q[idx] ~= 0 then
                self.chain_vy_q[idx] = -self.chain_acc_q
            elseif flipped then
                self.chain_vy_q[idx] = -0x400
                self.chain_acc_q = 0x80
            else
                self.chain_vy_q[idx] = 0x400
                self.chain_acc_q = -0x80
            end
        end
    elseif (prev_idx ~= -1 and math.abs(self.chain_y_q[prev_idx]) <= 0xE00) or fast_fall then
        -- Stepped onto another link, or landed hard: the press moves to this link.
        if not is_end_link then
            for k = 0, CHAIN_COUNT - 1 do
                if k ~= idx then
                    self.chain_vy_q[k] = 0
                end
            end
            if not fast_fall and math.abs(self.chain_y_q[idx]) <= 0xDFF then
                self.chain_vy_q[idx] = 0x400
            else
                self.chain_vy_q[idx] = CHAIN_IMPULSE_TABLE[idx] + 1
            end
            self.chain_pressed_link = idx
            if flipped then
                self.chain_vy_q[idx] = -self.chain_vy_q[idx]
                self.chain_acc_q = 0x80
            else
                self.chain_acc_q = -0x80
            end
        end
    end
    self.chain_standing_idx = idx
end

-- Take the chain's solid surface away, first dropping any of `players` standing on it.
local function remove_chain_surface(self, players)
    local surface = self.chain_surface
    if surface and surface:is_alive() then
        for _, player in pairs(players or {}) do
            surface:release(player)
        end
        surface:despawn()
    end
    self.chain_surface = nil
end

-- One player against the chain (Boss7Chain_HandlePlayer, boss_7.c:2130-2312). The chain is one solid surface
-- (the GBA's one link sprite), tested at the link under this player; the order of the steps is the GBA's.
local function handle_chain_player(self, pl, is_lead)
    local surface = self.chain_surface
    if not (surface and surface:is_alive()) then
        return
    end
    local idx = world_x_to_chain_idx(self, pl.x)
    local link_x = (self.origin_x - 160) + idx * 16
    local link_y = (self.origin_y * 256 + self.chain_y_q[idx]) // 256
    local flipped = (pl.move_state & MS_GRAVITY_SWITCHED) ~= 0

    -- Riding the link the leader stands on: push into it and move with it.
    if surface:is_standing(pl) and self.chain_standing_idx == idx then
        local push_q = flipped and -CHAIN_RIDE_PUSH_Q or CHAIN_RIDE_PUSH_Q
        pl.y_q = pl.y_q + push_q - self.chain_prev_delta_q
    end

    local fast_fall = math.abs(pl.speed_y_q) > 0x300

    if not pl.interactable_immune then
        local contact = surface:collide(pl, link_x, link_y)
        local push_px = contact & 0xFF
        if push_px >= 0x80 then
            push_px = push_px - 0x100
        end
        if (contact & CONTACT_STANDING) ~= 0 then
            pl.y_q = pl.y_q + push_px * 256
        elseif (contact & CONTACT_HEAD) ~= 0 then
            pl.y_q = pl.y_q - 0x100 - push_px * 256
            pl.speed_y_q = 0
        end
    end

    if not is_lead then
        return
    end

    local standing = false
    if self.chain_locked then
        -- A wave from the boss is running: the chain does not take the leader's weight, and near where the
        -- wave started it throws a leader on the side the boss struck from into a spin jump.
        if self.chain_launch_link ~= 0 and surface:is_standing(pl) then
            local on_launch_side = (self.inverted and not flipped) or (not self.inverted and flipped)
            if on_launch_side and math.abs(idx - self.chain_launch_link) <= 3 and self.hp > 0 then
                pl:set_state("eject_spin_jump") -- Player_EnterForcedSpinJump
                pl.speed_y_q = -0x400
            end
        end
    else
        standing = surface:is_standing(pl)
    end
    update_chain_press(self, pl, idx, standing, fast_fall)
end

-- Step the 21-link sphere-chain spring physics & player interaction (Boss7Chain_StepPhysics / Boss7Chain_HandlePlayer / Boss7Chain_TaskUpdate)
local function tick_chain_floor(self, players)
    if self.chain_broken then
        return
    end
    local I = sa3 and sa3.int

    -- 1. Boss7Chain_StepPhysics (boss_7.c:1606-1742)
    local pressed_link = nil
    for i = 0, CHAIN_COUNT - 1 do
        if self.chain_vy_q[i] ~= 0 then
            pressed_link = i
            break
        end
    end

    if not pressed_link or pressed_link < 1 or pressed_link > CHAIN_COUNT - 2 then
        -- The last link movement (chain_prev_delta_q) is left as it was, as on the GBA (boss_7.c:1633-1638).
        for i = 0, CHAIN_COUNT - 1 do
            self.chain_y_q[i] = 0
        end
    else
        local q_link_delta_y = self.chain_y_q[pressed_link]
        if self.chain_pressed_link ~= 0 then
            local pressed = self.chain_pressed_link
            local q_accum_height = 0
            while true do
                if self.chain_acc_q < 0 then
                    if q_accum_height < self.chain_y_q[pressed] and self.chain_vy_q[pressed] > 0 then
                        self.chain_vy_q[pressed] = self.chain_vy_q[pressed] + self.chain_acc_q
                        q_accum_height = q_accum_height + self.chain_vy_q[pressed]
                    else
                        break
                    end
                else
                    if q_accum_height > self.chain_y_q[pressed] and self.chain_vy_q[pressed] < 0 then
                        self.chain_vy_q[pressed] = self.chain_vy_q[pressed] + self.chain_acc_q
                        q_accum_height = q_accum_height + self.chain_vy_q[pressed]
                    else
                        break
                    end
                end
            end
            self.chain_pressed_link = 0
        end

        self.chain_vy_q[pressed_link] = self.chain_vy_q[pressed_link] + self.chain_acc_q
        self.chain_y_q[pressed_link] = self.chain_y_q[pressed_link] + self.chain_vy_q[pressed_link]

        if self.chain_launch_link ~= 0 then
            local launch = self.chain_launch_link
            if self.chain_acc_q < 0 then
                if self.chain_vy_q[launch] < 0 then
                    self.chain_launch_link = 0
                end
            elseif self.chain_vy_q[launch] > 0 then
                self.chain_launch_link = 0
            end
        end

        if self.chain_bounces > 0 then
            if q_link_delta_y < 0 and self.chain_y_q[pressed_link] >= 0 then
                self.chain_vy_q[pressed_link] = I.div(self.chain_vy_q[pressed_link], 2) -- halved toward zero, as the GBA does
                self.chain_acc_q = -self.chain_acc_q
                self.chain_bounces = self.chain_bounces - 1
            elseif q_link_delta_y ~= 0 and self.chain_y_q[pressed_link] < 0 and q_link_delta_y > 0 then
                self.chain_vy_q[pressed_link] = I.div(self.chain_vy_q[pressed_link], 2) -- halved toward zero, as the GBA does
                self.chain_acc_q = -self.chain_acc_q
                self.chain_bounces = self.chain_bounces - 1
            end
        else
            if (q_link_delta_y < 0 and self.chain_y_q[pressed_link] >= 0) or (q_link_delta_y ~= 0 and q_link_delta_y > 0 and self.chain_y_q[pressed_link] < 0) then
                self.chain_vy_q[pressed_link] = 0
                self.chain_y_q[pressed_link] = 0
            end
        end

        self.chain_prev_delta_q = q_link_delta_y - self.chain_y_q[pressed_link]

        local half_peak = I.div(self.chain_y_q[pressed_link], 2) -- toward zero (boss_7.c:1714)
        local amp = math.abs(half_peak)
        local step_l = math.floor(0x200 / pressed_link)
        local step_r = math.floor(0x200 / (20 - pressed_link))
        if self.chain_acc_q < 0 then
            local ang = step_l
            for i = pressed_link - 1, 1, -1 do
                local c = (I and I.cos) and I.div(amp * I.cos(ang % 1024), 0x4000) or math.floor(amp * math.cos((ang % 1024) * TWO_PI / 1024.0))
                self.chain_y_q[i] = half_peak + c
                ang = ang + step_l
            end
            ang = step_r
            for i = pressed_link + 1, 19 do
                local c = (I and I.cos) and I.div(amp * I.cos(ang % 1024), 0x4000) or math.floor(amp * math.cos((ang % 1024) * TWO_PI / 1024.0))
                self.chain_y_q[i] = half_peak + c
                ang = ang + step_r
            end
        else
            local ang = 512 - step_l
            for i = pressed_link - 1, 1, -1 do
                local c = (I and I.cos) and I.div(amp * I.cos(ang % 1024), 0x4000) or math.floor(amp * math.cos((ang % 1024) * TWO_PI / 1024.0))
                self.chain_y_q[i] = half_peak + c
                ang = ang - step_l
            end
            ang = 512 - step_r
            for i = pressed_link + 1, 19 do
                local c = (I and I.cos) and I.div(amp * I.cos(ang % 1024), 0x4000) or math.floor(amp * math.cos((ang % 1024) * TWO_PI / 1024.0))
                self.chain_y_q[i] = half_peak + c
                ang = ang - step_r
            end
        end
    end

    self.chain_y_q[0] = 0
    self.chain_y_q[CHAIN_COUNT - 1] = 0
    for i = 0, CHAIN_COUNT - 1 do
        self.chain_y[i] = self.chain_y_q[i] / 256.0
    end

    -- 2. Boss7Chain_HandlePlayer for the leader, then the partner (boss_7.c:1588-1592)
    for pi = 1, #players do
        local pl = players[pi]
        if pl and not pl.dead then
            handle_chain_player(self, pl, pi == 1)
        end
    end

    -- Sync all 21 sphere-chain link sprites. Once the boss is out of lives the links are drawn only on 2 frames
    -- in 4 until the chain breaks (blinkPhase, boss_7.c:1529, 1595). The links are only pictures: the solid
    -- surface is the boss_7_chain object, so the blink leaves collision alone.
    self.chain_blink_phase = ((self.chain_blink_phase or 0) + 1) % 4
    local links_shown = (not self.defeated) or (self.chain_blink_phase & 2) == 0
    local start_x = self.origin_x - 160 -- 1032 - 160 = 872
    for i = 0, CHAIN_COUNT - 1 do
        local link = self:get_part("chain_" .. i)
        if link then
            link:set_pos(start_x + i * 16, self.origin_y + self.chain_y[i])
            link:set_visible(links_shown)
        end
    end
end

local function update_cockpit_attack_box(self, enabled, flip_mode)
    local cp = self:get_part("cockpit")
    if not cp then
        return
    end
    if not enabled or self.defeated then
        cp:set_box("attack", nil)
        return
    end
    -- Exact boss_7_cockpit.lua frame hitboxes (var 0/1 always active, var 2/3 active first 4f of 12f)
    if flip_mode == 2 then
        cp:set_box("attack", { x1 = -22, y1 = -4, x2 = 22, y2 = 40 })
    elseif flip_mode == 3 then
        cp:set_box("attack", { x1 = -22, y1 = -40, x2 = 22, y2 = 4 })
    elseif flip_mode == -1 then
        cp:set_box("attack", nil)
    elseif self.inverted then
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
    self.flip_anim_frame = 0
    local var = to_inverted and 3 or 2
    local cp = self:get_part("cockpit")
    local gm = self:get_part("gemerl")
    if cp then cp:set_anim("boss_7_cockpit", var) end
    if gm then
        gm:set_anim("boss_7_gemerl", var)
        gm:set_flip(false, false)
    end
    set_eggman_anim(self, var)
    update_cockpit_attack_box(self, self.state ~= "wait_trigger" and self.state ~= "wait_drop" and self.state ~= "intro", var)
end

-- Cockpit variants 2/3 set their damage box on the first flip frame only, but a GBA hitbox stays until the next
-- hitbox op (sprite.c:366-392), so the box covers all 12 frames of the flip and nothing needs to change here.
local function step_flip_attack_box(self)
    self.flip_anim_frame = (self.flip_anim_frame or 0) + 1
end

-- Sync cockpit/eggman to (boss_x, rail_y + launch_y + fall_y) and docked gemerl to (boss_x, rail_y + fall_y)
-- (Boss7_UpdateSprites: the dive offset moves only the pod, the defeat fall moves all three, boss_7.c:1180-1194)
local function sync_boss_to_chain(self)
    local idx = world_x_to_chain_idx(self, self.boss_x)
    local rail_y = self.origin_y + (self.chain_y[idx] or 0.0)
    local fall_y = self.fall_y or 0.0
    self.x = self.boss_x
    self.y = rail_y + self.launch_y + fall_y

    local gm = self:get_part("gemerl")
    if gm then
        gm:set_pos(self.boss_x, rail_y + fall_y)
    end
end

-- Whether any escape sprite (Egg Mobile, Eggman, Gemerl) is still inside the camera view, with a sprite's
-- half-size of margin.
local function escape_parts_in_view(self)
    local cam = sa3.camera
    local margin = 40
    for _, name in ipairs({ "egg_mobile", "eggman", "gemerl" }) do
        local pt = self:get_part(name)
        if pt and pt.visible ~= false then
            local x, y = pt.x, pt.y
            if x + margin >= cam.x and x - margin <= cam.x + cam.view_width
                and y + margin >= cam.y and y - margin <= cam.y + cam.view_height then
                return true
            end
        end
    end
    return false
end

-- Move Egg Gravity horizontally along the center rail within +/-140px (Boss7_StepSwing, boss_7.c:2416-2436)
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

-- Check player/Cheese hitting Gemerl's docked center clamp to launch Eggman (Boss7_CheckPlayerHits, boss_7.c:1198-1238)
local function check_gemerl_anchor_hit(self, players)
    if self.defeated or self.hp <= 0 then
        return false
    end
    local I = sa3 and sa3.int
    local idx = world_x_to_chain_idx(self, self.boss_x)
    local rail_y = self.origin_y + (self.chain_y[idx] or 0.0)
    if self.register_homing_target then
        self:register_homing_target(self.boss_x, rail_y)
    end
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
                -- Exact Player_ReboundFromEnemyHit (player.c:572-586): MOVE_FLAG_ATTACK_REBOUND, air bounce -3.0 + Player_EnterSpinFall
                if I then
                    attacker.move_state = I.bor(attacker.move_state or 0, MS_4000)
                end
                if attacker.in_air then
                    attacker.speed_x = 0
                    attacker.speed_y = -3.0
                    if attacker.set_state then
                        attacker:set_state("airborne_spin_ball")
                    end
                end
            end
            return true
        end
    end

    -- Non-attacking player touching Gemerl's anchor takes contact damage (boss_7.c:1229)
    if self.hurt_player then
        for i = 1, #players do
            local p = players[i]
            if p and not p.dead then
                local hw = p.half_width or 8
                local hh = p.half_height or 16
                if p.x + hw >= x1 and p.x - hw <= x2 and p.y + hh >= y1 and p.y - hh <= y2 then
                    self:hurt_player(p)
                    break
                end
            end
        end
    end
    return false
end

-- Ceiling/floor spike hazard during combat (Boss7Chain_TaskUpdate, boss_7.c:1530-1560)
local function check_spike_bounds(self, players)
    if not self.hurt_player or self.defeated then
        return
    end
    local I = sa3.int
    local charge_flags = MS_TAG_ACTION_CHARGING | MS_TAG_ACTION_CHARGED
    for i = 1, #players do
        local p = players[i]
        if p and not p.dead then
            if (p.invulnerable_frames or 0) <= 0 and (p.invincible_frames or 0) <= 0 then
                if p.y > 0x2C8 or p.y < 0x1C8 then -- > 712 or < 456
                    -- A spike hit cancels both players' tag-action charge; a charging partner drops back to idle
                    -- (boss_7.c:1545-1555).
                    local lead, partner = players[1], players[2]
                    if lead and I.band(lead.move_state, charge_flags) ~= 0 then
                        abort_tag_charge(lead)
                    end
                    if partner and I.band(partner.move_state, charge_flags) ~= 0 then
                        abort_tag_charge(partner)
                        partner:set_state("shared.ground") -- Player_EnterIdle
                    end
                    self:hurt_player(p)
                end
            end
        end
    end
end

-- 4 corner gravity tubes toggling MOVE_FLAG_GRAVITY_FLIPPED (Boss7Tube_TaskPlayerEntry, boss_7.c:1277-1427)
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
            elseif I.band(p.move_state or 0, MS_IGNORE_INPUT) == 0 then
                local px_i = p.x_q and I.i(p.x_q) or math.floor(p.x)
                local py_i = p.y_q and I.i(p.y_q) or math.floor(p.y)
                if py_i >= min_y then
                    local entered = false
                    local exit_dir = 0
                    local new_grav = false

                    if px_i < self.origin_x then
                        if py_i < mid_y and px_i <= left_x then
                            entered = true
                            exit_dir = 1
                            new_grav = true
                        elseif py_i > mid_y and px_i <= left_x then
                            entered = true
                            exit_dir = 1
                            new_grav = false
                        end
                    else
                        if py_i < mid_y and px_i >= right_x then
                            entered = true
                            exit_dir = -1
                            new_grav = true
                        elseif py_i > mid_y and px_i >= right_x then
                            entered = true
                            exit_dir = -1
                            new_grav = false
                        end
                    end

                    if entered then
                        if new_grav then
                            p.move_state = I.bor(p.move_state or 0, MS_GRAVITY_SWITCHED)
                        else
                            p.move_state = I.band(p.move_state or 0, I.bnot(MS_GRAVITY_SWITCHED))
                        end
                        p.facing_left = (exit_dir < 0)
                        local dy = mid_y - py_i
                        if dy > 32 then dy = 32 elseif dy < -32 then dy = -32 end
                        p.y = mid_y + dy
                        local hw = p.half_width or 8
                        p.x = (exit_dir > 0) and (left_x + hw) or (right_x - hw)
                        p.speed_x = exit_dir * 2.0
                        p.ground_speed = exit_dir * 2.0
                        p.speed_y = 0
                        p.move_state = I.bor(p.move_state or 0, MS_IGNORE_INPUT)
                        if I.band(p.move_state or 0, MS_TAG_ACTION_CHARGED) ~= 0 then
                            if sa3 and sa3.objects and sa3.objects.player_reset_move_fx then
                                sa3.objects.player_reset_move_fx(p)
                            end
                            if p.set_state then
                                p:set_state("shared.run")
                            end
                            local partner = players[2]
                            if partner and p == players[1] then
                                partner.speed_x = p.speed_x
                                partner.speed_y = p.speed_y
                                partner.ground_speed = p.ground_speed
                                if partner.teleport then
                                    partner:teleport(p.x, p.y)
                                else
                                    partner.x = p.x
                                    partner.y = p.y
                                end
                                if new_grav then
                                    partner.move_state = I.bor(partner.move_state or 0, MS_GRAVITY_SWITCHED)
                                else
                                    partner.move_state = I.band(partner.move_state or 0, I.bnot(MS_GRAVITY_SWITCHED))
                                end
                                if partner.set_state then
                                    partner:set_state("shared.run")
                                end
                            end
                        end
                        if p.anim_id == 514 or p.anim_id == 515 then
                            p.move_u8_1 = 0x80 - (p.move_u8_1 or 0)
                            p.speed_x = -(p.speed_x or 0)
                            if p.set_state then
                                p:set_state("shared.run")
                            end
                        end
                        self.tube_cd[idx] = 4 -- 4 frames in boss_7.c:1352
                    end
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
        self.origin_x = math.floor(self.x + 0.5) -- 1032 (0x408)
        self.origin_y = math.floor(self.y + 0.5) -- 585  (0x249)
        self.min_x = self.origin_x - ARENA_HALF_W -- 832
        self.max_x = self.origin_x + ARENA_HALF_W -- 1232
        self.arena_min_y = 440 -- 0x1B8
        self.arena_max_y = 728 -- 0x2D8
        self.boss_x = self.origin_x
        self.launch_y = 0.0
        self.launch_vy = 0.0
        self.fall_y = 0.0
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
        self.chain_launch_link = 0
        self.chain_acc_q = 0
        self.chain_bounces = 0
        self.chain_pressed_link = 0
        self.chain_prev_delta_q = 0
        self.chain_standing_idx = -1
        self.flip_anim_frame = 0
        self.chain_y = {}
        self.chain_y_q = {}
        self.chain_vy_q = {}
        for i = 0, CHAIN_COUNT - 1 do
            self.chain_y[i] = 0.0
            self.chain_y_q[i] = 0
            self.chain_vy_q[i] = 0
        end

        self.pinch_hp = is_easy_mode() and 3 or 4
        if is_easy_mode() and self.hp == 8 then
            self.hp = 6
        end

        -- 4 corner gravity tubes (ANIMATION_BOSS_7_TUNNEL, OAM 8, priority 0 so they render in front of walls!)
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

        -- Full 21-link sphere-chain floor spanning [872..1192] (Boss7Chain_TaskUpdate, boss_7.c:1494-1603)
        local start_x = self.origin_x - 160
        for i = 0, CHAIN_COUNT - 1 do
            self:add_part("chain_" .. i, {
                anim = "boss_7_rail_chain",
                variant = 0,
                x = start_x + i * 16,
                y = self.origin_y,
                oam_order = 23,
                priority = 1,
            })
        end
        -- The chain's solid surface (objects/boss_7_chain.lua), tested per player by handle_chain_player.
        remove_chain_surface(self)
        self.chain_surface = sa3.objects.spawn("boss_7_chain", self.origin_x, self.origin_y)

        -- Main Egg Gravity cockpit (ANIMATION_BOSS_7_COCKPIT, OAM 21, prio 1; origin={24,60} sits above rail)
        self:add_part("cockpit", {
            anim = "boss_7_cockpit",
            variant = 0,
            ox = 0,
            oy = 0,
            oam_order = 21,
            priority = 1,
        })
        -- Eggman pilot (ANIMATION_BOSS_7_EGGMAN_ROTATED, OAM 20, prio 1; origin={16,52} shares cockpit origin)
        self:add_part("eggman", {
            anim = "boss_7_eggman_rotated",
            variant = 0,
            ox = 0,
            oy = 0,
            oam_order = 20,
            priority = 1,
        })
        -- Docked Gemerl center-clamp (ANIMATION_BOSS_7_GEMERL, OAM 22, prio 1; clamped directly to sphere floor!)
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
        local players = get_players()
        local lead = players[1]
        local I = sa3 and sa3.int

        if self.defeated then
            apply_hit_flash(self, false)
            if self.hurt_anim_timer > 0 then
                self.hurt_anim_timer = self.hurt_anim_timer - 1
                apply_hit_flash(self, true)
                if self.hurt_anim_timer == 0 then
                    apply_hit_flash(self, false)
                end
            end

            -- The chain and the tubes are GBA tasks of their own (Boss7Chain_TaskUpdate, Boss7Tube_TaskPlayerEntry): the
            -- chain stays solid and the tubes keep working until the chain breaks, whatever the boss is doing.
            local st = self.defeat_stage
            if not self.chain_broken then
                tick_gravity_tubes(self, players)
                self:check_player_hits()
            end
            if st == "return_to_rail" then
                tick_chain_floor(self, players)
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
                sync_boss_to_chain(self)
                if landed then
                    self.launch_vy = 0.0
                    set_eggman_anim(self, self.inverted and 1 or 0)
                    self.defeat_stage = "return_wave_wait"
                end
            elseif st == "return_wave_wait" then
                tick_chain_floor(self, players)
                sync_boss_to_chain(self)
                if is_chain_settled(self) then
                    self:play_sound("se.boss_7.fire") -- SFX_BOSS7_SLAM
                    trigger_chain_wave(self, not self.inverted, self.boss_x, 0x800, 3)
                    self.defeat_stage = "return_wave"
                end
            elseif st == "return_wave" then
                tick_chain_floor(self, players)
                sync_boss_to_chain(self)
                if is_chain_settled(self) then
                    self.chain_locked = false
                    if I then
                        for i = 1, #players do
                            local p = players[i]
                            if p then
                                p.move_state = I.bor(p.move_state or 0, MS_IGNORE_INPUT)
                            end
                        end
                    end
                    self:screen_shake(0x800, 0x40, 0, -1, 0x91)
                    if self.inverted then
                        start_flip_anim(self, false)
                    end
                    self.defeat_delay = 12 -- 0xC
                    self.defeat_stage = "flip_defeat"
                end
            elseif st == "flip_defeat" then
                tick_chain_floor(self, players)
                sync_boss_to_chain(self)
                self.defeat_delay = self.defeat_delay - 1
                if self.defeat_delay <= 0 then
                    apply_orientation(self, false)
                    set_eggman_anim(self, 6) -- boss_7_eggman var 2 (defeat normal)
                    self:play_sound("se.boss_hit") -- SFX_BOSS_EXPLOSION
                    self.defeat_vy = -6.0
                    self.defeat_ticks = 0
                    self.defeat_angles = { 0, 0, 0, 0 }
                    self.defeat_stage = "fall"
                end
            elseif st == "fall" then
                tick_chain_floor(self, players)
                self.defeat_vy = self.defeat_vy + 0.25
                self.fall_y = self.fall_y + self.defeat_vy
                self.defeat_ticks = self.defeat_ticks + 1
                sync_boss_to_chain(self)

                for k = 1, 4 do
                    local delta = (k % 2 == 0) and -0x40 or 0x40
                    self.defeat_angles[k] = (self.defeat_angles[k] + delta) % 1024
                    local ang = self.defeat_angles[k]
                    local want = ((self.defeat_ticks % 2) == 1) and (k % 2 == 0) or ((self.defeat_ticks % 2) == 0 and (k % 2 == 1))
                    if want then
                        local ex = (I and I.cos) and I.asr(I.cos(ang) * 5, 12) or (math.cos(ang * TWO_PI / 1024.0) * 1.25)
                        local ey = (I and I.sin) and I.asr(I.sin(ang) * 5, 12) or (math.sin(ang * TWO_PI / 1024.0) * 1.25)
                        escape.spawn_effect_particle(self, 7, self.x + ex, self.y + ey, 0x200, ang, 0x14, 0)
                    end
                end
                if (self.defeat_ticks % 64) == 0 then
                    self:play_sound("se.boss_hit") -- SFX_BOSS_EXPLOSION
                end
                if math.floor(self.fall_y) > 300 then -- > 0x12C
                    self:play_sound("se.boss_hit") -- SFX_BOSS_EXPLOSION
                    self.defeat_delay = 120 -- 0x78
                    for _, name in ipairs({ "cockpit", "eggman", "gemerl" }) do
                        local pt = self:get_part(name)
                        if pt then pt:set_visible(false) end
                    end
                    self.defeat_stage = "post_fall_wait"
                end
            elseif st == "post_fall_wait" then
                tick_chain_floor(self, players)
                if sa3 and sa3.stage_fx and sa3.stage_fx.set_dispcnt_bits then
                    if I and I.band(self.defeat_delay, 2) ~= 0 then
                        sa3.stage_fx.set_dispcnt_bits(0, 0x0100)
                    else
                        sa3.stage_fx.set_dispcnt_bits(0x0100, 0)
                    end
                end
                self.defeat_delay = self.defeat_delay - 1
                if self.defeat_delay <= 0 then
                    if sa3 and sa3.stage_fx and sa3.stage_fx.set_dispcnt_bits then
                        sa3.stage_fx.set_dispcnt_bits(0, 0x0100)
                    end
                    -- Break sphere chain & drop players to Goal Ring floor (boss_7.c:1123,1560-1583)
                    self.chain_broken = true
                    for i = 0, CHAIN_COUNT - 1 do
                        local link = self:get_part("chain_" .. i)
                        if link then
                            link:set_visible(false)
                        end
                    end
                    remove_chain_surface(self, players)
                    self:play_sound("se.boss_7.slam") -- SFX_BOSS7_CHAIN
                    if I then
                        for i = 1, #players do
                            local p = players[i]
                            if p then
                                local ms = I.band(p.move_state or 0, I.bnot(I.bor(MS_GRAVITY_SWITCHED, MS_DEAD)))
                                p.move_state = ms
                                abort_tag_charge(p)
                                if p.set_state then
                                    p:set_state("spin_launch_rise")
                                end
                                p.launched_into_air = false
                                local px_i = p.x_q and I.i(p.x_q) or math.floor(p.x)
                                if px_i < 874 then
                                    p.x = 874
                                elseif px_i > 1189 then
                                    p.x = 1189
                                end
                                p.speed_x = 0
                            end
                        end
                    end
                    -- Let the camera follow everyone down to the goal floor (limitBottom = 980, boss_7.c:1124). The
                    -- arena lock re-applies its limits every frame, so the new bottom goes through it.
                    self:lock_arena(self.min_x, self.max_x, self.arena_min_y, 980)
                    self.x = self.boss_x
                    self.y = 0x3AE -- 942 (boss_7.c:1140)
                    self.defeat_stage = "escape"
                    escape.start_escape(self, {
                        zone = 7,
                        exact_c = true,
                        explode_frames = 150,
                        flee_vx = 1.0,
                        flee_vy = 0.0,
                        use_world_exit = true,
                        gemerl_ox = 0,
                        gemerl_oy = 8,
                        unlock_add_x = 480,
                        unlock_max_y = 980,
                    })
                    -- start_escape hides every part; keep the gravity tubes visible until the leader falls past y 900
                    -- (boss_7.c:1418-1426).
                    self.tubes_hidden = false
                    for i = 1, 4 do
                        local tube = self:get_part("tube_" .. i)
                        if tube then
                            tube:set_visible(true)
                        end
                    end
                end
            elseif st == "escape" then
                if not self.tubes_hidden then
                    local lead = players[1]
                    if lead and not lead.dead and lead.y > 900 then
                        self.tubes_hidden = true
                        for i = 1, 4 do
                            local tube = self:get_part("tube_" .. i)
                            if tube then
                                tube:set_visible(false)
                            end
                        end
                    end
                end
                if escape.tick_escape(self) then
                    -- Players are released and the fight is over (bossPhase = 0, boss_7.c:1148-1152)
                    clear_all_player_flags(players, true)
                    self.players_released = true
                    self:set_trigger_phase(0)
                    self.defeat_stage = "post_escape"
                end
            elseif st == "post_escape" then
                if not self.tubes_hidden then
                    local lead = players[1]
                    if lead and not lead.dead and lead.y > 900 then
                        self.tubes_hidden = true
                        for i = 1, 4 do
                            local tube = self:get_part("tube_" .. i)
                            if tube then
                                tube:set_visible(false)
                            end
                        end
                    end
                end
                -- On the GBA the escape ends at x 1280, always off screen there. A wider view can still show that
                -- spot, so Eggman, the Egg Mobile and Gemerl keep flying until they are out of view.
                self.x = self.x + 1.0
                if not escape_parts_in_view(self) then
                    self:destroy()
                end
            end
            return
        end

        -- Countdown 58-frame (0x3A) hit palette flash
        if self.hurt_anim_timer > 0 then
            self.hurt_anim_timer = self.hurt_anim_timer - 1
            apply_hit_flash(self, true)
            if self.hurt_anim_timer == 0 then
                apply_hit_flash(self, false)
            end
        end

        -- 1. Wait for BossGoalTrigger camera settle (Boss7_TaskAwaitStart, boss_7.c:2061-2073)
        if self.state == "wait_trigger" then
            tick_chain_floor(self, players)
            sync_boss_to_chain(self)
            tick_gravity_tubes(self, players)
            self:check_player_hits()
            if self.trigger_phase == nil or self.trigger_phase == 2 then
                self.state = "wait_drop"
                self.state_timer = 0
            end
            return

        -- 2. Wait for player to drop down the entry shaft (Boss7_TaskDescent, boss_7.c:417-477)
        elseif self.state == "wait_drop" then
            if I then
                for i = 1, #players do
                    local p = players[i]
                    if p then
                        local ms = p.move_state or 0
                        if I.band(ms, I.bor(MS_IGNORE_INPUT, MS_DEAD)) == 0 then
                            local py_q = p.y_q or math.floor(p.y * 256)
                            if py_q >= 0xD700 then -- 0xD7 in boss_7.c:428
                                p.move_state = I.bor(ms, MS_IGNORE_INPUT)
                                if I.band(ms, MS_TAG_ACTION_CHARGED) ~= 0 then
                                    abort_tag_charge(p)
                                end
                                p.move_state = I.band(p.move_state, I.bnot(MS_1000000))
                                if p.set_state then
                                    p:set_state("spin_launch_rise") -- Player_EnterCurledBounce (boss_7.c:436)
                                end
                            end
                        elseif I.band(ms, MS_IGNORE_INPUT) ~= 0 then
                            local py_q = p.y_q or math.floor(p.y * 256)
                            if py_q < 0xD700 then
                                p.move_state = I.band(ms, I.bnot(MS_IGNORE_INPUT))
                            end
                        end
                        local px_q = p.x_q or math.floor(p.x * 256)
                        if px_q > 0x4A5FF then -- 0x4A6 in boss_7.c:441
                            p.x = 1190
                            p.speed_x = 0
                            p.ground_speed = 0
                        end
                    end
                end
            end

            tick_chain_floor(self, players)
            sync_boss_to_chain(self)
            tick_gravity_tubes(self, players)
            self:check_player_hits()

            local lead_y_q = (lead and lead.y_q) or (lead and math.floor(lead.y * 256) or 0)
            if lead and not lead.dead and lead_y_q > 0x225FF then -- 0x225FF in boss_7.c:450
                -- Partner rescue warp (boss_7.c:457-469)
                local partner = players[2]
                if partner then
                    local part_y_q = partner.y_q or math.floor(partner.y * 256)
                    if part_y_q >= 0x28A00 and partner.role == 2 then
                        partner.ground_speed = 0
                        partner.speed_y = 0
                        partner.speed_x = 0
                        if partner.teleport then
                            partner:teleport(lead.x, lead.y)
                        else
                            partner.x = lead.x
                            partner.y = lead.y
                        end
                        partner.invulnerable_frames = 0x78
                        if I then
                            partner.move_state = I.band(partner.move_state or 0, I.bnot(MS_DEAD))
                        end
                        if partner.set_state then
                            partner:set_state("shared.ground")
                        end
                    end
                end
                self:lock_arena(self.min_x, self.max_x, self.arena_min_y, self.arena_max_y)
                self:set_music("mus.vs.7_boss")
                self.state = "intro"
                self.state_timer = 0
            end
            return

        -- 3. 127-frame intro sequence (Boss7_TaskArenaIntro, boss_7.c:479-530)
        elseif self.state == "intro" then
            self.state_timer = self.state_timer + 1
            if sa3 and sa3.stage_fx and sa3.stage_fx.set_dispcnt_bits then
                local p1_dead = lead and I and (I.band(lead.move_state or 0, MS_DEAD) ~= 0)
                if not p1_dead and (not I or I.band(self.state_timer, 2) == 0) then
                    sa3.stage_fx.set_dispcnt_bits(0x0100, 0)
                else
                    sa3.stage_fx.set_dispcnt_bits(0, 0x0100)
                end
            end
            if self.state_timer == 30 then
                clear_all_player_flags(players, false)
            elseif self.state_timer == 67 then
                set_eggman_anim(self, 4) -- laugh normal
            elseif self.state_timer >= 127 then
                if sa3 and sa3.stage_fx and sa3.stage_fx.set_dispcnt_bits then
                    sa3.stage_fx.set_dispcnt_bits(0x0100, 0)
                end
                set_eggman_anim(self, 0) -- idle normal
                self.state = "patrol"
                self.state_timer = 0
                self.action_cd = 0
                update_cockpit_attack_box(self, true)
            end

            if I then
                for i = 1, #players do
                    local p = players[i]
                    if p and not p.dead and I.band(p.move_state or 0, MS_IGNORE_INPUT) ~= 0 then
                        local px_q = p.x_q or math.floor(p.x * 256)
                        if px_q >= 0x4A600 then
                            p.x = 1190
                            p.speed_x = 0
                            p.ground_speed = 0
                        end
                    end
                end
            end

            tick_chain_floor(self, players)
            sync_boss_to_chain(self)
            tick_gravity_tubes(self, players)
            self:check_player_hits()
            return
        end

        -- Active combat states
        tick_chain_floor(self, players)
        check_spike_bounds(self, players)

        -- 4. Patrol along center rail (Boss7_TaskPatrol, boss_7.c:529-663)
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

        -- 5. 12-frame 90-degree rotated gravity flip (Boss7_TaskFlipSide, boss_7.c:949-982)
        elseif self.state == "flip" then
            step_flip_attack_box(self)
            self.state_timer = self.state_timer - 1
            if self.state_timer <= 0 then
                apply_orientation(self, self.inverted)
                if (gba_rand32() % 10000) < 3000 then
                    self.patrol_dir = -self.patrol_dir
                end
                self.state = "patrol"
            end
            sync_boss_to_chain(self)

        -- 6. Bounce-slam wave attack (Boss7_TaskSlamAttack, boss_7.c:883-947)
        elseif self.state == "slam" then
            if self.sub_phase == 0 then
                self.launch_vy = self.inverted and 6.0 or -6.0
                self.chain_locked = true
                self:play_sound("se.boss_7.claw") -- SFX_BOSS7_DAMAGED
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
                    self:play_sound("se.boss_7.fire") -- SFX_BOSS7_SLAM
                    trigger_chain_wave(self, not self.inverted, self.boss_x, 0x800, 3)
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

        -- 7. Player hit docked Gemerl anchor -> launch Eggman into spikes! (Boss7_TaskDamaged, boss_7.c:663-794)
        elseif self.state == "hit_launch" then
            if self.sub_phase == 0 then
                local gm = self:get_part("gemerl")
                if gm then
                    gm:set_anim("boss_7_gemerl", 4) -- electric discharge (b7_gba_gravity_gemerl.png)
                    gm:set_flip(false, not self.inverted)
                end
                self.launch_vy = self.inverted and 6.0 or -6.0
                self.chain_locked = true
                self:play_sound("se.boss_7.claw") -- SFX_BOSS7_DAMAGED
                self.sub_phase = 10
            elseif self.sub_phase == 10 then
                self.launch_y = self.launch_y + self.launch_vy
                sync_boss_to_chain(self)
                local hit_spikes = (self.inverted and math.floor(self.y) > 0x2C8) or (not self.inverted and math.floor(self.y) < 456)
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
                    self:play_sound("se.boss_7.fire") -- SFX_BOSS7_SLAM
                    trigger_chain_wave(self, not self.inverted, self.boss_x, 0x800, 3)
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

        -- 8. Pinch rapid-spin patrol across rail (Boss7_TaskFlipFrenzy, boss_7.c:796-881)
        elseif self.state == "rapid_spin" then
            if self.spin_step == 0 then
                self.spin_timer = 1
                self.spin_step = 1
                self.patrol_dir = ((gba_rand32() % 2) == 0) and 1 or -1
                self.spin_speed = (self.hp > 1) and 2.0 or 4.0
            else
                step_patrol_x(self, self.spin_speed)
                if (self.spin_step % 2) == 0 then
                    step_flip_attack_box(self)
                end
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
        self:play_sound("se.boss_explosion") -- SFX_BOSS_HIT (0xEB, boss_7.c:735); the cue name is the port's
        escape.play_hit_voice(self, self.hit_count)
        escape.check_pinch(self, self.pinch_hp or 4, "mus.vs.7_boss_pinch")
    end,

    on_defeat = function(self)
        update_cockpit_attack_box(self, false)
        if math.abs(self.launch_y or 0.0) > 0.5 then
            self.defeat_stage = "return_to_rail"
        else
            local players = get_players()
            local I = sa3 and sa3.int
            if I then
                for i = 1, #players do
                    local p = players[i]
                    if p then
                        p.move_state = I.bor(p.move_state or 0, MS_IGNORE_INPUT)
                    end
                end
            end
            self:screen_shake(0x800, 0x40, 0, -1, 0x91)
            if self.inverted then
                start_flip_anim(self, false)
            end
            self.defeat_delay = 12 -- 0xC
            self.defeat_stage = "flip_defeat"
        end
    end,

    on_despawn = function(self)
        remove_chain_surface(self, get_players())
        -- Only a boss removed mid-fight still holds the players; once released they may already be in the goal
        -- sequence, which sets its own input lock.
        if not self.players_released then
            clear_all_player_flags(get_players(), true)
        end
    end,
}

if sa3 and sa3.bosses and sa3.bosses.add then
    sa3.bosses.add("boss_7", def)
end

return def
