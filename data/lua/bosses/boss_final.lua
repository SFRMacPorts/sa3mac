-- Final Boss: Hyper Egg Robo (Altar Emerald) — 1:1 C-to-Lua port
-- Ported from 048cca61:src/game/sa3/bosses/boss_final.c (Task_358_807B808..Task_358_807F568).

local escape = require("bosses/eggman_escape")

local I = sa3 and sa3.int

local function q_from_px(px)
    if I and I.q then return I.q(px) end
    return math.floor(px * 256)
end

local function q_to_px(q)
    if I and I.asr then return I.asr(q, 8) end
    return math.floor(q / 256)
end

local function q_to_f(q)
    return q / 256.0
end

local function band(a, b)
    if I and I.band then return I.band(a, b) end
    return a & b
end

local function bor(a, b)
    if I and I.bor then return I.bor(a, b) end
    return a | b
end

local function bnot(a)
    if I and I.bnot then return I.bnot(a) end
    return ~a
end

local function rand32()
    if I and I.rand32 then return I.rand32() end
    return math.random(0, 0x7FFFFFFF)
end

local function sin_q14(ang)
    local idx = band(ang, 0x3FF)
    if I and I.sin then return I.sin(idx) end
    return math.floor(math.sin((idx / 1024.0) * math.pi * 2.0) * 16384.0)
end

local function cos_q14(ang)
    local idx = band(ang, 0x3FF)
    if I and I.cos then return I.cos(idx) end
    return math.floor(math.cos((idx / 1024.0) * math.pi * 2.0) * 16384.0)
end

local function atan2_1024(dy, dx)
    if I and I.atan2_1024 then return I.atan2_1024(dy, dx) end
    local rad = math.atan(dy, dx)
    return math.floor((rad / (math.pi * 2.0)) * 1024.0) & 0x3FF
end

local function isqrt_u64(n)
    if n <= 0 then return 0 end
    return math.floor(math.sqrt(n))
end

-- Exact GBA SA2_LABEL(sub_8085A9C)(&sp0, shift)
local function normalize_vec(dx, dy, shift)
    local sq = dx * dx + dy * dy
    local dist = isqrt_u64(sq)
    if dist == 0 then
        return 0, 0
    end
    local num = 1
    for _ = 1, (shift * 2) do
        num = num * 2
    end
    local div = math.floor(num / dist)
    local rx = math.floor((div * dx) / (2 ^ shift))
    local ry = math.floor((div * dy) / (2 ^ shift))
    return rx, ry
end

-- ROM tables (baserom_sa3.gba / boss_final.c)
local PLATFORM_COUNT   = 4
local INVULN_FRAMES    = 120 -- 0x78
local BG0_PAL_START    = 224 -- BG palette rows 14 & 15
local BG0_PAL_COUNT    = 32

-- MOVESTATE_* bitmasks (include/constants/move_states.h)
local MOVESTATE_FACING_LEFT        = 0x00000001
local MOVESTATE_COLLIDING_ENT      = 0x00000020
local MOVESTATE_DEAD               = 0x00000100
local MOVESTATE_TAG_CHARGING       = 0x00400000
local MOVESTATE_TAG_CHARGED        = 0x00800000
local MOVESTATE_IGNORE_INPUT       = 0x08000000
local DPAD_RIGHT                   = 0x0010

-- sBossFinalAnimsHandsLeft / Right: {variant, {x1,y1,x2,y2}}
local HAND_VARIANTS = {
    [0] = { [0] = 0, [1] = 1, [2] = 2, [3] = 3, [4] = 4,  [5] = 5  },
    [1] = { [0] = 6, [1] = 7, [2] = 8, [3] = 9, [4] = 10, [5] = 11 },
}

local HAND_BOX_DEFAULT = {
    [0] = {
        [0] = { -13, -19,  8, 30 },
        [1] = { -13, -19,  8, 30 },
        [2] = { -14, -18, 15, 27 },
        [3] = { -14, -18, 15, 27 },
        [4] = { -13, -19,  8, 30 },
        [5] = { -14, -17, 24, 27 },
    },
    [1] = {
        [0] = {  -8, -19, 13, 30 },
        [1] = {  -8, -19, 13, 30 },
        [2] = { -15, -18, 14, 27 },
        [3] = { -15, -18, 14, 27 },
        [4] = {  -8, -19, 13, 30 },
        [5] = { -24, -17, 14, 26 },
    },
}

-- gUnknown_080D5C48[0..7]
local WAIT_BEFORE_RETURN = { [0] = 1, 30, 30, 30, 60, 60, 60, 60 }
-- gUnknown_080D5C50[0..2]
local ORB_SPEEDS_Q = { [0] = 256, 384, 512 }
-- gUnknown_080D5C70[0..3]
local PLAT_SLAM_WAITS = { [0] = 1, 60, 120, 60 }
-- gUnknown_080D5C78[0..1][0..3]
local PUNCH_SEQ = {
    [0] = { [0] = 1, [1] = 0, [2] = 1, [3] = 0 },
    [1] = { [0] = 0, [1] = 1, [2] = 0, [3] = 0 },
}
-- gUnknown_080D5C80[0..7]
local BODY_SHAKE_OFFSETS = {
    [0] = {  0, -4 },
    [1] = { -4,  0 },
    [2] = {  0,  4 },
    [3] = {  4,  0 },
    [4] = {  0, -4 },
    [5] = {  4,  0 },
    [6] = {  0,  4 },
    [7] = { -4,  0 },
}
-- gUnknown_080D5CA0[0..3]
local NON_PINCH_ATTACKS = { [0] = 2, [1] = 1, [2] = 2, [3] = 3 }
-- gUnknown_080D5CA4[0..3]
local ORB_COLL_START = { [0] = 1, [1] = 2, [2] = 3, [3] = 0 }

-- Hitboxes from baserom_sa3.gba
local PLAT_SOLID_BOX = { x1 = -36, y1 = -11, x2 = 36, y2 = 27 } -- (-36,-11,36,-5) + bottom+=32
local GLASS_BOX      = { x1 = -9,  y1 = -14, x2 = 9,  y2 = 9  } -- ANIM_BOSS_FINAL_GLASS (1266)
local ORB_SOLID_BOX  = { x1 = -11, y1 = -11, x2 = 11, y2 = 11 } -- ANIM_BOSS_FINAL_PROJ (1264)

local function is_easy_mode()
    return sa3 and sa3.stage and sa3.stage.difficulty ~= nil and sa3.stage.difficulty ~= 0
end

local function view_width()
    return (sa3 and sa3.camera and sa3.camera.view_width) or 240
end

local function view_height()
    return (sa3 and sa3.camera and sa3.camera.view_height) or 160
end

local function view_center_x()
    return math.floor(view_width() / 2)
end

local function get_players()
    local plist = {}
    if not (sa3 and sa3.player) then return plist end
    local p1 = sa3.player(0)
    local p2 = sa3.player(1)
    if p1 then plist[1] = p1 end
    if p2 then plist[2] = p2 end
    return plist
end

local function player_is_active(p)
    if not p or p.dead then return false end
    return true
end

-- Exact GBA sub_8078DB0 / BG0 + OBJ 120f (0x78) palette hit flash
local function capture_bg0_palettes(self)
    local fx = sa3 and sa3.stage_fx
    if not (fx and fx.get_bg_color) then return end
    local saved = {}
    for i = 0, BG0_PAL_COUNT - 1 do
        saved[i] = fx.get_bg_color(BG0_PAL_START + i)
    end
    self.bg0_saved_pal = saved
end

local function set_bg0_flash_state(self, flash_on)
    local fx = sa3 and sa3.stage_fx
    if not (fx and fx.set_bg_color and self.bg0_saved_pal) then return end
    if flash_on then
        if fx.apply_bg_color_list and sa3 and sa3.colors and sa3.colors.get and sa3.colors.get("palette_boss_final_a") then
            fx.apply_bg_color_list(BG0_PAL_START, "palette_boss_final_a")
            fx.apply_bg_color_list(BG0_PAL_START + 16, "palette_boss_final_a")
        else
            for i = 0, BG0_PAL_COUNT - 1 do
                if (i % 16) ~= 0 then
                    fx.set_bg_color(BG0_PAL_START + i, 0x7FFF)
                end
            end
        end
    else
        for i = 0, BG0_PAL_COUNT - 1 do
            fx.set_bg_color(BG0_PAL_START + i, self.bg0_saved_pal[i])
        end
    end
end

local function apply_hit_flash(self, step_flash)
    local active = (self.hurt_anim_timer or 0) > 0
    local show_flash = true
    if active and step_flash then
        if (self.flash_qdelay or 0) > 0 then
            self.flash_qdelay = self.flash_qdelay - 160
        else
            self.flash_qdelay = (self.flash_qdelay or 0) + 512 - 160
            self.flash_phase = not self.flash_phase
        end
        show_flash = self.flash_phase
    elseif active then
        show_flash = self.flash_phase
    end

    local want_state = active and (show_flash and "a" or "b") or "off"
    if self.flash_applied == want_state then return end
    self.flash_applied = want_state

    local obj_col = active and (show_flash and "palette_boss_final_a" or "boss_final_hand") or nil
    for _, pname in ipairs({ "eggman", "core_glass", "hand_l", "hand_r" }) do
        local p = self:get_part(pname)
        if p then p:set_colors(obj_col) end
    end
    set_bg0_flash_state(self, active and show_flash)
end

local function set_eggman_anim(self, idx)
    local eg = self:get_part("eggman")
    if eg then
        eg:set_anim("boss_final_eggman", idx)
    end
end

local function set_hand_anim(self, side, anim_idx)
    local h = self.hands[side]
    h.anim_idx = anim_idx
    h.box = HAND_BOX_DEFAULT[side][anim_idx]
    local part = self:get_part(h.part_name)
    if part then
        part:set_anim("boss_final_hand", HAND_VARIANTS[side][anim_idx])
    end
end

-- Helper: track which players are standing on a solid box BEFORE moving it vertically,
-- so we can carry their y_q by -dy_q (matching sub_807C244 / sub_807C374) since C Pass 2 carries dx only.
local function find_players_riding_box(plist, wx, wy, box)
    local riders = {}
    if not box then return riders end
    local sx1 = wx + box[1]
    local sy1 = wy + box[2]
    local sx2 = wx + box[3]
    for idx, p in ipairs(plist) do
        if player_is_active(p) and not p.in_air and (p.speed_y_q or 0) >= 0 then
            local px = q_to_f(p.x_q or 0)
            local py = q_to_f(p.y_q or 0)
            local hw = p.half_width or 8
            local hh = p.half_height or 14
            if (px + hw) >= sx1 and (px - hw) <= sx2 then
                local feet = py + hh
                if feet >= (sy1 - 2.0) and feet <= (sy1 + 14.0) then
                    riders[#riders + 1] = p
                end
            end
        end
    end
    return riders
end

local function carry_riders_y(riders, dy_q)
    if dy_q == 0 or #riders == 0 then return end
    for _, p in ipairs(riders) do
        p.y_q = (p.y_q or 0) - dy_q
    end
end

-- Exact GBA sub_807F334(s, tf, mode, side)
local function update_hand_box_for_mode(self, side, mode)
    local h = self.hands[side]
    local bx1, by1, bx2, by2
    if mode == 1 then
        if side == 0 then
            bx1, by1, bx2, by2 = -30, -13, 19, 8
        else
            bx1, by1, bx2, by2 = -19, -13, 30, 8
        end
    elseif mode == 2 then
        if side == 0 then
            bx1, by1, bx2, by2 = -30, -13, 19, 8
        else
            bx1, by1, bx2, by2 = -19, -13, 30, 8
        end
        bx1 = q_to_px(bx1 * h.scale_x_q)
        by1 = q_to_px(by1 * h.scale_y_q)
        bx2 = q_to_px(bx2 * h.scale_x_q)
        by2 = q_to_px(by2 * h.scale_y_q)
    else
        local b = h.box or HAND_BOX_DEFAULT[side][h.anim_idx or 0]
        bx1, by1, bx2, by2 = b[1], b[2], b[3], b[4]
    end
    h.cur_box = { bx1, by1, bx2, by2 }
end

-- Exact GBA sub_807FB7C(arg0)
local function fire_boss_event(self, code)
    local plist = get_players()
    local p1, p2 = plist[1], plist[2]
    if p1 and p1.dead then return end
    if p2 and p2.dead and code ~= 250 and code ~= 20 and code ~= 10 and code ~= 150 and code ~= 160 then
        -- Follow GBA sub_807FB7C: skips switch if partner is dead, except cleanup/unlock
        if code ~= 0 then return end
    end
    if code == 0 then
        for _, p in ipairs(plist) do
            p:set_flag(MOVESTATE_IGNORE_INPUT, true)
        end
    elseif code == 2 then
        for _, p in ipairs(plist) do
            p:set_flag(MOVESTATE_IGNORE_INPUT, false)
        end
    elseif code == 10 then
        if sa3 and sa3.stage then sa3.stage.state = 9 end
        for _, p in ipairs(plist) do
            p.keys = 0
            p.keys_pressed = 0
        end
    elseif code == 11 then
        for _, p in ipairs(plist) do
            p:set_flag(MOVESTATE_TAG_CHARGING + MOVESTATE_TAG_CHARGED + MOVESTATE_COLLIDING_ENT, false)
            if not p.dead then
                p:set_state("shared.ground")
            end
        end
    elseif code == 20 then
        if sa3 and sa3.stage then sa3.stage.state = 3 end
        for _, p in ipairs(plist) do
            p:set_flag(MOVESTATE_IGNORE_INPUT, false)
            p.keys = 0
            p.keys_pressed = 0
        end
    elseif code == 150 then
        if p1 and p1.state == "final_boss_hand_grabbed" then
            p1:set_state("shared.ground")
        end
    elseif code == 160 then
        for _, p in ipairs(plist) do
            p:set_flag(MOVESTATE_TAG_CHARGING + MOVESTATE_TAG_CHARGED, false)
        end
        if p2 and not p2.dead then
            p2:set_state("shared.ground")
        end
    elseif code == 210 then
        if p1 then p1:set_flag(MOVESTATE_FACING_LEFT, true) end
        for _, p in ipairs(plist) do
            p:set_state("final_boss_intro_stumble")
        end
    elseif code == 220 then
        for _, p in ipairs(plist) do
            p:set_state("final_boss_intro_stand")
        end
    elseif code == 250 then
        for _, p in ipairs(plist) do
            if not p.dead then
                p:set_state("shared.ground")
            end
        end
    end
end

-- Exact GBA sub_358_807BD88 + sub_807BE58
local function trigger_body_motion(self, mode)
    if mode == 0 then
        self.body_base_x_q = self.body_x_q
        self.body_base_y_q = self.body_y_q
        self.body_shake_idx = 0
        self.body_mode = 10
    elseif mode == 1 then
        self.body_mode = 0
        self.body_x_q = self.body_base_x_q
        self.body_y_q = self.body_base_y_q
    elseif mode == 10 then
        self.body_sink_vy_q = 0x80 -- +0.5 px/f
        self.body_shake_idx = 0
        self.body_mode = 20
    end
end

local function update_body_and_cockpit(self)
    if self.body_mode == 10 then
        local off = BODY_SHAKE_OFFSETS[self.body_shake_idx]
        self.body_x_q = self.body_base_x_q + q_from_px(off[1])
        self.body_y_q = self.body_base_y_q + q_from_px(off[2])
        self.body_shake_idx = band(self.body_shake_idx + 1, 7)
    elseif self.body_mode == 20 then
        self.body_y_q = self.body_y_q + self.body_sink_vy_q
        if self.body_y_q > 0x15FFF then
            self.body_mode = 0
        end
    end

    self.cockpit_x_q = self.body_x_q
    self.cockpit_y_q = self.body_y_q - q_from_px(72)

    if self.bg0_active and not self.bg0_hidden and self.set_bg0_scroll then
        self:set_bg0_scroll(q_to_px(self.body_x_q), q_to_px(self.body_y_q), true)
    end

    local cx = q_to_f(self.cockpit_x_q)
    local cy = q_to_f(self.cockpit_y_q)
    local eg = self:get_part("eggman")
    local gl = self:get_part("core_glass")
    if eg then eg:set_pos(cx, cy) end
    if gl then gl:set_pos(cx, cy) end
end

-- Exact GBA sub_358_807C14C(boss)
local function update_platforms(self, plist)
    local lives = self.hp or 0
    for i = 1, PLATFORM_COUNT do
        local pl = self.platforms[i]
        if lives == 0 and (pl.state == 100 or pl.state == 110) then
            pl.vy_q = -q_from_px(4)
            pl.state = 200
        end

        local old_y_q = pl.y_q
        local riders = {}
        if pl.vy_q ~= 0 then
            riders = find_players_riding_box(plist, q_to_f(pl.x_q), q_to_f(old_y_q),
                { PLAT_SOLID_BOX.x1, PLAT_SOLID_BOX.y1, PLAT_SOLID_BOX.x2, PLAT_SOLID_BOX.y2 })
        end

        pl.y_q = pl.y_q + pl.vy_q
        local dy_q = old_y_q - pl.y_q

        if pl.state == 100 then
            if pl.y_q >= 0xF400 then -- 244
                pl.y_q = 0xF400
                pl.timer = 120
                pl.state = 110
            end
        elseif pl.state == 110 then
            pl.timer = pl.timer - 1
            if pl.timer <= 0 then
                pl.vy_q = math.floor(-pl.vy_q / 2)
                pl.state = 200
            end
        elseif pl.state == 200 then
            if pl.y_q <= 0xCC00 then -- 204
                pl.y_q = 0xCC00
                pl.vy_q = 0
                pl.state = 0
            end
        end

        if dy_q ~= 0 then
            carry_riders_y(riders, dy_q)
        end

        local ppart = self:get_part(pl.name)
        if ppart then
            ppart:set_pos(q_to_f(pl.x_q), q_to_f(pl.y_q))
        end
    end
end

-- ---- Bouncing Solid Orbs (sub_807CC A8..D41C) ----

local function any_orb_near_spawn(self)
    if self.orbs[1].state ~= 0 and self.orbs[2].state ~= 0 and self.orbs[3].state ~= 0 then
        return false
    end
    for i = 1, 3 do
        local o = self.orbs[i]
        if o.state ~= 0 then
            local dx = o.x_q - self.body_x_q
            local dy = o.y_q + q_from_px(32) - self.body_y_q
            if isqrt_u64(dx * dx + dy * dy) < q_from_px(24) then
                return true
            end
        end
    end
    return false
end

local function orb_reflect(o, wall)
    local ang = o.angle
    if wall == 0 or wall == 1 then
        ang = 0x400 - ang
    elseif wall == 2 then
        if ang >= 0x200 then ang = 0x600 - ang else ang = 0x200 - ang end
    elseif wall == 3 then
        if ang >= 0x300 then ang = 0x600 - ang else ang = 0x200 - ang end
    end
    o.angle = band(ang, 0x3FF)
    o.vx_q = math.floor((cos_q14(o.angle) * o.speed_q) / 0x4000)
    o.vy_q = math.floor((sin_q14(o.angle) * o.speed_q) / 0x4000)
end

local function spawn_orb(self)
    for i = 1, 3 do
        local o = self.orbs[i]
        if o.state == 0 then
            o.state = 1
            o.stand_timer = 0
            o.blink_timer = 30
            o.x_q = self.body_x_q
            o.y_q = self.body_y_q - q_from_px(32)
            local r = band(rand32(), 0x3FF)
            local sec = math.floor(r / 128)
            if sec == 1 or sec == 5 then
                o.angle = r - 0x80
            elseif sec == 2 or sec == 6 then
                o.angle = r + 0x80
            else
                o.angle = r
            end
            o.speed_q = ORB_SPEEDS_Q[self.orb_speed_idx]
            o.vx_q = math.floor((cos_q14(o.angle) * o.speed_q) / 0x4000)
            o.vy_q = math.floor((sin_q14(o.angle) * o.speed_q) / 0x4000)
            local op = self:get_part(o.part_name)
            if op then
                op:set_anim("boss_final_proj", 0)
                op:set_pos(q_to_f(o.x_q), q_to_f(o.y_q))
                op:set_visible(true)
                op:set_box("solid", nil)
            end
            self:play_sound("se.final_boss.attack_2")
            self.orb_speed_idx = (self.orb_speed_idx + 1) % 3
            return
        end
    end
end

local function collide_orbs(self, idx)
    local start_j = ORB_COLL_START[idx - 1]
    local o1 = self.orbs[idx]
    local hit_any = false
    for j = start_j, 2 do
        local j1 = j + 1
        if j1 ~= idx then
            local o2 = self.orbs[j1]
            if o2.state ~= 0 then
                local dx_q = o1.x_q - o2.x_q
                local dy_q = o1.y_q - o2.y_q
                local len_q = isqrt_u64(dx_q * dx_q + dy_q * dy_q)
                if q_to_px(len_q) < 20 then
                    o1.angle = band(atan2_1024(q_to_px(dy_q), q_to_px(dx_q)), 0x3FF)
                    o2.angle = band(o1.angle + 0x200, 0x3FF)
                    local mx_q = math.floor((o1.x_q + o2.x_q) / 2)
                    local my_q = math.floor((o1.y_q + o2.y_q) / 2)
                    o1.x_q = mx_q + math.floor((cos_q14(o1.angle) * 11) / 0x40)
                    o1.y_q = my_q + math.floor((sin_q14(o1.angle) * 11) / 0x40)
                    o1.vx_q = math.floor((cos_q14(o1.angle) * o1.speed_q) / 0x4000)
                    o1.vy_q = math.floor((sin_q14(o1.angle) * o1.speed_q) / 0x4000)
                    o2.x_q = mx_q + math.floor((cos_q14(o2.angle) * 11) / 0x40)
                    o2.y_q = my_q + math.floor((sin_q14(o2.angle) * 11) / 0x40)
                    o2.vx_q = math.floor((cos_q14(o2.angle) * o2.speed_q) / 0x4000)
                    o2.vy_q = math.floor((sin_q14(o2.angle) * o2.speed_q) / 0x4000)
                    hit_any = true
                end
            end
        end
    end
    if hit_any then
        self:play_sound("se.final_boss.attack_2")
    end
end

local function bounce_orb_screen(self, o)
    local cam_x = (sa3 and sa3.camera and sa3.camera.x) or 0
    local cam_y = (sa3 and sa3.camera and sa3.camera.y) or 0
    local sx = q_to_px(o.x_q) - cam_x
    local sy = q_to_px(o.y_q) - cam_y
    local wy_px = q_to_px(o.y_q)
    local bounced = 0
    if sy <= 0 and o.angle > 0x200 then
        orb_reflect(o, 0)
        bounced = 1
    end
    if (wy_px + 8) > 0xBF and o.angle <= 0x1FF then
        if bounced == 0 then
            orb_reflect(o, 1)
            bounced = 2
        else
            self:play_sound("se.final_boss.attack_2")
            return bounced
        end
    end
    if bounced == 0 then
        if sy > (view_height() + 19) or sx <= -20 or sx > (view_width() + 19) then
            o.state = 0
            local op = self:get_part(o.part_name)
            if op then
                op:set_visible(false)
                op:set_box("solid", nil)
            end
            return 3
        end
    else
        self:play_sound("se.final_boss.attack_2")
    end
    return bounced
end

local function update_orbs(self, plist)
    for i = 1, 3 do
        local o = self.orbs[i]
        local op = self:get_part(o.part_name)
        if o.state == 1 then
            local old_x_q, old_y_q = o.x_q, o.y_q
            local riders = {}
            if o.blink_timer == 0 then
                riders = find_players_riding_box(plist, q_to_f(old_x_q), q_to_f(old_y_q),
                    { ORB_SOLID_BOX.x1, ORB_SOLID_BOX.y1, ORB_SOLID_BOX.x2, ORB_SOLID_BOX.y2 })
            end

            o.x_q = o.x_q + o.vx_q
            o.y_q = o.y_q + o.vy_q
            collide_orbs(self, i)
            local dy_q = old_y_q - o.y_q
            bounce_orb_screen(self, o)

            if o.state == 1 then
                if o.blink_timer == 0 then
                    carry_riders_y(riders, dy_q)
                    if op then op:set_box("solid", ORB_SOLID_BOX) end
                    for idx, p in ipairs(riders) do
                        if idx == 1 and q_to_px(o.y_q) <= 32 and (p.invulnerable_frames or 0) == 0 and (self.hp or 0) > 0 then
                            self:hurt_player(p)
                        end
                    end
                else
                    if op then op:set_box("solid", nil) end
                end

                local stood = (#riders > 0)
                if o.stand_timer ~= 0 then
                    o.stand_timer = o.stand_timer + 1
                    if o.stand_timer == 0xF0 then -- 240f
                        for _, p in ipairs(riders) do
                            if not p.dead then
                                self:hurt_player(p)
                            end
                        end
                        o.state = 100
                    end
                end
                if stood then
                    if o.stand_timer == 0 then o.stand_timer = 1 end
                else
                    o.stand_timer = 0
                end
            end
        elseif o.state == 100 then
            o.stand_timer = 30
            o.state = 110
            o.blink_timer = 0
            self:play_sound("se.final_boss.beam") -- SE_569
            if op then
                op:set_anim("boss_final_explosion", 0)
                op:set_box("solid", nil)
                op:set_visible(true)
            end
        elseif o.state == 110 then
            o.stand_timer = o.stand_timer - 1
            if o.stand_timer <= 0 then
                o.state = 0
                if op then
                    op:set_visible(false)
                    op:set_box("solid", nil)
                end
            end
        end

        if o.state ~= 0 and op then
            op:set_pos(q_to_f(o.x_q), q_to_f(o.y_q))
            if o.blink_timer > 0 then
                op:set_visible((o.blink_timer % 2) == 1)
                o.blink_timer = o.blink_timer - 1
            else
                op:set_visible(true)
            end
        elseif op then
            op:set_visible(false)
            op:set_box("solid", nil)
        end
    end
end

-- ---- Hand State Machines (sub_807DCD8..sub_807ECFC) ----

local function init_hand_state(self, side, state)
    local h = self.hands[side]
    h.vx_q = 0
    h.vy_q = 0
    h.timer = 1
    h.sub_state = 0
    h.state = state
    h.unk19 = 0
    h.solid_enabled = 1
end

local function find_swattable_orb(self, threshold_x_q, side)
    for i = 1, 3 do
        local o = self.orbs[i]
        if o.state ~= 0 then
            if side == 0 then
                if o.x_q <= threshold_x_q and o.angle > 0x100 and o.angle < 0x300 then
                    return 0x80 + i
                end
            else
                if o.x_q >= threshold_x_q then
                    local rel = (o.angle - 0x100) % 0x10000
                    if rel > 0x200 then
                        return 0x80 + i
                    end
                end
            end
        end
    end
    return 0
end

local function hand_state_swat_orb(self, side)
    local h = self.hands[side]
    if h.sub_state == 0 then
        local thresh = (side == 0) and (h.x_q + q_from_px(50)) or (h.x_q - q_from_px(50))
        local hit = find_swattable_orb(self, thresh, side)
        if hit ~= 0 then
            h.unk19 = hit
            h.sub_state = 10
        end
    elseif h.sub_state == 10 then
        local orb_idx = band(h.unk19, 0x7F)
        local o = self.orbs[orb_idx]
        if not o or o.state == 0 then
            h.unk19 = 0
            h.timer = 60
            h.sub_state = 20
        else
            h.vy_q = (o.y_q > h.y_q) and q_from_px(2) or -q_from_px(2)
            h.y_q = h.y_q + h.vy_q
            local dx_px = q_to_px(math.abs(h.x_q - o.x_q))
            local dy_px = q_to_px(math.abs(h.y_q - o.y_q))
            if dx_px < 16 and dy_px < 32 then
                orb_reflect(o, side + 2)
                self:play_sound("se.final_boss.attack_2")
                h.unk19 = 0
                h.timer = 60
                h.sub_state = 20
            end
        end
    elseif h.sub_state == 20 then
        h.timer = h.timer - 1
        if h.timer <= 0 then
            h.sub_state = 0
        end
    end
end

local function hand_state_plat_slam(self, side, plist)
    local h = self.hands[side]
    if h.sub_state == 0 then
        h.vy_q = -q_from_px(2)
        h.unk1A = 0
        h.sub_state = 10
    elseif h.sub_state == 10 then
        if side == 0 then
            if h.rot ~= 0x100 then h.rot = band(h.rot + 0x10, 0x3FF) end
        else
            if h.rot ~= 0x300 then h.rot = band(h.rot - 0x10, 0x3FF) end
        end
        local top_y_q = self.body_y_q - q_from_px(64)
        h.y_q = h.y_q + h.vy_q
        if h.y_q > top_y_q then
            return
        end
        h.vx_q = (side == 0) and q_from_px(2) or -q_from_px(2)
        h.sub_state = 20
    elseif h.sub_state == 20 then
        h.x_q = h.x_q + h.vx_q
        if side == 0 then
            if h.vx_q >= 0 then
                if h.x_q >= 0x66800 then h.x_q = 0x66800; h.vx_q = -h.vx_q end
            else
                if h.x_q <= 0x61400 then h.x_q = 0x61400; h.vx_q = -h.vx_q end
            end
        else
            if h.vx_q >= 0 then
                if h.x_q >= 0x6DC00 then h.x_q = 0x6DC00; h.vx_q = -h.vx_q end
            else
                if h.x_q <= 0x68800 then h.x_q = 0x68800; h.vx_q = -h.vx_q end
            end
        end
        if band(h.unk1A, 0x80) ~= 0 then
            local tidx = band(h.unk1A, 0x7F) + 1
            local pl = self.platforms[tidx]
            if pl and q_to_px(math.abs(pl.x_q - h.x_q)) <= 1 then
                h.x_q = pl.x_q
                h.timer = 30
                h.sub_state = 30
                h.vy_q = 0x600 -- 6 px/f
            end
        end
    elseif h.sub_state == 30 then
        h.timer = h.timer - 1
        if h.timer <= 0 then
            h.sub_state = 100
        end
    elseif h.sub_state == 100 then
        update_hand_box_for_mode(self, side, 1)
        local old_y_q = h.y_q
        local riders = find_players_riding_box(plist, q_to_f(h.x_q), q_to_f(old_y_q), h.cur_box)
        h.y_q = h.y_q + h.vy_q
        local dy_q = old_y_q - h.y_q
        carry_riders_y(riders, dy_q)

        local tidx = band(h.unk1A, 0x7F) + 1
        local pl = self.platforms[tidx]
        if pl and pl.vy_q <= 0 then
            local diff_px = q_to_px(math.abs(h.y_q - pl.y_q))
            if diff_px < 20 then
                pl.vy_q = h.vy_q
                pl.state = 100
                self:play_sound("se.final_boss.charge") -- SE_570
            end
        end
        if h.y_q >= 0xF400 then -- 244
            h.vy_q = -q_from_px(1.5)
            h.timer = PLAT_SLAM_WAITS[band(rand32(), 3)]
            h.sub_state = 110
        end
    elseif h.sub_state == 110 then
        update_hand_box_for_mode(self, side, 1)
        h.timer = h.timer - 1
        if h.timer <= 0 then
            h.sub_state = 120
            h.solid_enabled = 1
        end
    elseif h.sub_state == 120 then
        update_hand_box_for_mode(self, side, 1)
        local old_y_q = h.y_q
        local riders = find_players_riding_box(plist, q_to_f(h.x_q), q_to_f(old_y_q), h.cur_box)
        h.y_q = h.y_q + h.vy_q
        local dy_q = old_y_q - h.y_q
        carry_riders_y(riders, dy_q)

        local top_y_q = self.body_y_q - q_from_px(64)
        if h.y_q <= top_y_q then
            for _, p in ipairs(riders) do
                p:set_flag(MOVESTATE_COLLIDING_ENT, false)
                if not p.dead then p:set_state("shared.ground") end
            end
            h.solid_enabled = 0
            h.sub_state = 200
        end
    elseif h.sub_state == 200 then
        local done = false
        if side == 0 then
            h.rot = band(h.rot - 0x10, 0x3FF)
            if h.rot == 0x100 then done = true end
        else
            h.rot = band(h.rot + 0x10, 0x3FF)
            if h.rot == 0x300 then done = true end
        end
        if done then
            h.timer = 30
            h.sub_state = 210
        end
    elseif h.sub_state == 210 then
        h.timer = h.timer - 1
        if h.timer <= 0 then
            h.sub_state = 1000
        end
    elseif h.sub_state == 300 then
        h.vx_q = (side == 0) and -q_from_px(2) or q_from_px(2)
        h.sub_state = 310
    elseif h.sub_state == 310 then
        h.x_q = h.x_q + h.vx_q
        if side == 0 then
            if h.x_q <= 0x61400 then h.x_q = 0x61400; h.sub_state = 320 end
        else
            if h.x_q >= 0x6DC00 then h.x_q = 0x6DC00; h.sub_state = 320 end
        end
    elseif h.sub_state == 320 then
        if side == 0 then
            h.rot = band(h.rot - 0x10, 0x3FF)
        else
            h.rot = band(h.rot + 0x10, 0x3FF)
        end
        if h.rot == 0 then
            h.solid_enabled = 1
            h.sub_state = 350
        end
    end
end

local function hand_state_clap_grab(self, side, plist)
    local h = self.hands[side]
    local p1 = plist[1]
    if h.sub_state == 0 then
        h.vx_q = 0
        h.vy_q = 0
        h.grab_count = 0
        h.accel_y_q = 0
        h.timer = 0x79 -- 121
        h.sub_state = 10
    elseif h.sub_state == 10 then
        h.vy_q = h.vy_q + h.accel_y_q
        if h.vy_q < 0 then
            if h.vy_q <= -q_from_px(2) then h.vy_q = -q_from_px(2) end
        else
            if h.vy_q >= q_from_px(2) then h.vy_q = q_from_px(2) end
        end
        h.y_q = h.y_q + h.vy_q
        h.timer = h.timer - 1
        if h.timer <= 0 then
            h.vx_q = (side == 0) and q_from_px(4) or -q_from_px(4)
            h.sub_state = 100
            h.solid_enabled = 0
            return
        end
        if (h.timer % 10) == 0 and p1 then
            if h.y_q > (p1.y_q - q_from_px(16)) then
                h.accel_y_q = -0x40
            else
                h.accel_y_q = 0x40
            end
        end
    elseif h.sub_state == 100 then
        local arrived = false
        h.x_q = h.x_q + h.vx_q
        if side == 0 then
            if h.x_q >= q_from_px(1640) then h.x_q = q_from_px(1640); arrived = true end
        else
            if h.x_q <= q_from_px(1672) then h.x_q = q_from_px(1672); arrived = true end
        end
        if arrived then
            h.sub_state = 200
            if side == 1 then
                if p1 and (p1.invulnerable_frames or 0) == 0 and not p1.dead then
                    local gx = q_to_f(self.body_x_q)
                    local gy = q_to_f(h.y_q)
                    local px = q_to_f(p1.x_q)
                    local py = q_to_f(p1.y_q)
                    local phw = p1.half_width or 8
                    local phh = p1.half_height or 14
                    if (px + phw) >= (gx - 16) and (px - phw) <= (gx + 16)
                       and (py + phh) >= (gy - 16) and (py - phh) <= (gy + 30) then
                        h.grab_count = 1
                        fire_boss_event(self, 160)
                        p1:set_state("final_boss_intro_stumble")
                        p1:set_state("final_boss_hand_grabbed")
                        p1.x_q = self.body_x_q
                        p1.y_q = h.y_q
                    end
                end
                self:play_sound("se.final_boss.shockwave") -- SE_571
            end
        end
    elseif h.sub_state == 200 then
        if side == 1 then
            local hl = self.hands[0]
            if hl.sub_state == 200 then
                if h.grab_count ~= 0 then
                    hl.sub_state = 300
                    h.sub_state = 300
                else
                    hl.sub_state = 500
                    h.sub_state = 500
                end
                h.vx_q = -h.vx_q
                hl.vx_q = -hl.vx_q
            end
        end
    elseif h.sub_state == 300 then
        h.vy_q = -q_from_px(8)
        h.grab_count = 4
        h.sub_state = 310
    elseif h.sub_state == 310 then
        h.y_q = h.y_q + h.vy_q
        h.vy_q = h.vy_q + 0x80 -- +0.5 px/f
        if side == 1 and h.grab_count ~= 0 and p1 then
            p1.x_q = self.body_x_q
            p1.y_q = h.y_q
        end
        if h.y_q >= q_from_px(176) and h.vy_q >= 0 then
            h.y_q = q_from_px(176)
            h.timer = 30
            h.sub_state = 320
            if side == 1 then
                self:play_sound("se.final_boss.shield") -- SE_572
                self:screen_shake(0x800, 0x20, 0x18)
            end
        end
    elseif h.sub_state == 320 then
        if side == 1 and h.grab_count > 0 and p1 then
            p1.x_q = self.body_x_q
            p1.y_q = h.y_q
        end
        h.timer = h.timer - 1
        if h.timer <= 0 then
            if h.grab_count > 0 then
                h.grab_count = h.grab_count - 1
            end
            if h.grab_count <= 1 then
                if side == 1 and h.grab_count ~= 0 and p1 then
                    if (p1.invulnerable_frames or 0) > 0 or (p1.invincible_frames or 0) > 0 then
                        p1.cam_offset_y_q = 0
                        p1:set_flag(MOVESTATE_COLLIDING_ENT, false)
                        p1:set_state("shared.ground")
                        p1.invulnerable_frames = 120
                    else
                        p1:hurt()
                    end
                end
                h.sub_state = 500
                h.solid_enabled = 1
            else
                h.vy_q = -q_from_px(10)
                h.sub_state = 310
            end
        end
    elseif h.sub_state == 500 then
        local arrived = false
        h.x_q = h.x_q + h.vx_q
        if side == 0 then
            if h.x_q <= q_from_px(1556) then h.x_q = q_from_px(1556); arrived = true end
        else
            if h.x_q >= q_from_px(1756) then h.x_q = q_from_px(1756); arrived = true end
        end
        if arrived then
            h.sub_state = 1000
        end
    end
end

local function aim_punch_hand(self, side, plist)
    local h = self.hands[side]
    local p1 = plist[1]
    if not p1 then return end
    local dx = q_to_px(p1.x_q) - q_to_px(h.x_q)
    local dy = q_to_px(p1.y_q) - q_to_px(h.y_q)
    local vx_q, vy_q = normalize_vec(dx, dy, 8)
    h.vx_q = vx_q
    h.vy_q = vy_q
    local dqx = p1.x_q - h.x_q
    local dqy = p1.y_q - h.y_q
    h.punch_dist = isqrt_u64(dqx * dqx + dqy * dqy)
    h.punch_step = math.floor(h.punch_dist / 16)
    h.punch_prog = 0
    h.timer = 10
    h.sub_state = 200
    -- Dynamic OAM order so the punching hand draws in front of the other
    local hr_part = self:get_part("hand_r")
    if hr_part then
        hr_part:set_oam_order((side ~= 0) and 19 or 20)
    end
end

local function hand_state_zoom_punch(self, side)
    local h = self.hands[side]
    if h.sub_state == 0 then
        set_hand_anim(self, side, 1)
        local tx = (side == 0) and 0x630 or 0x6C0 -- 1584 or 1728
        local dx = tx - q_to_px(h.x_q)
        local dy = 0x60 - q_to_px(h.y_q)       -- 96
        local vx_q, vy_q = normalize_vec(dx, dy, 8)
        h.vx_q = vx_q * 2
        h.vy_q = vy_q * 2
        h.orbit_ang = 0x300
        h.sub_state = 10
    elseif h.sub_state == 10 then
        h.x_q = h.x_q + h.vx_q
        h.y_q = h.y_q + h.vy_q
        if h.y_q <= q_from_px(96) then
            h.solid_enabled = 0
            h.timer = 10
            h.sub_state = 20
        end
        if side == 0 then
            if h.rot ~= 0x100 then h.rot = band(h.rot + 0x10, 0x3FF) end
        else
            if h.rot ~= 0x300 then h.rot = band(h.rot - 0x10, 0x3FF) end
        end
    elseif h.sub_state == 20 then
        h.timer = h.timer - 1
        if h.timer <= 0 then
            h.timer = 0
            h.sub_state = 100
        end
    elseif h.sub_state == 100 then
        if side == 0 then
            h.x_q = 0x63000 + math.floor((cos_q14(h.orbit_ang) * 24) / 0x40)
            h.y_q = 0x7800  + math.floor((sin_q14(h.orbit_ang) * 24) / 0x40)
            h.orbit_ang = band(h.orbit_ang - 0x10, 0x3FF)
        else
            h.x_q = q_from_px(1728) + math.floor((cos_q14(h.orbit_ang) * 24) / 0x40)
            h.y_q = q_from_px(120)  + math.floor((sin_q14(h.orbit_ang) * 24) / 0x40)
            h.orbit_ang = band(h.orbit_ang + 0x10, 0x3FF)
        end
        h.timer = h.timer + 0x10
        if h.timer >= 0x800 then
            h.sub_state = 110
        end
    elseif h.sub_state == 200 then
        h.timer = h.timer - 1
        if h.timer <= 0 then
            self:play_sound("se.final_boss.phase") -- 0x23D
            h.sub_state = 210
        end
    elseif h.sub_state == 210 then
        local done = 0
        if h.punch_prog < h.punch_dist then
            h.punch_prog = h.punch_prog + h.punch_step
            h.x_q = h.x_q + math.floor((h.vx_q * h.punch_step) / 0x100)
            h.y_q = h.y_q + math.floor((h.vy_q * h.punch_step) / 0x100)
        else
            done = bor(done, 1)
        end
        if h.scale_x_q < 0x200 then
            h.scale_x_q = h.scale_x_q + 0x10
            h.scale_y_q = h.scale_y_q + 0x10
        else
            done = bor(done, 2)
        end
        if h.scale_x_q > 0x180 then
            update_hand_box_for_mode(self, side, 2)
            h.solid_enabled = 1
        end
        if done ~= 3 then return end
        h.timer = 10
        h.sub_state = 220
    elseif h.sub_state == 220 then
        if h.scale_x_q > 0x180 then
            update_hand_box_for_mode(self, side, 2)
        end
        h.timer = h.timer - 1
        if h.timer <= 0 then
            h.sub_state = 230
            h.solid_enabled = 0
        end
    elseif h.sub_state == 230 then
        local done = 0
        if h.punch_prog > 0 then
            h.punch_prog = h.punch_prog - h.punch_step
            h.x_q = h.x_q + math.floor((h.vx_q * (-h.punch_step)) / 0x100)
            h.y_q = h.y_q + math.floor((h.vy_q * (-h.punch_step)) / 0x100)
        else
            done = bor(done, 1)
        end
        if h.scale_x_q > 0x100 then
            h.scale_x_q = h.scale_x_q - 0x10
            h.scale_y_q = h.scale_y_q - 0x10
        else
            done = bor(done, 2)
        end
        if done == 3 then
            h.sub_state = 110
        end
    elseif h.sub_state == 300 then
        local tx = (side == 0) and 0x614 or 0x6DC
        local dx = tx - q_to_px(h.x_q)
        local dy = 0x98 - q_to_px(h.y_q)
        local vx_q, vy_q = normalize_vec(dx, dy, 8)
        h.vx_q = vx_q * 2
        h.vy_q = vy_q * 2
        set_hand_anim(self, side, 3)
        h.solid_enabled = 1
        h.sub_state = 310
    elseif h.sub_state == 310 then
        h.x_q = h.x_q + h.vx_q
        h.y_q = h.y_q + h.vy_q
        if side == 0 then
            if h.x_q <= 0x61400 then h.sub_state = 1000 end
            if h.rot ~= 0 then h.rot = band(h.rot - 0x10, 0x3FF) end
        else
            if h.x_q >= 0x6DC00 then h.sub_state = 1000 end
            if h.rot ~= 0 then h.rot = band(h.rot + 0x10, 0x3FF) end
        end
    end
end

-- Exact GBA sub_807E99C (Guard cockpit)
local function hand_state_guard(self, side)
    local h = self.hands[side]
    if h.sub_state == 0 then
        local gx = q_to_px(self.cockpit_x_q) + ((side == 0) and -32 or 32)
        local gy = q_to_px(self.cockpit_y_q)
        local vx_q, vy_q = normalize_vec(gx - q_to_px(h.x_q), gy - q_to_px(h.y_q), 8)
        h.vx_q = vx_q * 2
        h.vy_q = vy_q * 2
        h.sub_state = 10
    elseif h.sub_state == 10 then
        h.x_q = h.x_q + h.vx_q
        h.y_q = h.y_q + h.vy_q
        if side == 0 then
            if h.x_q >= (self.cockpit_x_q - q_from_px(32)) then h.sub_state = 20 end
        else
            if h.x_q <= (self.cockpit_x_q + q_from_px(32)) then h.sub_state = 20 end
        end
    elseif h.sub_state == 20 then
        if side == 1 then
            local hl = self.hands[0]
            if hl.sub_state == 20 then
                hl.sub_state = 30
                h.sub_state = 30
            end
        end
    elseif h.sub_state == 30 then
        set_hand_anim(self, side, 4)
        h.sub_state = 31
    elseif h.sub_state == 31 then
        if side == 0 then
            h.rot = band(h.rot - 8, 0x3FF)
            if h.rot == 0x300 then
                h.sub_state = 100
                self.unkC = 10
            end
        else
            h.rot = band(h.rot + 8, 0x3FF)
            if h.rot == 0x100 then
                h.sub_state = 100
            end
        end
    end
end

-- Exact GBA sub_807EBB8 (Return to rest)
local function hand_state_return(self, side)
    local h = self.hands[side]
    if h.sub_state == 0 then
        local tx = (side == 0) and 0x614 or 0x6DC
        local vx_q, vy_q = normalize_vec(tx - q_to_px(h.x_q), 0x98 - q_to_px(h.y_q), 8)
        h.vx_q = vx_q * 2
        h.vy_q = vy_q * 2
        set_hand_anim(self, side, 5)
        h.sub_state = 10
    elseif h.sub_state == 10 then
        h.rot = band(h.rot + ((side == 0) and 8 or -8), 0x3FF)
        if h.rot == 0 then
            h.sub_state = 20
        end
    elseif h.sub_state == 20 then
        h.x_q = h.x_q + h.vx_q
        h.y_q = h.y_q + h.vy_q
        if side == 0 then
            if h.x_q <= 0x61400 then
                h.x_q = 0x61400
                h.y_q = 0x9800
                h.sub_state = 30
                self.unkC = 100
            end
        else
            if h.x_q >= 0x6DC00 then
                h.x_q = 0x6DC00
                h.y_q = 0x9800
                h.sub_state = 30
            end
        end
    end
end

-- Exact GBA sub_807ECFC (Defeat fall)
local function hand_state_defeat_fall(self, side)
    local h = self.hands[side]
    if h.sub_state == 0 then
        h.vx_q = 0
        h.vy_q = -q_from_px(3)
        h.timer = 0
        h.sub_state = 10
    elseif h.sub_state == 10 then
        h.x_q = h.x_q + h.vx_q
        h.y_q = h.y_q + h.vy_q
        h.vy_q = h.vy_q + 0x40
        h.timer = h.timer + 1
        if (h.timer % 2) == 1 then
            escape.spawn_effect_particle(self, 7, q_to_px(h.x_q), q_to_px(h.y_q), 0x300, 0, 30, 0)
        end
        if q_to_px(h.y_q) > 0x12C00 then
            h.sub_state = 1000
        end
    end
end

local function update_hands(self, plist)
    local lives = self.hp or 0
    for side = 0, 1 do
        local h = self.hands[side]
        update_hand_box_for_mode(self, side, 0)
        if h.state == 1 then
            hand_state_swat_orb(self, side)
        elseif h.state == 2 then
            hand_state_plat_slam(self, side, plist)
        elseif h.state == 3 then
            hand_state_clap_grab(self, side, plist)
        elseif h.state == 4 then
            hand_state_zoom_punch(self, side)
        elseif h.state == 5 then
            hand_state_guard(self, side)
        elseif h.state == 10 then
            hand_state_return(self, side)
        elseif h.state == 11 then
            hand_state_defeat_fall(self, side)
        end

        if h.state == 3 and h.grab_count ~= 0 and plist[1] and plist[1].state ~= "final_boss_hand_grabbed" then
            h.grab_count = 0
        end

        local part = self:get_part(h.part_name)
        if part then
            part:set_pos(q_to_f(h.x_q), q_to_f(h.y_q))
            part:set_rotation((h.rot * 360.0) / 1024.0)
            part:set_scale(h.scale_x_q / 256.0, h.scale_y_q / 256.0)
            if h.solid_enabled ~= 0 and lives > 0 then
                local b = h.cur_box
                part:set_box("solid", { x1 = b[1], y1 = b[2], x2 = b[3], y2 = b[4] })
            else
                part:set_box("solid", nil)
            end
        end
    end
end

local function begin_return_guard(self)
    local lives = self.hp or 0
    local idx = (lives ~= 0) and (lives - 1) or 0
    self.unk8 = WAIT_BEFORE_RETURN[idx] or 30
    self.unkC = 0
    self.unk1 = 5
end

-- ---- Combat States (gUnknown_08E2ED00[0..5]) ----

local function combat_choose_attack(self)
    local r = rand32() % 10000
    local pinch = (self.hp or 0) <= (self.pinch_hp or 4)
    if not pinch then
        self.unk1 = NON_PINCH_ATTACKS[self.unk12]
        self.unk12 = band(self.unk12 + 1, 3)
    else
        if r < 2500 then
            self.unk1 = 1
        elseif r < 5000 then
            self.unk1 = 2
        elseif r < 7500 then
            self.unk1 = 3
        else
            self.unk1 = 4
        end
    end
    self.unk8 = 1
    self.unkC = 0
end

local function combat_attack_orbs(self, plist)
    local done_flag = false
    if self.unkC == 0 then
        for i = 1, 3 do
            local o = self.orbs[i]
            o.state = 0
            o.x_q = self.body_x_q
            o.y_q = self.body_y_q - q_from_px(32)
        end
        self.unk2 = band(rand32(), 1)
        self.unkA = 600
        self.unk8 = 1
        self.unkC = 10
        init_hand_state(self, 0, 1)
        init_hand_state(self, 1, 1)
    elseif self.unkC == 10 then
        if self.unk2 == 0 then
            self.unkA = self.unkA - 1
            if self.unkA <= 0 then done_flag = true end
        elseif self.unk16 ~= 0 then
            done_flag = true
        end
        if done_flag then
            for i = 1, 3 do
                if self.orbs[i].state == 1 then
                    self.orbs[i].stand_timer = 239
                end
            end
            self.unk8 = 60
            self.unkC = 1000
        else
            self.unk8 = self.unk8 - 1
            if self.unk8 <= 0 then
                if not any_orb_near_spawn(self) then
                    spawn_orb(self)
                    self.unk8 = 60
                else
                    self.unk8 = 1
                end
            end
        end
    elseif self.unkC == 1000 then
        self.unk8 = self.unk8 - 1
        if self.unk8 <= 0 then
            init_hand_state(self, 0, 5)
            init_hand_state(self, 1, 5)
            begin_return_guard(self)
        end
    end
    update_orbs(self, plist)
end

local function combat_attack_plat_slam(self)
    if self.unkC == 0 then
        init_hand_state(self, 0, 2)
        init_hand_state(self, 1, 2)
        self.unk8 = 240
        self.unkE = 1
        self.unkC = 10
    elseif self.unkC == 10 then
        self.unk8 = self.unk8 - 1
        if self.unk8 <= 0 then self.unkC = 20 end
    elseif self.unkC == 20 then
        self.unk3 = band(math.floor((rand32() % 10000) / 4), 3)
        if self.unk3 == 0 then
            self.hands[0].unk1A = 0x80; self.hands[1].unk1A = 0x82
        elseif self.unk3 == 1 then
            self.hands[0].unk1A = 0x80; self.hands[1].unk1A = 0x83
        elseif self.unk3 == 2 then
            self.hands[0].unk1A = 0x81; self.hands[1].unk1A = 0x82
        else
            self.hands[0].unk1A = 0x81; self.hands[1].unk1A = 0x83
        end
        self.unkC = 100
    elseif self.unkC == 100 then
        if self.hands[0].sub_state == 1000 and self.hands[1].sub_state == 1000 then
            self.unkE = self.unkE + 1
            self.unkC = 200
        end
    elseif self.unkC == 200 then
        self.hands[0].sub_state = 300
        self.hands[1].sub_state = 300
        self.unkC = 500
    elseif self.unkC == 500 then
        if self.hands[0].sub_state == 350 and self.hands[1].sub_state == 350 then
            self.unkC = 1000
        end
    elseif self.unkC == 1000 then
        init_hand_state(self, 0, 5)
        init_hand_state(self, 1, 5)
        begin_return_guard(self)
    end
end

local function combat_attack_clap(self)
    if self.unkC == 0 then
        init_hand_state(self, 0, 3)
        init_hand_state(self, 1, 3)
        self.unk8 = 1
        self.unkE = 0
        self.unkC = 10
    elseif self.unkC == 10 then
        if self.hands[0].sub_state == 1000 and self.hands[1].sub_state == 1000 then
            self.unkC = 1000
        end
    elseif self.unkC == 1000 then
        init_hand_state(self, 0, 5)
        init_hand_state(self, 1, 5)
        begin_return_guard(self)
    end
end

local function combat_attack_zoom_punch(self, plist)
    if self.unkC == 0 then
        init_hand_state(self, 0, 4)
        init_hand_state(self, 1, 4)
        self.unk8 = 1
        self.unkE = 0
        self.unkC = 10
    elseif self.unkC == 10 then
        if self.hands[0].sub_state == 110 and self.hands[1].sub_state == 110 then
            self.unk8 = 30
            self.unkC = 100
        end
    elseif self.unkC == 100 then
        self.unk8 = self.unk8 - 1
        if self.unk8 <= 0 then
            self.unkC = 110
        end
        if self.unk8 == 10 then
            if self.unkE == 0 and plist[1] then
                local cam_x = (sa3 and sa3.camera and sa3.camera.x) or 0
                local psx = q_to_px(plist[1].x_q) - cam_x
                self.unk2 = (psx <= (view_center_x() - 1)) and 0 or 1
            end
            local hand_side = PUNCH_SEQ[self.unk2][self.unkE]
            aim_punch_hand(self, hand_side, plist)
        end
    elseif self.unkC == 110 then
        if self.hands[0].sub_state == 110 and self.hands[1].sub_state == 110 then
            self.unkE = self.unkE + 1
            if self.unkE <= 2 then
                self.unk8 = 30
                self.unkC = 100
            else
                -- Note: matches boss_final.c:1120 (unkC = 0x1FE = 510, unk8 = 60)
                self.unkC = 510
                self.unk8 = 60
            end
        end
    elseif self.unkC == 500 then
        if self.hands[0].sub_state == 1000 and self.hands[1].sub_state == 1000 then
            self.unkC = 1000
        end
    elseif self.unkC == 510 then
        self.unk8 = self.unk8 - 1
        if self.unk8 <= 0 then
            self.unkC = 1000
        end
    elseif self.unkC == 1000 then
        init_hand_state(self, 0, 5)
        init_hand_state(self, 1, 5)
        begin_return_guard(self)
    end
end

local function combat_wait_return(self)
    if self.unkC == 10 then
        self.unk8 = self.unk8 - 1
        if self.unk8 <= 0 then
            self.unkC = 20
            init_hand_state(self, 0, 10)
            init_hand_state(self, 1, 10)
        end
    elseif self.unkC == 100 then
        self.unk8 = 1
        self.unkC = 0
        self.unk1 = 0
    end
end

-- Exact GBA sub_807ED8C (Hit shake/flash & Defeat sequence)
local function update_damage_and_defeat(self, plist)
    if self.unk16 == 0 then
        local vulnerable = (self.main_phase == "combat" and self.unk1 >= 1 and self.unk1 <= 4)
        local gl = self:get_part("core_glass")
        if gl then
            if vulnerable then
                if self.register_homing_target then
                    self:register_homing_target(q_to_px(self.cockpit_x_q), q_to_px(self.cockpit_y_q))
                end
                gl:set_box("hurtbox", GLASS_BOX)
                gl:set_box("solid", GLASS_BOX)
            else
                gl:set_box("hurtbox", nil)
                gl:set_box("solid", nil)
            end
        end
    elseif self.unk16 == 1 then
        local gl = self:get_part("core_glass")
        if gl then
            gl:set_box("hurtbox", nil)
            gl:set_box("solid", nil)
        end
        self.unk14 = self.unk14 - 1
        if self.unk14 <= 0 then
            trigger_body_motion(self, 1)
            if (self.hp or 0) > 0 then
                set_eggman_anim(self, 0)
                self.unk16 = 0
            else
                self.unk14 = 60
                set_eggman_anim(self, 0)
                self.unk16 = 100
            end
        end
    elseif self.unk16 == 100 then
        self.unk14 = self.unk14 - 1
        if self.unk14 <= 0 then
            for _, p in ipairs(plist) do
                if p.dead and p.y < 230 then
                    self.unk14 = 4
                    return
                end
            end
            if sa3 and sa3.stage then sa3.stage.state = 4 end
            trigger_body_motion(self, 10)
            self:screen_shake(0x800, 4, 240)
            self.unk8 = WAIT_BEFORE_RETURN[0]
            self.unkC = 0
            self.unk1 = 5
            init_hand_state(self, 0, 11)
            init_hand_state(self, 1, 11)
            set_eggman_anim(self, 3)
            self:play_sound("se.boss_hit") -- 0x221
            fire_boss_event(self, 150)
            fire_boss_event(self, 0)
            self.unk16 = 200
        end
    elseif self.unk16 == 200 then
        if (self.unk14 % 2) == 1 then
            local ang = rand32() % 1024
            local rad = rand32() % 48
            local ox = q_to_px(math.floor((cos_q14(ang) * rad) / 0x40))
            local oy = q_to_px(math.floor((sin_q14(ang) * rad) / 0x40))
            escape.spawn_effect_particle(self, 7, q_to_px(self.body_x_q) + ox, q_to_px(self.body_y_q) + oy - 48,
                0x300, ang, 30, 0)
        end
        self.unk14 = self.unk14 + 1
        if band(self.unk14, 0x3F) == 0 then
            self:play_sound("se.boss_hit") -- 0x221
        end
        if self.body_mode ~= 0 then return end
        self.unk16 = 210
        self.unk14 = 60
        fire_boss_event(self, 10)
    elseif self.unk16 == 210 then
        self.unk14 = self.unk14 - 1
        if self.unk14 <= 0 then
            self.unk14 = 180
            self.unk16 = 220
            self:play_sound("se.boss_hit")
        end
    elseif self.unk16 == 220 then
        if (self.unk14 % 2) == 1 then
            local ang = band(rand32(), 0xFF) + 0x280
            local rad = rand32() % 48
            local ox = q_to_px(math.floor((cos_q14(ang) * rad) / 0x40))
            local oy = q_to_px(math.floor((sin_q14(ang) * rad) / 0x40))
            local spd = bor(0x400, q_from_px(band(rad, 3)))
            escape.spawn_effect_particle(self, 7, q_to_px(self.body_x_q) + ox, q_to_px(self.body_y_q) + oy - 96,
                spd, ang, 30, 0)
        end
        if band(self.unk14, 0x3F) == 0 then
            self:play_sound("se.boss_hit")
        end
        self.unk14 = self.unk14 - 1
        -- Hand off at unk14 == 60 into BossFinal_TriggerEnding (runs 32f whiteout -> sub_8002508)
        if self.unk14 <= 60 then
            self.hurt_anim_timer = 0
            apply_hit_flash(self, false)
            self.bg0_hidden = true
            if self.set_bg0_scroll then
                self:set_bg0_scroll(0, 0, false)
            end
            if self.trigger_final_ending then
                self:trigger_final_ending()
            end
            self:destroy()
            return true
        end
    end
    return false
end

-- ---- Boss Definition ----

local def = {
    style = "arena",
    hp = 8,
    invuln_frames = INVULN_FRAMES,
    music = "mus.vs.final_boss",
    pinch_music = "mus.vs.final_boss_pinch",

    on_intro = function(self)
        self.origin_x = self.x
        self.origin_y = self.y
        self.timer = 0
        self.hit_count = 0
        self.hurt_anim_timer = 0
        self.flash_qdelay = 0
        self.flash_phase = false
        self.flash_applied = "off"
        self.bg0_active = false
        self.bg0_hidden = false

        self.pinch_hp = is_easy_mode() and 3 or 4
        if is_easy_mode() and self.hp == 8 then
            self.hp = 6
        end

        self.main_phase = "pre_intro" -- pre_intro -> intro_rise -> combat
        self.unk1 = 0
        self.unk2 = 0
        self.unk3 = 0
        self.unk8 = 1
        self.unkA = 0
        self.unkC = 0
        self.unkE = 0
        self.orb_speed_idx = 0
        self.unk12 = 0
        self.unk14 = 1
        self.unk16 = 0

        self.body_x_q = q_from_px(self.origin_x)
        self.body_y_q = q_from_px(352)
        self.body_base_x_q = self.body_x_q
        self.body_base_y_q = self.body_y_q
        self.body_shake_idx = 0
        self.body_mode = 0
        self.body_sink_vy_q = 0
        self.cockpit_x_q = self.body_x_q
        self.cockpit_y_q = self.body_y_q - q_from_px(72)

        self:lock_arena(self.origin_x - 120, self.origin_x + 120, 0, 216)

        -- 4 Altar Emerald platforms: x = 1567 + i*59, y = 204
        self.platforms = {}
        for i = 1, PLATFORM_COUNT do
            local name = "plat_" .. i
            local px = (self.origin_x - 89) + (i - 1) * 59
            local py = 204
            self.platforms[i] = {
                name = name,
                x_q = q_from_px(px),
                y_q = q_from_px(py),
                vy_q = 0,
                timer = 0,
                state = 0,
            }
            self:add_part(name, {
                anim = "boss_7_wide_platform",
                variant = 0,
                x = px,
                y = py,
                solid = PLAT_SOLID_BOX,
                oam_order = 20,
                priority = 1,
            })
        end

        self:add_part("eggman", {
            anim = "boss_final_eggman",
            variant = 0,
            x = q_to_f(self.cockpit_x_q),
            y = q_to_f(self.cockpit_y_q),
            visible = false,
            oam_order = 22,
            priority = 2,
        })
        self:add_part("core_glass", {
            anim = "boss_final_glass",
            variant = 0,
            x = q_to_f(self.cockpit_x_q),
            y = q_to_f(self.cockpit_y_q),
            visible = false,
            oam_order = 22,
            priority = 2,
        })

        self.hands = {}
        for side = 0, 1 do
            local pname = (side == 0) and "hand_l" or "hand_r"
            local hx = (side == 0) and 1476 or 1836
            local hy = 152
            self.hands[side] = {
                part_name = pname,
                x_q = q_from_px(hx),
                y_q = q_from_px(hy),
                vx_q = 0,
                vy_q = 0,
                accel_y_q = 0,
                rot = 0,
                scale_x_q = 0x100,
                scale_y_q = 0x100,
                timer = 1,
                sub_state = 0,
                state = 0,
                unk19 = 0,
                unk1A = 0,
                grab_count = 0,
                solid_enabled = 1,
                anim_idx = 0,
                box = HAND_BOX_DEFAULT[side][0],
                cur_box = HAND_BOX_DEFAULT[side][0],
                orbit_ang = 0x300,
                punch_dist = 0,
                punch_step = 0,
                punch_prog = 0,
            }
            self:add_part(pname, {
                anim = "boss_final_hand",
                variant = HAND_VARIANTS[side][0],
                x = hx,
                y = hy,
                visible = false,
                oam_order = 20,
                priority = 1,
            })
        end

        self.orbs = {}
        for i = 1, 3 do
            local pname = "orb_" .. i
            self.orbs[i] = {
                part_name = pname,
                x_q = self.body_x_q,
                y_q = self.body_y_q - q_from_px(32),
                vx_q = 0,
                vy_q = 0,
                speed_q = 256,
                stand_timer = 0,
                angle = 0,
                state = 0,
                blink_timer = 0,
            }
            self:add_part(pname, {
                anim = "boss_final_proj",
                variant = 0,
                x = self.origin_x,
                y = 320,
                visible = false,
                oam_order = 20,
                priority = 1,
            })
        end
    end,

    on_update = function(self)
        local plist = get_players()
        local p1, p2 = plist[1], plist[2]
        self.timer = self.timer + 1

        if self.hurt_anim_timer > 0 then
            self.hurt_anim_timer = self.hurt_anim_timer - 1
            apply_hit_flash(self, self.hurt_anim_timer > 0)
        end

        update_platforms(self, plist)

        if self.main_phase == "pre_intro" then
            if self.unkC == 0 then
                fire_boss_event(self, 10)
                fire_boss_event(self, 11)
                self.unk8 = 5
                self.unkC = 10
            elseif self.unkC == 10 then
                self.unk8 = self.unk8 - 1
                if self.unk8 <= 0 then
                    self:set_music("mus.vs.final_boss")
                    self.unkC = 100
                end
            elseif self.unkC == 100 then
                if p2 and (p2.dead or p2.x < (self.origin_x - 136)) and p1 and not p1.dead then
                    p2:set_flag(MOVESTATE_DEAD, false)
                    p2:set_state("shared.ground")
                    p2.x_q = p1.x_q
                    p2.y_q = p1.y_q
                end
                local k1, k2 = 0, 0
                if p1 then
                    if q_to_px(p1.x_q) >= 1677 then
                        p1.x_q = q_from_px(1677)
                        p1.ground_speed_q = 0
                        p1.speed_x_q = 0
                    else
                        k1 = bor(k1, DPAD_RIGHT)
                    end
                    local prev1 = p1.keys or 0
                    p1.keys = k1
                    p1.keys_pressed = band(prev1 ~ k1, k1)
                end
                if p2 then
                    if q_to_px(p2.x_q) >= 1637 then
                        p2.x_q = q_from_px(1637)
                        p2.ground_speed_q = 0
                        p2.speed_x_q = 0
                    else
                        k2 = bor(k2, DPAD_RIGHT)
                    end
                    local prev2 = p2.keys or 0
                    p2.keys = k2
                    p2.keys_pressed = band(prev2 ~ k2, k2)
                end
                local ok1 = (not p1) or (q_to_px(p1.x_q) > 0x68C and (q_to_px(p1.y_q) > 0xB2 or not p1.in_air))
                local ok2 = (not p2) or (q_to_px(p2.x_q) > 0x664 and (q_to_px(p2.y_q) > 0xB2 or not p2.in_air))
                if ok1 and ok2 then
                    self.unk8 = 30
                    self.unkC = 110
                end
            elseif self.unkC == 110 then
                self.unk8 = self.unk8 - 1
                if self.unk8 <= 0 then
                    self.unkC = 200
                end
            elseif self.unkC == 200 then
                if sa3 and sa3.camera then sa3.camera.min_y = 16 end
                self.body_x_q = q_from_px(1656)
                self.body_y_q = q_from_px(352)
                if self.init_bg0_hyper_eggrobo then
                    self:init_bg0_hyper_eggrobo()
                end
                capture_bg0_palettes(self)
                local eg = self:get_part("eggman")
                local gl = self:get_part("core_glass")
                local hl = self:get_part("hand_l")
                local hr = self:get_part("hand_r")
                if eg then eg:set_visible(true) end
                if gl then gl:set_visible(true) end
                if hl then hl:set_visible(true) end
                if hr then hr:set_visible(true) end
                self.main_phase = "intro_rise"
                self.unk10 = 0
                self.unk12 = 0
                self.unk8 = 1
                self.unkC = 0
            end
            self:check_player_hits()
            return
        end

        if self.main_phase == "intro_rise" then
            if self.unkC == 0 then
                self.unk8 = 60
                self.unkC = 1
            elseif self.unkC == 1 then
                self.unk8 = self.unk8 - 1
                if self.unk8 <= 0 then
                    self:play_sound("se.final_boss.attack_1")
                    self.unk8 = 120
                    self.unkC = 10
                    self.bg0_active = true
                    self:screen_shake(0x800, 4, 240)
                    fire_boss_event(self, 210)
                end
            elseif self.unkC == 10 then
                self.unk8 = self.unk8 - 1
                if self.unk8 <= 0 then
                    self.unkC = 12
                end
            elseif self.unkC == 12 then
                if q_to_px(self.body_y_q) < 0xB8 then
                    fire_boss_event(self, 220)
                    self.unkC = 11
                end
                self.body_y_q = self.body_y_q - 0x80
                if self.body_y_q <= 0x9800 then
                    self.unk8 = 60
                    self.unkC = 20
                end
            elseif self.unkC == 11 then
                self.body_y_q = self.body_y_q - 0x80
                if self.body_y_q <= 0x9800 then
                    self.unk8 = 60
                    self.unkC = 20
                end
            elseif self.unkC == 20 then
                self.unk8 = self.unk8 - 1
                if self.unk8 <= 0 then
                    self.unkC = 21
                end
            elseif self.unkC == 21 then
                self.hands[0].x_q = self.hands[0].x_q + q_from_px(1)
                self.hands[1].x_q = self.hands[1].x_q - q_from_px(1)
                if self.hands[0].x_q > 0x613FF then
                    self.unk8 = 30
                    self.unkC = 30
                    self:stop_sound("se.final_boss.attack_1")
                    set_eggman_anim(self, 1)
                end
            elseif self.unkC == 30 then
                self.unk8 = self.unk8 - 1
                if self.unk8 <= 0 then
                    self.unk8 = 36
                    self.unkC = 31
                    set_eggman_anim(self, 0)
                    set_hand_anim(self, 0, 4)
                    set_hand_anim(self, 1, 4)
                end
            elseif self.unkC == 31 then
                self.unk8 = self.unk8 - 1
                if self.unk8 <= 0 then
                    self.unk8 = 36
                    self.unkC = 32
                    set_hand_anim(self, 0, 5)
                    set_hand_anim(self, 1, 5)
                end
            elseif self.unkC == 32 then
                self.unk8 = self.unk8 - 1
                if self.unk8 <= 0 then
                    fire_boss_event(self, 250)
                    fire_boss_event(self, 20)
                    self.unk8 = 30
                    self.unkC = 100
                end
            elseif self.unkC == 100 then
                self.unk8 = self.unk8 - 1
                if self.unk8 <= 0 then
                    self.unkC = 200
                end
            elseif self.unkC == 200 then
                self.unk8 = 1
                self.unkC = 0
                self.unk1 = 0
                self.main_phase = "combat"
            end

            update_body_and_cockpit(self)
            update_hands(self, plist)
            self:check_player_hits()
            return
        end

        -- main_phase == "combat" (Task_358_807BC04)
        if self.unk1 == 0 then
            combat_choose_attack(self)
        elseif self.unk1 == 1 then
            combat_attack_orbs(self, plist)
        elseif self.unk1 == 2 then
            combat_attack_plat_slam(self)
        elseif self.unk1 == 3 then
            combat_attack_clap(self)
        elseif self.unk1 == 4 then
            combat_attack_zoom_punch(self, plist)
        elseif self.unk1 == 5 then
            combat_wait_return(self)
        end

        if update_damage_and_defeat(self, plist) then
            return
        end
        update_body_and_cockpit(self)
        update_hands(self, plist)
        self:check_player_hits()

        -- Pit death below falling platforms (boss_final.c:516-527)
        if p1 and q_to_px(p1.y_q) >= 218 then
            if not p1.dead then
                fire_boss_event(self, 160)
                p1:kill()
            end
        end
    end,

    on_hit = function(self, player, part)
        self.hit_count = (self.hit_count or 0) + 1
        self.unk14 = INVULN_FRAMES
        self.unk16 = 1
        self.hurt_anim_timer = INVULN_FRAMES
        self.flash_qdelay = 0
        self.flash_phase = false
        apply_hit_flash(self, true)
        trigger_body_motion(self, 0)
        set_eggman_anim(self, 2)

        -- Remove cockpit boxes immediately so Pass 2 solid doesn't collide on hit frame
        local gl = self:get_part("core_glass")
        if gl then
            gl:set_box("hurtbox", nil)
            gl:set_box("solid", nil)
        end

        self:play_sound("se.boss_explosion") -- 0xEB (boss_final.c:2936)
        escape.play_hit_voice(self, self.hit_count)

        if self.hp ~= nil and self.hp > 0 and self.hp <= (self.pinch_hp or 4) and (self.phase or 1) < 2 then
            self:set_phase(2)
            self:set_music("mus.vs.final_boss_pinch")
        end
    end,

    on_phase_change = function(self, phase)
        self:play_sound("se.final_boss.phase")
    end,

    on_defeat = function(self)
        -- sub_807F434 + sub_807ED8C case 1 handle 120f flash/shake then 100->200->210->220 defeat!
        self:stop_sound("se.final_boss.attack_1")
        local gl = self:get_part("core_glass")
        if gl then
            gl:set_box("hurtbox", nil)
            gl:set_box("solid", nil)
        end
        for side = 0, 1 do
            local hp = self:get_part(side == 0 and "hand_l" or "hand_r")
            if hp then hp:set_box("solid", nil) end
        end
        for i = 1, 3 do
            local op = self:get_part("orb_" .. i)
            if op then op:set_box("solid", nil) end
        end
    end,

    on_despawn = function(self)
        self:stop_sound("se.final_boss.attack_1")
        self.hurt_anim_timer = 0
        set_bg0_flash_state(self, false)
        if self.set_bg0_scroll then
            self:set_bg0_scroll(0, 0, false)
        end
    end,
}

if sa3 and sa3.bosses and sa3.bosses.add then
    sa3.bosses.add("boss_final", def)
end

return def
