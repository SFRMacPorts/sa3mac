-- Extra Boss: Ultimate Gemerl (Nonaggression) — 1:1 C-to-Lua port
-- Ported from 048cca61:src/game/sa3/bosses/boss_extra.c (BossExtra_TaskWaitStart..sub_878_8087238).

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

local function shl(a, n)
    if I and I.shl then return I.shl(a, n) end
    return a << n
end

local function bor(a, b)
    if I and I.bor then return I.bor(a, b) end
    return a | b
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

local function clamp(v, lo, hi)
    if v < lo then return lo end
    if v > hi then return hi end
    return v
end

local function box_overlap(ax1, ay1, ax2, ay2, bx1, by1, bx2, by2)
    return ax2 >= bx1 and ax1 <= bx2 and ay2 >= by1 and ay1 <= by2
end

-- Constants
local LOOP_X0          = 256
local LOOP_X1          = 1280
local SCROLL_P1        = 4.2
local SCROLL_P2        = 5.6
local ARM_COUNT        = 4
local ARM_NODES        = 6
local INVULN_FRAMES    = 120
local CHARGE_FLASH_LEN = 540 -- 0x21C

local DISPCNT_BG0_ON   = 0x0100
local DISPCNT_WIN0_ON  = 0x2000
local DISPCNT_WIN1_ON  = 0x4000

-- kBossExtraAttackPattern[0..4]: attack sequence
local ATTACK_SEQ = { [0] = 1, 2, 1, 3, 4 }

-- kBossExtraSpinSteps[0..3]: star spin angular speeds (Q8.8)
local SPIN_SPEEDS_Q = { [0] = 512, 768, 1024, 1280 }

-- kBossExtraBeamAngles[0..31]: laser shape index by (unkCE >> 5)
local LASER_SHAPES = {
    [0]  = 0,  [1]  = 1,  [2]  = 1,  [3]  = 2,  [4]  = 2,  [5]  = 3,  [6]  = 3,  [7]  = 4,
    [8]  = 4,  [9]  = 5,  [10] = 5,  [11] = 6,  [12] = 6,  [13] = 7,  [14] = 7,  [15] = 8,
    [16] = 8,  [17] = 9,  [18] = 9,  [19] = 10, [20] = 10, [21] = 11, [22] = 11, [23] = 12,
    [24] = 12, [25] = 13, [26] = 13, [27] = 14, [28] = 14, [29] = 15, [30] = 15, [31] = 0,
}

-- kBossExtraMissileDelays[0..9]: missile arm wiggle durations
local MISSILE_WIGGLE_TICKS = { [0] = 30, 30, 60, 60, 60, 60, 120, 120, 120, 180 }

-- kBossExtraArmRestOffsets[0..3]
local REST_CLAW_OFFSETS = {
    [0] = {  18,  19 },
    [1] = { -19,  19 },
    [2] = { -19, -20 },
    [3] = {  18, -20 },
}

-- kBossExtraBeamWindowRows[0..113] (0-indexed)
local T5E84 = {
    [0] = 0, 0, -1, -1, -2, -2, -3, -3, -3, -4, -4, -5, -5, -6, 0, 2, 4, 7, 9, 11, 14, 16, 19, 21, 24, 26,
    28, 31, 33, 36, 38, 40, 43, 45, 48, 50, 53, 55, 57, 60, 62, 65, 67, 70, 72, 74, 77, 79, 82, 84, 87, 89,
    91, 94, 96, 99, 101, 104, 106, 108, 111, 113, 116, 118, 120, 123, 125, 128, 130, 133, 135, 137, 140, 142,
    145, 147, 150, 152, 154, 157, 159, 162, 164, 167, 169, 171, 174, 176, 179, 181, 184, 186, 188, 191, 193,
    196, 198, 200, 203, 205, 208, 210, 213, 215, 217, 220, 222, 225, 227, 230, 232, 234, 237, 239,
}

-- kBossExtraBeamSlopes[0..167] (0-indexed)
local T5FC4 = {
    [0] = 0, -2, -4, -6, -9, -11, -13, 0, 0, 1, 1, 2, 2, 2, 3, 3, 4, 4, 5, 5, 5, 6, 6, 7, 7, 7, 8, 8, 9, 9,
    9, 10, 10, 11, 11, 12, 12, 12, 13, 13, 14, 14, 14, 15, 15, 16, 16, 17, 17, 17, 18, 18, 19, 19, 19, 20, 20,
    21, 21, 21, 22, 22, 23, 23, 24, 24, 24, 25, 25, 26, 26, 26, 27, 27, 28, 28, 28, 29, 29, 30, 30, 31, 31,
    31, 32, 32, 33, 33, 33, 34, 34, 35, 35, 35, 36, 36, 37, 37, 38, 38, 38, 39, 39, 40, 40, 40, 41, 41, 42,
    42, 42, 43, 43, 44, 44, 45, 45, 45, 46, 46, 47, 47, 47, 48, 48, 49, 49, 50, 50, 50, 51, 51, 52, 52, 52,
    53, 53, 54, 54, 54, 55, 55, 56, 56, 57, 57, 57, 58, 58, 59, 59, 59, 60, 60, 61, 61, 61, 62, 62, 63, 63,
    64, 64, 64, 65, 65, 66, 66,
}

-- ROM hitboxes (baserom_sa3.gba)
local CORE_BOX_CLOSED = { -31, -30, 28, 30 }
local CORE_BOX_OPEN   = { -31, -30, 28, 28 }
local CLAW_BOX        = { -11, -11, 11, 11 }
local NODE_BOX        = {  -4,  -4,  4,  4 }
local MISSILE_BOX     = {  -7, -14,  7, 13 }

local CHARGE_PALETTES = {
    "palette_boss_extra_c",
    "palette_boss_extra_c_2",
    "palette_boss_extra_c_3",
    "palette_boss_extra_c_4",
    "palette_boss_extra_c_5",
    "palette_boss_extra_c_6",
    "palette_boss_extra_c_7",
    "palette_boss_extra_c_8",
    "palette_boss_extra_c_9",
    "palette_boss_extra_c_10",
}

local function is_easy_mode()
    return sa3 and sa3.stage and sa3.stage.difficulty ~= nil and sa3.stage.difficulty ~= 0
end

local function is_nonaggression_stage()
    return sa3 and sa3.stage and sa3.stage.zone == 7 and sa3.stage.act == 2
end

local function get_view_size()
    local vw = (sa3 and sa3.camera and sa3.camera.view_width) or 240
    local vh = (sa3 and sa3.camera and sa3.camera.view_height) or 160
    return vw, vh
end

local function get_camera_xy()
    local cx = (sa3 and sa3.camera and sa3.camera.x) or 0
    local cy = (sa3 and sa3.camera and sa3.camera.y) or 0
    local wrap = (sa3 and sa3.camera and sa3.camera.wrap_offset) or 0
    return cx, cy, wrap
end

local function get_players()
    if not (sa3 and sa3.player) then return nil, nil end
    return sa3.player(0), sa3.player(1)
end

-- Extrapolated HBlank laser lookups (048cca61 widescreen parity)
local function get_laser_5E84(idx)
    if idx < 0 then return 0 end
    if idx < 114 then return T5E84[idx] end
    return math.floor(((idx - 14) * 239) / 99)
end

local function get_laser_5FC4(idx)
    if idx < 0 then return 0 end
    if idx < 168 then return T5FC4[idx] end
    return math.floor(((idx - 7) * 66) / 160)
end

local function write_win0_row(rows, row_y, left, right, vw, vh)
    if row_y >= 0 and row_y < vh then
        rows[row_y + 1] = { clamp(left, 0, vw), clamp(right, 0, vw) }
    end
end

local function clear_laser_fx()
    local fx = sa3 and sa3.stage_fx
    if not fx then return end
    if fx.clear_hblank then fx.clear_hblank() end
    if fx.clear_win then fx.clear_win(DISPCNT_WIN0_ON + DISPCNT_WIN1_ON) end
    if fx.clear_blend then fx.clear_blend() end
    if fx.set_dispcnt_bits then fx.set_dispcnt_bits(nil, DISPCNT_WIN0_ON + DISPCNT_BG0_ON) end
    if sa3.stage and sa3.stage.set_bg_layer_opts then
        sa3.stage.set_bg_layer_opts(0, nil)
    end
end

-- Exact GBA BossExtra_FillBeamBand (Plasma Beam WIN0 window)
local function apply_plasma_beam_win(right_x, center_y, half_h)
    local fx = sa3 and sa3.stage_fx
    if not (fx and fx.set_hblank) then return end
    local vw, vh = get_view_size()
    if half_h == 0 then half_h = 1 end
    local top = math.max(0, center_y - half_h)
    local bot = math.min(vh, center_y + half_h)
    if top > vh - 1 or bot <= 0 then
        if fx.clear_hblank then fx.clear_hblank() end
        return
    end
    local rows = {}
    local r = clamp(right_x, 0, vw)
    for y = top, bot - 1 do
        rows[y + 1] = { 0, r }
    end
    fx.set_hblank("win0_h", rows)
end

-- Exact GBA BossExtra_DrawBeamWindow (HBlank Laser polygon scanlines)
local function apply_laser_win(screen_x, screen_y, unkCE)
    local fx = sa3 and sa3.stage_fx
    if not (fx and fx.set_hblank) then return end
    local vw, vh = get_view_size()
    local rows = {}
    if screen_x < 0 or screen_x >= vw or screen_y < 0 or screen_y >= vh then
        fx.set_hblank("win0_h", rows)
        return
    end
    local shape = LASER_SHAPES[math.floor(unkCE / 32) % 32] or 0

    if shape == 0 then
        local top = math.max(0, screen_y - 8)
        local bot = math.min(vh, screen_y + 8)
        local lx = clamp(screen_x, 0, vw)
        for y = top, bot - 1 do rows[y + 1] = { lx, vw } end
    elseif shape == 1 then
        local sx = screen_x + 3
        local f0, f1, off, i = false, false, 0, 0
        for y = screen_y - 7, vh - 1 do
            local right = f0 and vw or (sx + get_laser_5E84(i + 14))
            if right >= vw then f0 = true; right = vw end
            local left
            if f1 then
                left = vw
            else
                local t = sx + get_laser_5E84(i)
                if t >= vw then left = vw; f1 = true else left = t + off end
            end
            write_win0_row(rows, y, left, right, vw, vh)
            if i == 13 then off = -6 end
            i = i + 1
        end
    elseif shape == 2 then
        local a = screen_x + 6
        local b = a
        local f0, cnt = false, 0
        for y = screen_y - 6, vh - 1 do
            write_win0_row(rows, y, b, a, vw, vh)
            if a < vw then a = a + 1 end
            if f0 then
                if b < vw then b = b + 1 end
            else
                b = b - 1
                cnt = cnt + 1
                if cnt > 10 then f0 = true end
            end
        end
    elseif shape == 3 then
        local sx = screen_x + 7
        local f0, f1, off, i = false, false, 0, 0
        for y = screen_y - 3, vh - 1 do
            local right = f0 and vw or (sx + get_laser_5FC4(i + 7))
            if right >= vw then f0 = true; right = vw end
            local left
            if f1 then
                left = vw
            else
                local t = sx + get_laser_5FC4(i)
                if t >= vw then left = vw; f1 = true else left = t + off end
            end
            write_win0_row(rows, y, left, right, vw, vh)
            if i == 6 then off = -14 end
            i = i + 1
        end
    elseif shape == 4 then
        local top = math.max(0, screen_y)
        local lx = clamp(screen_x - 8, 0, vw)
        local rx = clamp(screen_x + 8, 0, vw)
        for y = top, vh - 1 do rows[y + 1] = { lx, rx } end
    elseif shape == 5 then
        local xs = screen_x - 7
        local f0, f1, off, i = false, false, 0, 0
        for y = screen_y - 3, vh - 1 do
            local right
            if f1 then
                right = 0
            else
                local t = off + (xs - get_laser_5FC4(i))
                if t < 0 then right = 0; f1 = true else right = t end
            end
            local left
            if f0 then
                left = 0
            else
                local t = xs - get_laser_5FC4(i + 7)
                if t < 0 then left = 0; f0 = true else left = t end
            end
            write_win0_row(rows, y, left, right, vw, vh)
            if i == 6 then off = 14 end
            i = i + 1
        end
    elseif shape == 6 then
        local b = screen_x - 6
        local a = b
        local f1, cnt = false, 0
        for y = screen_y - 6, vh - 1 do
            write_win0_row(rows, y, b, a, vw, vh)
            if b > 0 then b = b - 1 end
            if f1 then
                if a > 0 then a = a - 1 end
            else
                a = a + 1
                cnt = cnt + 1
                if cnt > 10 then f1 = true end
            end
        end
    elseif shape == 7 then
        local xs = screen_x - 3
        local f0, f1, off, i = false, false, 0, 0
        for y = screen_y - 7, vh - 1 do
            local right
            if f1 then
                right = 0
            else
                local t = off + (xs - get_laser_5E84(i))
                if t < 0 then right = 0; f1 = true else right = t end
            end
            local left
            if f0 then
                left = 0
            else
                local t = xs - get_laser_5E84(i + 14)
                if t < 0 then left = 0; f0 = true else left = t end
            end
            write_win0_row(rows, y, left, right, vw, vh)
            if i == 13 then off = 6 end
            i = i + 1
        end
    elseif shape == 8 then
        local top = math.max(0, screen_y - 8)
        local bot = math.min(vh, screen_y + 8)
        local rx = clamp(screen_x, 0, vw)
        for y = top, bot - 1 do rows[y + 1] = { 0, rx } end
    elseif shape == 9 then
        local xs = screen_x - 3
        local f0, f1, off, i = false, false, 0, 0
        for y = screen_y + 7, 1, -1 do
            local right
            if f1 then
                right = 0
            else
                local t = off + (xs - get_laser_5E84(i))
                if t < 0 then right = 0; f1 = true else right = t end
            end
            local left
            if f0 then
                left = 0
            else
                local t = xs - get_laser_5E84(i + 14)
                if t < 0 then left = 0; f0 = true else left = t end
            end
            if y < vh and y >= 0 then
                rows[y + 1] = rows[y + 1] or { 0, 0 }
                rows[y + 1][2] = clamp(right, 0, vw)
            end
            if (y - 1) >= 0 and (y - 1) < vh then
                rows[y] = rows[y] or { 0, 0 }
                rows[y][1] = clamp(left, 0, vw)
            end
            if i == 13 then off = 6 end
            i = i + 1
        end
    elseif shape == 10 then
        local b = screen_x - 6
        local a = b
        local f1, cnt = false, 0
        for y = screen_y + 6, 1, -1 do
            if y >= 0 and y < vh then
                rows[y + 1] = rows[y + 1] or { 0, 0 }
                rows[y + 1][2] = clamp(a, 0, vw)
            end
            if (y - 1) >= 0 and (y - 1) < vh then
                rows[y] = rows[y] or { 0, 0 }
                rows[y][1] = clamp(b, 0, vw)
            end
            if b > 0 then b = b - 1 end
            if f1 then
                if a > 0 then a = a - 1 end
            else
                a = a + 1
                cnt = cnt + 1
                if cnt > 10 then f1 = true end
            end
        end
    elseif shape == 11 then
        local xs = screen_x - 7
        local f0, f1, off, i = false, false, 0, 0
        for y = screen_y + 3, 1, -1 do
            local right
            if f1 then
                right = 0
            else
                local t = off + (xs - get_laser_5FC4(i))
                if t < 0 then right = 0; f1 = true else right = t end
            end
            local left
            if f0 then
                left = 0
            else
                local t = xs - get_laser_5FC4(i + 7)
                if t < 0 then left = 0; f0 = true else left = t end
            end
            if y >= 0 and y < vh then
                rows[y + 1] = rows[y + 1] or { 0, 0 }
                rows[y + 1][2] = clamp(right, 0, vw)
            end
            if (y - 1) >= 0 and (y - 1) < vh then
                rows[y] = rows[y] or { 0, 0 }
                rows[y][1] = clamp(left, 0, vw)
            end
            if i == 6 then off = 14 end
            i = i + 1
        end
    elseif shape == 12 then
        local lx = clamp(screen_x - 8, 0, vw)
        local rx = clamp(screen_x + 8, 0, vw)
        for y = 0, math.min(vh, screen_y) - 1 do rows[y + 1] = { lx, rx } end
    elseif shape == 13 then
        local sx = screen_x + 7
        local f0, f1, off, i = false, false, 0, 0
        for y = screen_y + 3, 1, -1 do
            local right = f0 and vw or (sx + get_laser_5FC4(i + 7))
            if right >= vw then f0 = true; right = vw end
            local left
            if f1 then
                left = vw
            else
                local t = off + (sx + get_laser_5FC4(i))
                if t >= vw then left = vw; f1 = true else left = t end
            end
            if y >= 0 and y < vh then
                rows[y + 1] = rows[y + 1] or { 0, 0 }
                rows[y + 1][2] = clamp(right, 0, vw)
            end
            if (y - 1) >= 0 and (y - 1) < vh then
                rows[y] = rows[y] or { 0, 0 }
                rows[y][1] = clamp(left, 0, vw)
            end
            if i == 6 then off = -14 end
            i = i + 1
        end
    elseif shape == 14 then
        local b = screen_x + 6
        local a = b
        local f0, cnt = false, 0
        for y = screen_y + 6, 1, -1 do
            if y >= 0 and y < vh then
                rows[y + 1] = rows[y + 1] or { 0, 0 }
                rows[y + 1][2] = clamp(a, 0, vw)
            end
            if (y - 1) >= 0 and (y - 1) < vh then
                rows[y] = rows[y] or { 0, 0 }
                rows[y][1] = clamp(b, 0, vw)
            end
            if a < vw then a = a + 1 end
            if f0 then
                if b < vw then b = b + 1 end
            else
                b = b - 1
                cnt = cnt + 1
                if cnt > 10 then f0 = true end
            end
        end
    elseif shape == 15 then
        local sx = screen_x + 3
        local f0, f1, off, i = false, false, 0, 0
        for y = screen_y + 7, 1, -1 do
            local right = f0 and vw or (sx + get_laser_5E84(i + 14))
            if right >= vw then f0 = true; right = vw end
            local left
            if f1 then
                left = vw
            else
                local t = off + (sx + get_laser_5E84(i))
                if t >= vw then left = vw; f1 = true else left = t end
            end
            if y >= 0 and y < vh then
                rows[y + 1] = rows[y + 1] or { 0, 0 }
                rows[y + 1][2] = clamp(right, 0, vw)
            end
            if (y - 1) >= 0 and (y - 1) < vh then
                rows[y] = rows[y] or { 0, 0 }
                rows[y][1] = clamp(left, 0, vw)
            end
            if i == 13 then off = -6 end
            i = i + 1
        end
    end

    fx.set_hblank("win0_h", rows)
end

-- Palette flashes (BossPalAnim_Create: 120f hit flash / 540f electric flash)
local function set_all_boss_colors(self, pal_name)
    local core = self:get_part("core")
    if core then core:set_colors(pal_name) end
    for i = 0, 3 do
        local claw = self:get_part("claw_" .. i)
        if claw then claw:set_colors(pal_name) end
        for j = 0, 5 do
            local node = self:get_part("arm_" .. i .. "_" .. j)
            if node then node:set_colors(pal_name) end
        end
    end
end

local function update_palette_flashes(self, step_timers)
    local pal, key = nil, "off"
    if (self.hit_flash_timer or 0) > 0 then
        if step_timers then
            self.hit_flash_timer = self.hit_flash_timer - 1
            if (self.flash_qdelay or 0) > 0 then
                self.flash_qdelay = self.flash_qdelay - 160
            else
                self.flash_qdelay = (self.flash_qdelay or 0) + 512 - 160
                self.flash_phase = not self.flash_phase
            end
        end
        if self.hit_flash_timer > 0 then
            pal = self.flash_phase and "palette_boss_extra_a" or "palette_boss_extra_a_2"
            key = self.flash_phase and "hit_a" or "hit_b"
        end
    end

    if (self.charge_flash_timer or 0) > 0 then
        if step_timers then
            self.charge_flash_timer = self.charge_flash_timer - 1
            self.charge_flash_idx = (self.charge_flash_idx or 0) + 1
        end
        if pal == nil and self.charge_flash_timer > 0 then
            local frame = (math.floor((self.charge_flash_idx or 0) / 3) % #CHARGE_PALETTES) + 1
            pal = CHARGE_PALETTES[frame]
            key = "chg_" .. frame
        end
    end

    if self.flash_applied ~= key then
        self.flash_applied = key
        set_all_boss_colors(self, pal)
    end
end

local function set_claw_anims(self, hand_type)
    local variant = (hand_type == 0) and 1 or 0
    for i = 0, 3 do
        local cp = self:get_part("claw_" .. i)
        if cp then cp:set_anim("boss_extra_claw", variant) end
    end
end

local function spawn_explosion(self, wx, wy, spd_q, ang, life)
    local vx_q = math.floor((cos_q14(ang) * spd_q) / 0x4000)
    local vy_q = math.floor((sin_q14(ang) * spd_q) / 0x4000)
    local x_q = q_from_px(wx)
    local y_q = q_from_px(wy)
    local spr = nil
    if sa3 and sa3.sprites and sa3.sprites.spawn then
        spr = sa3.sprites.spawn({
            anim = "explosion_1273",
            variant = 0,
            world_space = true,
            x = q_to_f(x_q),
            y = q_to_f(y_q),
            priority = 1,
            oam_order = 8,
        })
    end
    self.explosions = self.explosions or {}
    self.explosions[#self.explosions + 1] = {
        spr = spr,
        x_q = x_q,
        y_q = y_q,
        vx_q = vx_q,
        vy_q = vy_q,
        life = life or 30,
    }
end

local function update_explosions(self)
    local list = self.explosions
    if not list or #list == 0 then return end
    local _, _, wrap = get_camera_xy()
    local wrap_q = q_from_px(wrap)
    local i = 1
    while i <= #list do
        local e = list[i]
        e.life = e.life - 1
        if e.life <= 0 then
            if e.spr and e.spr.destroy then e.spr:destroy() end
            table.remove(list, i)
        else
            e.x_q = e.x_q + wrap_q + e.vx_q
            e.y_q = e.y_q + e.vy_q
            if e.spr then
                e.spr.x = q_to_f(e.x_q)
                e.spr.y = q_to_f(e.y_q)
            end
            i = i + 1
        end
    end
end

local function clear_explosions(self)
    local list = self.explosions
    if not list then return end
    for i = 1, #list do
        local e = list[i]
        if e.spr and e.spr.destroy then e.spr:destroy() end
    end
    self.explosions = {}
end

-- Exact GBA BossExtra_LayoutArms(boss, param1) tentacle + claw kinematics (0-indexed [0..3], [0..5])
local function pose_arms(self, mode)
    local bx, by = self.qUnk9C, self.qUnkA0
    if mode == 0 then
        for i = 0, 3 do
            local ang = i * 0x100 + 0x80
            local off = REST_CLAW_OFFSETS[i]
            self.claws[i].x_q = bx + q_from_px(off[1])
            self.claws[i].y_q = by + q_from_px(off[2])
            self.claws[i].ang = ang
            for j = 0, 5 do
                self.nodes[i][j].x_q = bx
                self.nodes[i][j].y_q = by
            end
        end
    elseif mode == 1 or mode == 2 then
        local c = self.unkE3
        local ang0 = c * 0x100 + 0x80
        local sx = bx + math.floor((cos_q14(ang0) * 0x1C) / 0x40)
        local sy = by + math.floor((sin_q14(ang0) * 0x1C) / 0x40)
        local step = math.floor(self.unkD0[1] / 6)
        local dx_q = math.floor((cos_q14(self.unkCC) * step) / 0x4000)
        local dy_q = math.floor((sin_q14(self.unkCC) * step) / 0x4000)
        for j = 5, 0, -1 do
            self.nodes[c][j].x_q = sx
            self.nodes[c][j].y_q = sy
            sx = sx + dx_q
            sy = sy + dy_q
        end
        self.claws[c].ang = (mode == 1) and self.unkCC or self.unkCE
        self.claws[c].x_q = sx
        self.claws[c].y_q = sy
    elseif mode == 3 then
        for i = 1, 2 do
            local ang0 = i * 0x100 + 0x80
            local ox = math.floor((cos_q14(ang0) * 0x1C) / 0x40)
            local oy = math.floor((sin_q14(ang0) * 0x1C) / 0x40)
            local step_idx = 0
            local rx, ry
            if i == 2 then
                if self.unkE2 == 0 then
                    rx = -q_from_px(self.unkBC[0] * 2)
                    ry = -q_from_px(math.min(self.unkBC[0] * 2, 24))
                    self.claws[i].ang = (self.unkBC[0] <= 12) and 0x280 or 0x200
                else
                    rx = -q_from_px(self.unkC4[2] * 2)
                    ry = -q_from_px(math.min(self.unkC4[2] * 2, 24))
                    self.claws[i].ang = 0x100
                end
                self.claws[i].x_q = bx + ox + rx
                self.claws[i].y_q = by + oy + ry
                step_idx = step_idx + 1
                for j = 0, 5 do
                    local v = self.unkBC[step_idx]
                    if v ~= 0 then
                        self.nodes[i][j].x_q = (bx + ox) - q_from_px(v * 2)
                        self.nodes[i][j].y_q = (by + oy) - q_from_px(math.min(v * 2, 24))
                    else
                        self.nodes[i][j].x_q = bx
                        self.nodes[i][j].y_q = by
                    end
                    step_idx = step_idx + 1
                end
            else
                if self.unkE2 == 0 then
                    rx = -q_from_px(self.unkBC[0] * 2)
                    ry =  q_from_px(math.min(self.unkBC[0] * 2, 24))
                    self.claws[i].ang = (self.unkBC[0] <= 12) and 0x180 or 0x200
                else
                    rx = -q_from_px(self.unkC4[1] * 2)
                    ry =  q_from_px(math.min(self.unkC4[1] * 2, 24))
                    self.claws[i].ang = 0x300
                end
                self.claws[i].x_q = bx + ox + rx
                self.claws[i].y_q = by + oy + ry
                step_idx = step_idx + 1
                for j = 0, 5 do
                    local v = self.unkBC[step_idx]
                    if v ~= 0 then
                        self.nodes[i][j].x_q = (bx + ox) - q_from_px(v * 2)
                        self.nodes[i][j].y_q = (by + oy) + q_from_px(math.min(v * 2, 24))
                    else
                        self.nodes[i][j].x_q = bx
                        self.nodes[i][j].y_q = by
                    end
                    step_idx = step_idx + 1
                end
            end
        end
    elseif mode == 4 then
        if self.unkD0[1] ~= 0 then
            local a3 = 3 * 0x100 + 0x80
            local sx = bx + math.floor((cos_q14(a3) * 0x1C) / 0x40)
            local sy = by + math.floor((sin_q14(a3) * 0x1C) / 0x40)
            local step = math.floor(self.unkD0[1] / 6)
            local a = 0x2C0
            local bend = q_to_px(self.unkE4[0])
            for j = 6, 1, -1 do
                self.nodes[3][j - 1].x_q = sx
                self.nodes[3][j - 1].y_q = sy
                sx = sx + math.floor((cos_q14(a) * step) / 0x4000)
                sy = sy + math.floor((sin_q14(a) * step) / 0x4000)
                if j == 1 then
                    a = band(a - math.floor(bend / 4), 0x3FF)
                elseif j == 2 or j == 3 then
                    a = band(a + math.floor(bend / 4), 0x3FF)
                else
                    a = band(a - bend, 0x3FF)
                end
            end
            self.claws[3].ang = a
            self.claws[3].x_q = sx
            self.claws[3].y_q = sy
        end
        if self.unkD0[2] ~= 0 then
            local a0 = 0x80
            local sx = bx + math.floor((cos_q14(a0) * 0x1C) / 0x40)
            local sy = by + math.floor((sin_q14(a0) * 0x1C) / 0x40)
            local step = math.floor(self.unkD0[2] / 6)
            local a = 0x140
            local bend = q_to_px(self.unkE4[1])
            for j = 6, 1, -1 do
                self.nodes[0][j - 1].x_q = sx
                self.nodes[0][j - 1].y_q = sy
                sx = sx + math.floor((cos_q14(a) * step) / 0x4000)
                sy = sy + math.floor((sin_q14(a) * step) / 0x4000)
                if j == 1 then
                    a = band(a + math.floor(bend / 4), 0x3FF)
                elseif j == 2 or j == 3 then
                    a = band(a - math.floor(bend / 4), 0x3FF)
                else
                    a = band(a + bend, 0x3FF)
                end
            end
            self.claws[0].ang = a
            self.claws[0].x_q = sx
            self.claws[0].y_q = sy
        end
    elseif mode == 5 then
        local base_a = band(self.rotation + 0x80, 0x3FF)
        for i = 0, 3 do
            local sx = bx + math.floor((cos_q14(base_a) * 0x1C) / 0x40)
            local sy = by + math.floor((sin_q14(base_a) * 0x1C) / 0x40)
            local cur_a = base_a
            for j = 6, 1, -1 do
                local v = self.unkBC[j]
                if v ~= 0 then
                    sx = sx + math.floor((cos_q14(cur_a) * v) / 0x40)
                    sy = sy + math.floor((sin_q14(cur_a) * v) / 0x40)
                end
                self.nodes[i][j - 1].x_q = sx
                self.nodes[i][j - 1].y_q = sy
                cur_a = band(cur_a + 0x20, 0x3FF)
            end
            local v0 = self.unkBC[0]
            local rx = (v0 ~= 0) and math.floor((cos_q14(cur_a) * v0) / 0x40) or 0
            local ry = (v0 ~= 0) and math.floor((sin_q14(cur_a) * v0) / 0x40) or 0
            if self.unkBB == 0 and v0 == 0 then
                self.claws[i].ang = base_a
            else
                self.claws[i].ang = cur_a
            end
            self.claws[i].x_q = sx + rx
            self.claws[i].y_q = sy + ry
            base_a = band(base_a + 0x100, 0x3FF)
        end
    end
    self.unkC = mode
end

-- Sync body, claws, arm nodes, sparks, and weakspot positions
local function sync_visuals(self)
    local cam_x, cam_y = get_camera_xy()
    local bsx = q_to_f(self.qUnk9C) - cam_x
    local bsy = q_to_f(self.qUnkA0) - cam_y
    self:set_screen_pos(bsx, bsy)

    -- Weakspot 32px in front of Gemerl center (BossExtra_CheckWeakPointHit); placed as dynamic hurtbox on visible "core"
    local w_ang = band(self.rotation + 0x200, 0x3FF)
    local wx_off_q = math.floor(cos_q14(w_ang) / 2)
    local wy_off_q = math.floor(sin_q14(w_ang) / 2)
    local wx_off_px = q_to_px(wx_off_q)
    local wy_off_px = q_to_px(wy_off_q)
    self.weak_x_q = self.qUnk9C + wx_off_q
    self.weak_y_q = self.qUnkA0 + wy_off_q

    local core = self:get_part("core")
    if core then
        core:set_visible(self.unk108 ~= 0)
        core:set_rotation((self.rotation * 360.0) / 1024.0)
        core:set_box("hurtbox", nil)
    end

    for i = 0, 3 do
        local c = self.claws[i]
        local cp = self:get_part("claw_" .. i)
        if cp then
            local vis = ((self.hp or 0) > 0) or (c.alive ~= 0)
            cp:set_visible(vis)
            cp:set_offset(q_to_f(c.x_q - self.qUnk9C), q_to_f(c.y_q - self.qUnkA0))
            cp:set_rotation((band(c.ang - 0x280, 0x3FF) * 360.0) / 1024.0)
        end
        for j = 0, 5 do
            local n = self.nodes[i][j]
            local np = self:get_part("arm_" .. i .. "_" .. j)
            if np then
                local vis = ((self.hp or 0) > 0) or (n.alive ~= 0)
                np:set_visible(vis)
                np:set_offset(q_to_f(n.x_q - self.qUnk9C), q_to_f(n.y_q - self.qUnkA0))
            end
        end
    end

    local st = self:get_part("spark_top")
    local sb = self:get_part("spark_bot")
    local show_sparks = ((self.hp or 0) > 0 and self.unkF ~= 0)
    if st then
        st:set_visible(show_sparks)
        if show_sparks then
            st:set_offset(q_to_f(self.claws[3].x_q - self.qUnk9C) - 16, q_to_f(self.claws[3].y_q - self.qUnkA0) + 4)
        end
    end
    if sb then
        sb:set_visible(show_sparks)
        if show_sparks then
            sb:set_offset(q_to_f(self.claws[0].x_q - self.qUnk9C) - 16, q_to_f(self.claws[0].y_q - self.qUnkA0) - 4)
        end
    end
end

-- Exact GBA BossExtra_UpdateBodyMotion movement & anchor tracking
local function update_boss_movement(self, p1, p2)
    local vw = get_view_size()
    local cam_x, _, wrap = get_camera_xy()
    local var_r1 = 0
    if p1 then
        local px = q_to_px(p1.x_q) + wrap * 2 - cam_x
        local d = px - (vw - 60)
        if d > 0 then var_r1 = -d end
    end
    if self.unk1[0] == 7 then var_r1 = 0 end
    if wrap ~= 0 or self.unk17 ~= 0 then
        if self.unk17 ~= 0 then self.unk17 = self.unk17 - 1 end
        if wrap ~= 0 then self.unk17 = 1 end
        var_r1 = self.unk18
    end
    local rest_b0 = math.min(120, math.floor(vw / 2))
    self.unk18 = var_r1
    self.qUnkF4 = q_from_px(cam_x + var_r1 + (vw - rest_b0))
    self.unkEE = 0

    if self.unkED == 1 then
        self.qUnkB0 = self.qUnkB0 - q_from_px(2)
        if self.qUnkB0 <= 0 then self.qUnkB0 = 0; self.unkEE = 1 end
    elseif self.unkED == 2 then
        local max_b0 = q_from_px(rest_b0)
        self.qUnkB0 = self.qUnkB0 + q_from_px(2)
        if self.qUnkB0 >= max_b0 then self.qUnkB0 = max_b0; self.unkEE = 1 end
    elseif self.unkED == 3 then
        self.qUnkB0 = math.floor((cos_q14(self.unkE0) * self.unkFC) / 0x40)
        self.qUnkB4 = math.floor((sin_q14(self.unkE0) * self.unkFC) / 0x40)
    elseif self.unkED == 4 then
        if self.qUnkB4 < 0 then
            self.qUnkB4 = self.qUnkB4 + q_from_px(0.5)
            if self.qUnkB4 >= 0 then self.qUnkB4 = 0; self.unkEE = 1 end
        else
            self.qUnkB4 = self.qUnkB4 - q_from_px(0.5)
            if self.qUnkB4 <= 0 then self.qUnkB4 = 0; self.unkEE = 1 end
        end
    elseif self.unkED == 5 then
        self.qUnkB4 = self.qUnkB4 - 0x80
        if self.qUnkB4 <= -q_from_px(96) then self.qUnkB4 = -q_from_px(96); self.unkEE = 1 end
    elseif self.unkED == 6 then
        self.qUnkB4 = self.qUnkB4 + q_from_px(0.5)
        if self.qUnkB4 >= q_from_px(96) then self.qUnkB4 = q_from_px(96); self.unkEE = 1 end
    elseif self.unkED == 8 then
        self.unkA8 = self.unkA8 + 4
        self.qUnkB0 = self.qUnkB0 + self.unkA4
        self.qUnkB4 = self.qUnkB4 + self.unkA8
    end

    self.qUnk9C = self.qUnkF4 + self.qUnkB0
    self.qUnkA0 = self.qUnkF8 + self.qUnkB4
    pose_arms(self, 0)
end

-- Exact GBA BossExtra_UpdateBodyAnim shell animation transitions
local function update_shell_anim(self)
    local core = self:get_part("core")
    if self.unkEF == 50 then
        self.unkF0 = 6
        if core then core:set_anim("boss_extra_body", 1) end
        self.unkEF = 51
    elseif self.unkEF == 51 then
        self.unkF0 = self.unkF0 - 1
        if self.unkF0 <= 0 then
            if core then core:set_anim("boss_extra_body", 2) end
            self.unkEF = 52
        end
    elseif self.unkEF == 100 then
        self.unkF0 = 6
        if core then core:set_anim("boss_extra_body", 1) end
        self.unkEF = 101
    elseif self.unkEF == 101 then
        self.unkF0 = self.unkF0 - 1
        if self.unkF0 <= 0 then
            if core then core:set_anim("boss_extra_body", 0) end
            self.unkEF = 102
        end
    elseif self.unkEF == 102 then
        self.unkEF = 0
    elseif self.unkEF == 150 then
        self.unk108 = 2
        if core then
            core:set_anim("gemerl_defeated", 0)
            core:set_oam_order(19)
            core:set_rotation(0)
        end
        self.unkEF = 151
    end
end

-- ---- Missiles (ExtraBoss_CreateMissile / BossExtraMissile_TaskFly) ----

local function create_missile(self, claw_idx)
    if self.unk4 == 0 then return end
    local m = self.missiles[claw_idx]
    local vy_q = (band(rand32(), 1) ~= 0) and 0x200 or 0x100
    if claw_idx == 2 then
        m.target_y_q = self.claws[1].y_q
        m.vy_q = vy_q
    else
        m.target_y_q = self.claws[2].y_q
        m.vy_q = -vy_q
    end
    self.unk1[claw_idx] = 1
    m.x_q = self.claws[claw_idx].x_q
    m.y_q = self.claws[claw_idx].y_q
    m.timer = 1
    m.state = 0
    m.active = true
    self:play_sound("se.minecart_destroyed")
    local mp = self:get_part(m.part_name)
    if mp then
        mp:set_anim("boss_extra_missile", 0)
        mp:set_flip(false, claw_idx == 2)
        mp:set_visible(true)
    end
end

-- ---- Extra Boss Collision & Damage (PlayerExtraBoss_TakeHit, BossExtra_CheckPlayerCollisions..80867FC) ----

local function apply_extra_hurt(p, kind)
    if not p or (p.invulnerable_frames or 0) > 0 then return end
    p.unk48 = 1
    local is_sonic = (p.char_id == 0)
    local is_para = (band(p.move2_u8_1 or 0, 8) ~= 0)
    if kind == 1 then
        if is_para then
            if is_sonic then p.unk148_a_unk8 = 0 else p.unk148_a_unk0 = 0 end
            return
        end
        p.invulnerable_frames = INVULN_FRAMES
        p:set_state(is_sonic and "super_sonic_hurt" or "eggman_hurt")
    else
        p:set_state(is_sonic and "super_sonic_paralysed" or "eggman_paralysed")
    end
end

local function update_missiles_and_hits(self, p1, p2)
    local cam_x, cam_y, wrap = get_camera_xy()
    for claw_idx = 1, 2 do
        local m = self.missiles[claw_idx]
        if m.active then
            local mp = self:get_part(m.part_name)
            local destroy = false
            if (self.hp or 0) == 0 and m.state == 0 then
                m.state = 100
            end
            if m.state == 0 then
                m.y_q = m.y_q + m.vy_q
                if claw_idx == 2 then
                    if m.y_q >= m.target_y_q then m.state = 100 end
                else
                    if m.y_q <= m.target_y_q then m.state = 100 end
                end
            elseif m.state == 100 then
                if mp then mp:set_anim("boss_extra_missile_explosion", 0) end
                self:play_sound("se.capsule_destroy")
                m.timer = 21
                m.state = 110
            elseif m.state == 110 then
                m.timer = m.timer - 1
                if m.timer <= 0 then destroy = true end
            end

            m.x_q = m.x_q + q_from_px(wrap) + 0x400
            local mx, my = q_to_px(m.x_q), q_to_px(m.y_q)
            local mx1, my1, mx2, my2 = mx + MISSILE_BOX[1], my + MISSILE_BOX[2], mx + MISSILE_BOX[3], my + MISSILE_BOX[4]

            if p1 and not p1.dead and m.state == 0 then
                local hx1, hy1, hx2, hy2 = p1:box("hurtbox")
                if hx1 and box_overlap(mx1, my1, mx2, my2, hx1 + wrap, hy1, hx2 + wrap, hy2) then
                    apply_extra_hurt(p1, 1)
                else
                    local ax1, ay1, ax2, ay2 = p1:box("attack")
                    if ax1 and box_overlap(mx1, my1, mx2, my2, ax1 + wrap, ay1, ax2 + wrap, ay2) then
                        m.state = 100
                        p1:set_state("super_sonic_dash_rebound")
                    end
                end
            end
            local game_mode = (sa3 and sa3.stage and sa3.stage.game_mode) or 0
            if p2 and not p2.dead and m.state == 0 then
                if (p2.unk148_b_unk8 or 0) ~= 0 then
                    local ax1, ay1, ax2, ay2 = p2:box("attack")
                    if ax1 and box_overlap(mx1, my1, mx2, my2, ax1 + wrap, ay1, ax2 + wrap, ay2) then
                        m.state = 100
                        p2:set_state("eggman_attack_rebound")
                    end
                elseif game_mode == 5 then
                    local hx1, hy1, hx2, hy2 = p2:box("hurtbox")
                    if hx1 and box_overlap(mx1, my1, mx2, my2, hx1 + wrap, hy1, hx2 + wrap, hy2) then
                        apply_extra_hurt(p2, 1)
                    end
                end
            end

            if destroy then
                m.active = false
                self.unk1[claw_idx] = 0
                if mp then mp:set_visible(false) end
            elseif mp then
                mp:set_offset(q_to_f(m.x_q - self.qUnk9C), q_to_f(m.y_q - self.qUnkA0))
                mp:set_visible(true)
            end
        end
    end
end

local function player_hits_hazard(self, p, cam_x, cam_y, wrap, include_laser)
    if not p or p.dead then return 0 end
    local hx1, hy1, hx2, hy2 = p:box("hurtbox")
    local ax1, ay1, ax2, ay2 = p:box("attack")

    -- 1. Laser or Plasma Beam (BossExtra_CheckBeamHit)
    if include_laser then
        if band(self.unk34, 1) ~= 0 and hx1 then
            local c = self.claws[self.unkE3]
            local dx = (q_to_px(p.x_q) + wrap + 4) - q_to_px(c.x_q)
            local dy = q_to_px(p.y_q) - q_to_px(c.y_q)
            local ang = atan2_1024(dy, dx)
            local target_ang = (LASER_SHAPES[math.floor(self.unkCE / 32) % 32] or 0) * 64
            local tol = 32 - math.floor(isqrt_u64(dx * dx + dy * dy) / 12)
            local diff = target_ang - ang
            if (diff >= 0 and diff <= tol) or (diff < 0 and (ang - target_ang) <= tol) then
                return 2
            end
        elseif band(self.unk34, 2) ~= 0 and hx1 then
            local sx1, sy1, sx2, sy2 = hx1 + wrap - cam_x, hy1 - cam_y, hx2 + wrap - cam_x, hy2 - cam_y
            local b = self.beam_box
            if box_overlap(b.cx - b.hw, b.cy - b.hh, b.cx + b.hw, b.cy + b.hh, sx1, sy1, sx2, sy2) then
                return 1
            end
        end
    end

    -- 2. Body core (BossExtra_CheckBodyHit)
    local bx, by = q_to_px(self.qUnk9C), q_to_px(self.qUnkA0)
    local cb = (self.unk12 == 10) and CORE_BOX_OPEN or CORE_BOX_CLOSED
    if hx1 and box_overlap(bx + cb[1], by + cb[2], bx + cb[3], by + cb[4], hx1 + wrap, hy1, hx2 + wrap, hy2) then
        return 1
    elseif not hx1 and ax1 and box_overlap(bx + cb[1], by + cb[2], bx + cb[3], by + cb[4], ax1 + wrap, ay1, ax2 + wrap, ay2) then
        return 1
    end

    -- 3. 4 Claws (BossExtra_CheckClawHit)
    if hx1 then
        for i = 0, 3 do
            local cx = q_to_px(self.claws[i].x_q)
            local cy = q_to_px(self.claws[i].y_q)
            if box_overlap(cx + CLAW_BOX[1], cy + CLAW_BOX[2], cx + CLAW_BOX[3], cy + CLAW_BOX[4], hx1 + wrap, hy1, hx2 + wrap, hy2) then
                return 1
            end
        end
    end

    -- 4. 24 Arm nodes (BossExtra_CheckArmNodeHit)
    if hx1 then
        for i = 0, 3 do
            for j = 0, 5 do
                local nx = q_to_px(self.nodes[i][j].x_q)
                local ny = q_to_px(self.nodes[i][j].y_q)
                if box_overlap(nx + NODE_BOX[1], ny + NODE_BOX[2], nx + NODE_BOX[3], ny + NODE_BOX[4], hx1 + wrap, hy1, hx2 + wrap, hy2) then
                    return 1
                end
            end
        end
    end

    return 0
end

local function check_eggman_weakspot(self, p2, wrap)
    if not p2 or p2.dead or (p2.unk148_b_unk8 or 0) == 0 then return false end
    local wx, wy = q_to_px(self.weak_x_q), q_to_px(self.weak_y_q)
    local ax1, ay1, ax2, ay2 = p2:box("attack")
    if ax1 and box_overlap(wx - 8, wy - 8, wx + 8, wy + 8, ax1 + wrap, ay1, ax2 + wrap, ay2) then
        p2:set_state("eggman_attack_rebound")
        return true
    end
    return false
end

local function check_sonic_weakspot(self, p1, wrap)
    if not p1 or p1.dead then return false end
    local wx, wy = q_to_px(self.weak_x_q), q_to_px(self.weak_y_q)
    local ax1, ay1, ax2, ay2 = p1:box("attack")
    if ax1 and box_overlap(wx - 8, wy - 8, wx + 8, wy + 8, ax1 + wrap, ay1, ax2 + wrap, ay2) then
        p1:set_state("super_sonic_dash_rebound")
        return true
    end
    return false
end

local function check_all_player_collisions(self, p1, p2)
    if (self.hp or 0) == 0 then return end
    local cam_x, cam_y, wrap = get_camera_xy()
    local game_mode = (sa3 and sa3.stage and sa3.stage.game_mode) or 0
    if p1 and not p1.dead and not (p2 and p2.dead) then
        if band(p1.move2_u8_1 or 0, 2) == 0 then
            local hit_type = player_hits_hazard(self, p1, cam_x, cam_y, wrap, true)
            if hit_type ~= 0 then
                apply_extra_hurt(p1, hit_type)
            end
        end
        if p2 then
            if (p2.unk148_b_unk8 or 0) ~= 0 then
                local hit_type = player_hits_hazard(self, p2, cam_x, cam_y, wrap, false)
                if hit_type ~= 0 then
                    p2:set_state("eggman_attack_rebound")
                end
            elseif game_mode == 5 and band(p2.move2_u8_1 or 0, 2) == 0 then
                local hit_type = player_hits_hazard(self, p2, cam_x, cam_y, wrap, true)
                if hit_type ~= 0 then
                    apply_extra_hurt(p2, hit_type)
                end
            end
        end
    end
end

-- ---- Attack State Machines (kBossExtraActionHandlers[0..7]) ----

local function trigger_boss_phase_hit(self, hit_type)
    if hit_type == 0 then
        local p1 = get_players()
        self.unk10 = (p1 and (p1.unk148_a_unk2 or 0) > 0) and p1.unk148_a_unk2 or 240
        self.unkEF = 50
        self.unk12 = 10
        self:play_sound("se.extra_boss_open")
    else
        self:damage(1, get_players(), "core")
    end
end

local function state_choose_attack(self)
    self.unk1[0] = ATTACK_SEQ[self.unkA]
    self.unkA = (self.unkA + 1) % 5
    self.unk4 = 1
    self.unk8 = 0
end

-- State 1: BossExtra_ActionArmBeam (Arm lunge + HBlank polygon laser)
local function aim_laser_arm(self, p1, mode)
    if not p1 then return end
    local _, _, wrap = get_camera_xy()
    if mode == 0 then
        local px_q = p1.x_q + q_from_px(wrap)
        local py_q = p1.y_q
        local arm_idx = (py_q <= self.qUnkA0) and 2 or 1
        local tx = q_to_px(px_q)
        local c_x = q_to_px(self.claws[arm_idx].x_q)
        local vw = get_view_size()
        local reach = math.max(168, vw - 72)
        local min_x = q_to_px(self.qUnk9C) - reach
        if tx <= min_x then tx = min_x elseif tx >= c_x then tx = c_x end
        local by = q_to_px(self.qUnkA0)
        local ty = clamp(q_to_px(py_q), by - 32, by + 32)
        local dx = tx - c_x
        local dy = ty - q_to_px(self.claws[arm_idx].y_q)
        self.unkCC = atan2_1024(dy, dx)
        local dqx = q_from_px(tx) - self.claws[arm_idx].x_q
        local dqy = q_from_px(ty) - self.claws[arm_idx].y_q
        self.unkD0[0] = isqrt_u64(dqx * dqx + dqy * dqy)
        self.unkD0[1] = 0
        self.claws[2].speed_q = 0x800
        self.unkE3 = arm_idx
    else
        local arm_idx = self.unkE3
        local dx = (q_to_px(p1.x_q) + wrap) - q_to_px(self.claws[arm_idx].x_q)
        local dy = q_to_px(p1.y_q) - q_to_px(self.claws[arm_idx].y_q)
        self.unkCE = atan2_1024(dy, dx)
    end
end

local function state_laser_lunge(self, p1)
    if self.unk8 == 0 then
        self.unkE2 = 0
        self.unkE3 = 0
        self.unkF2 = rand32()
        self.unk1[1] = 0
        self.unk8 = 1000
        self.unk4 = 60
        set_claw_anims(self, 0)
    elseif self.unk8 == 1010 then
        self.unk8 = 1000
        self.unk4 = 60
        set_claw_anims(self, 0)
    end

    if self.unk8 == 1000 then
        self.unk4 = self.unk4 - 1
        if self.unk4 <= 0 then
            local bit_ok = band(self.unkF2, shl(1, self.unkE2)) ~= 0
            if (self.unkE2 <= 4 and bit_ok) or self.unkE2 == 0 then
                self.unkE2 = self.unkE2 + 1
                self.unk4 = 60
                set_claw_anims(self, 1)
                self.unk8 = 10
            else
                self.unk8 = 2000
            end
        end
    elseif self.unk8 == 10 then
        self.unk4 = self.unk4 - 1
        if self.unk4 <= 0 then
            self.unk8 = 100
            self:play_sound("se.extra_boss.laser")
        elseif self.unk4 == 10 then
            aim_laser_arm(self, p1, 0)
        end
        pose_arms(self, 0)
    elseif self.unk8 == 100 then
        if self.unkD0[0] > self.unkD0[1] then
            self.unkD0[1] = self.unkD0[1] + self.claws[2].speed_q
        else
            self.unk4 = 60
            self.unk8 = 20
        end
        pose_arms(self, 1)
    elseif self.unk8 == 20 then
        pose_arms(self, 1)
        self.unk4 = self.unk4 - 1
        if self.unk4 <= 0 then
            self.unk8 = 200
        elseif self.unk4 == 10 then
            aim_laser_arm(self, p1, 1)
        end
    elseif self.unk8 == 200 then
        self.unk8 = 300
        if (self.hp or 0) > 2 then
            self.unk4 = 120
            self.unk1[1] = 0
        else
            self.unkE4[0] = (self.unkCE < 0x200) and 1 or 0
            self.unkE4[1] = 0
            self.unk1[1] = 1
        end
        self:play_sound("se.extra_boss.missile")
        local fx = sa3 and sa3.stage_fx
        if fx and fx.set_hblank then fx.set_hblank("win0_h", {}) end
        pose_arms(self, 2)
    elseif self.unk8 == 300 or self.unk8 == 310 then
        if self.unk8 == 300 then
            local fx = sa3 and sa3.stage_fx
            local vw, vh = get_view_size()
            if fx then
                if fx.set_dispcnt_bits then fx.set_dispcnt_bits(DISPCNT_WIN0_ON) end
                if fx.set_win then fx.set_win(0, 0, vw, 0, vh, 0x3F, 0x18) end
                if fx.set_blend then fx.set_blend(0x3FBF, 8, 8) end
            end
            self.unk8 = 310
        end
        pose_arms(self, 2)
        local cam_x, cam_y = get_camera_xy()
        local cx = q_to_px(self.claws[self.unkE3].x_q) - cam_x
        local cy = q_to_px(self.claws[self.unkE3].y_q) - cam_y
        apply_laser_win(cx, cy, self.unkCE)
        if self.unk1[1] == 0 then
            self.unk4 = self.unk4 - 1
            if self.unk4 <= 0 then self.unk8 = 320 end
        else
            if self.unkE4[0] ~= 0 then
                self.unkCE = band(self.unkCE + 8, 0x3FF)
            else
                self.unkCE = band(self.unkCE - 8, 0x3FF)
            end
            self.unkE4[1] = self.unkE4[1] + 8
            if self.unkE4[1] >= 0x600 then self.unk8 = 320 end
        end
        self.unk34 = bor(self.unk34, 1)
    elseif self.unk8 == 320 then
        clear_laser_fx()
        self.unk8 = 500
        pose_arms(self, 1)
    elseif self.unk8 == 500 then
        if self.unkD0[1] ~= 0 then
            self.unkD0[1] = self.unkD0[1] - self.claws[2].speed_q
            if self.unkD0[1] < 0 then self.unkD0[1] = 0 end
        else
            self.unk8 = 1010
        end
        pose_arms(self, 1)
    elseif self.unk8 == 2000 then
        self.unk1[0] = 0
    elseif self.unk8 == 6000 then
        self.unk4 = self.unk4 - 1
        if self.unk4 <= 0 then self.unk8 = 0 end
    end
end

-- State 2: BossExtra_ActionMissiles (Dual wavy tentacles + missiles)
local function state_missiles(self)
    if self.unk8 == 0 then
        self.unkBB = 0
        for i = 0, 6 do
            self.unkBC[i] = 0
            self.unkC4[i] = 0
        end
        self.unkE2 = 0
        self.unk1[2] = 0
        self.unk1[1] = 0
        self.unk4 = 1
        self.unk8 = 100
        self:play_sound("se.extra_boss.laser")
        set_claw_anims(self, 1)
        pose_arms(self, 0)
    elseif self.unk8 == 100 then
        self.unk4 = self.unk4 - 1
        if self.unk4 <= 0 then
            self.unk4 = 20
            if self.unkBB < 7 then
                self.unkBB = self.unkBB + 1
                if self.unkBB == 6 then self.unk4 = self.unk4 - 4 end
            end
        end
        for i = 0, self.unkBB - 1 do
            self.unkBC[i] = self.unkBC[i] + 1
        end
        if self.unkBC[0] >= 120 then
            self.unk4 = 60
            self.unk8 = 110
        end
        pose_arms(self, 3)
    elseif self.unk8 == 110 then
        self.unk4 = self.unk4 - 1
        if self.unk4 <= 0 then
            self.unkE2 = 1
            for i = 1, 2 do
                self.unkC4[i] = 120
                self.claws[i].m_timer = MISSILE_WIGGLE_TICKS[rand32() % 10]
                self.claws[i].ang = (i == 2) and 0x100 or 0x300
                self.claws[i].m_dir = 1
                self.claws[i].m_state = 0
            end
            self.unk4 = 600
            self.unk8 = 200
        end
        pose_arms(self, 3)
    elseif self.unk8 == 200 then
        pose_arms(self, 3)
        for i = 1, 2 do
            local c = self.claws[i]
            if c.m_state == 0 then
                c.m_timer = c.m_timer - 1
                if c.m_timer <= 0 then
                    c.m_timer = 30
                    c.m_state = 10
                elseif c.m_dir == 0 then
                    self.unkC4[i] = self.unkC4[i] + 1
                    if self.unkC4[i] > 105 then c.m_dir = 1 end
                else
                    self.unkC4[i] = self.unkC4[i] - 1
                    if self.unkC4[i] < 21 then c.m_dir = 0 end
                end
            elseif c.m_state == 10 then
                c.m_timer = c.m_timer - 1
                if c.m_timer <= 0 then
                    if self.unk1[i] ~= 0 then
                        c.m_timer = 1
                    else
                        create_missile(self, i)
                        c.m_timer = 30
                        c.m_state = 20
                    end
                end
            elseif c.m_state == 20 then
                c.m_timer = c.m_timer - 1
                if c.m_timer <= 0 then
                    c.m_timer = MISSILE_WIGGLE_TICKS[rand32() % 10]
                    c.m_dir = rand32() % 2
                    c.m_state = 0
                end
            end
        end
        if self.unk4 == 0 or (self.unk4 - 1) <= 0 then
            self.unk4 = 0
            if self.unk1[1] == 0 and self.unk1[2] == 0 then
                self.unk8 = 210
            end
        else
            self.unk4 = self.unk4 - 1
        end
    elseif self.unk8 == 210 then
        for i = 1, 2 do
            if self.unkC4[i] < 120 then self.unkC4[i] = self.unkC4[i] + 1 end
        end
        if self.unkC4[1] == 120 and self.unkC4[2] == 120 then
            self.unkE2 = 0
            self.unk8 = 500
        end
        pose_arms(self, 3)
    elseif self.unk8 == 500 then
        for i = 0, self.unkBB - 1 do
            if self.unkBC[i] > 0 then self.unkBC[i] = self.unkBC[i] - 1 end
        end
        if self.unkBC[0] == 0 then
            self.unk1[0] = 0
            set_claw_anims(self, 0)
        end
        pose_arms(self, 3)
    elseif self.unk8 == 510 then
        self.unk4 = self.unk4 - 1
        if self.unk4 <= 0 then self.unk8 = 0 end
        pose_arms(self, 3)
    end
end

-- State 3: BossExtra_ActionElectricArc (Curved arms + BG0/WIN0 plasma beam sweep)
local function set_plasma_beam_fx(self, half_h)
    local cam_x, cam_y = get_camera_xy()
    local bx = q_to_px(self.qUnk9C) - cam_x
    local by = q_to_px(self.qUnkA0) - cam_y
    apply_plasma_beam_win(bx - 88, by, half_h)
    self.unk34 = bor(self.unk34, 2)
    local hw = math.floor((bx - 88) / 2)
    self.beam_box = { cx = hw, cy = by, hw = hw, hh = half_h }
    local fx = sa3 and sa3.stage_fx
    if fx and fx.set_bg_scroll then
        fx.set_bg_scroll(0, 344 - bx, 24 - by)
    end
    if sa3 and sa3.stage and sa3.stage.set_bg_layer_opts then
        sa3.stage.set_bg_layer_opts(0, {
            clamp_left_x = true,
            wrap_y = false,
            scroll_x = 344 - bx,
            scroll_y = 24 - by,
        })
    end
end

local function state_plasma_beam(self)
    if self.unk8 == 0 then
        self.unkE2 = band(rand32(), 1)
        self.unkD0[0] = 0x7800
        self.unkD0[1] = 0
        self.unkD0[2] = 0
        self.claws[2].speed_q = 0x200
        self.unkE4[0] = 0
        self.unkE4[1] = 0
        self.unk4 = 0
        self.unk8 = 100
        self:play_sound("se.final_boss.beam")
        set_claw_anims(self, 1)
    elseif self.unk8 == 10 then
        self.unk4 = self.unk4 - 1
        if self.unk4 <= 0 then
            self.unkE2 = (self.unkE2 == 0) and 1 or 0
            self.unk8 = 100
        end
    elseif self.unk8 == 100 then
        local idx = (self.unkE2 ~= 0) and 2 or 1
        if self.unkD0[0] > self.unkD0[idx] then
            self.unkD0[idx] = self.unkD0[idx] + self.claws[2].speed_q
        else
            self:play_sound("se.final_boss.beam")
            self.unk8 = 110
        end
        self.unkE4[idx - 1] = self.unkE4[idx - 1] + 0x180
        pose_arms(self, 4)
    elseif self.unk8 == 110 then
        local idx = (self.unkE2 ~= 0) and 1 or 2
        if self.unkD0[0] > self.unkD0[idx] then
            self.unkD0[idx] = self.unkD0[idx] + self.claws[2].speed_q
        else
            self.unk4 = 60
            self.unk8 = 200
        end
        self.unkE4[idx - 1] = self.unkE4[idx - 1] + 0x180
        pose_arms(self, 4)
    elseif self.unk8 == 200 then
        self.unk4 = self.unk4 - 1
        if self.unk4 <= 0 then
            self.charge_flash_timer = CHARGE_FLASH_LEN
            self.charge_flash_idx = 0
            self.unk8 = 300
        end
        pose_arms(self, 4)
    elseif self.unk8 == 300 or self.unk8 == 330 then
        if self.unk8 == 300 then
            local fx = sa3 and sa3.stage_fx
            local vw, vh = get_view_size()
            if fx then
                if fx.set_dispcnt_bits then fx.set_dispcnt_bits(DISPCNT_WIN0_ON + DISPCNT_BG0_ON) end
                if fx.set_win then fx.set_win(0, 0, vw, 0, vh, 0x3F, 24) end
                if fx.set_blend then fx.set_blend(0x3841, 0xC0C, 0xC) end
            end
            self.unkF = 1
            local st, sb = self:get_part("spark_top"), self:get_part("spark_bot")
            if st then st:set_anim("boss_extra_electric_spark", 0) end
            if sb then sb:set_anim("boss_extra_electric_spark", 0) end
            self.unkCC = 0
            self:play_sound("se.extra_boss.attack_1")
            self.unk8 = 330
        end
        self.unkCC = self.unkCC + 4
        if self.unkCC >= 0x100 then
            self.unkED = (self.unkE2 == 0) and 5 or 6
            self.unk4 = 180
            local st, sb = self:get_part("spark_top"), self:get_part("spark_bot")
            if st then st:set_anim("boss_extra_electric_spark", 1) end
            if sb then sb:set_anim("boss_extra_electric_spark", 1) end
            self.unk8 = 340
        end
        local hh = math.floor((sin_q14(self.unkCC) * 24) / 0x4000)
        set_plasma_beam_fx(self, hh)
        pose_arms(self, 4)
    elseif self.unk8 == 340 then
        if self.unkEE ~= 0 then
            self.unkED = 4
            self.unk8 = 350
        end
        set_plasma_beam_fx(self, 24)
        pose_arms(self, 4)
    elseif self.unk8 == 350 then
        if self.unkEE ~= 0 then
            self.unkED = 0
            local st, sb = self:get_part("spark_top"), self:get_part("spark_bot")
            if st then st:set_anim("boss_extra_electric_spark", 0) end
            if sb then sb:set_anim("boss_extra_electric_spark", 0) end
            self.unk8 = 360
        end
        set_plasma_beam_fx(self, 24)
        pose_arms(self, 4)
    elseif self.unk8 == 360 then
        self.unkCC = self.unkCC - 4
        if self.unkCC <= 0 then
            self.unkCC = 0
            clear_laser_fx()
            local st, sb = self:get_part("spark_top"), self:get_part("spark_bot")
            if st then st:set_anim("boss_extra_electric_spark", 2) end
            if sb then sb:set_anim("boss_extra_electric_spark", 2) end
            self.unk8 = 500
        else
            local hh = math.floor((sin_q14(self.unkCC) * 24) / 0x4000)
            set_plasma_beam_fx(self, hh)
        end
        pose_arms(self, 4)
    elseif self.unk8 == 500 then
        if self.unkD0[1] ~= 0 then
            self.unkD0[1] = self.unkD0[1] - self.claws[2].speed_q
            self.unkD0[2] = self.unkD0[2] - self.claws[2].speed_q
            if self.unkD0[1] < 0 then self.unkD0[1] = 0 end
            if self.unkD0[2] < 0 then self.unkD0[2] = 0 end
        else
            self.unkF = 0
            self.unk1[0] = 0
            set_claw_anims(self, 0)
        end
        self.unkE4[0] = self.unkE4[0] - 0x180
        self.unkE4[1] = self.unkE4[1] - 0x180
        pose_arms(self, 4)
    end
end

-- State 4: BossExtra_ActionSpin (Center screen spin star)
local function state_center_spin(self)
    if self.unk8 == 0 then
        self.rotation = 0
        self.unkBA = 0
        self.unkBB = 0
        for i = 0, 6 do self.unkBC[i] = 0 end
        self.unkED = 1
        self.unk4 = 0
        self.unk8 = 10
    elseif self.unk8 == 10 then
        if self.unkEE ~= 0 then
            self.unkED = 0
            self.unk100 = 0
            self.unk104 = 0
            self:play_sound("se.tails.tail_spin")
            set_claw_anims(self, 1)
            self.unk8 = 100
        end
    elseif self.unk8 == 100 then
        if self.unkBB < 6 then
            self.unkBC[self.unkBB] = self.unkBC[self.unkBB] + 1
            if self.unkBC[self.unkBB] > 0x17 then
                self.unkBB = self.unkBB + 1
            end
        end
        self.unk4 = self.unk4 + 1
        local spd_idx = clamp(math.floor(q_to_px(self.unk104) / 0x400), 0, 3)
        self.unk100 = (self.unk100 - SPIN_SPEEDS_Q[spd_idx]) % 0x40000
        self.rotation = q_to_px(self.unk100)
        self.unk104 = self.unk104 + SPIN_SPEEDS_Q[spd_idx]
        if self.unk104 >= 0xC0000 then
            self.unk104 = self.unk104 - 0x80000
            self.unk8 = 110
        end
        pose_arms(self, 5)
    elseif self.unk8 == 110 then
        if self.unkBB ~= 0 then
            self.unkBC[self.unkBB - 1] = self.unkBC[self.unkBB - 1] - 1
            if self.unkBC[self.unkBB - 1] <= 0 then
                self.unkBC[self.unkBB - 1] = 0
                self.unkBB = self.unkBB - 1
            end
        end
        self.unk100 = (self.unk100 - SPIN_SPEEDS_Q[2]) % 0x40000
        self.rotation = q_to_px(self.unk100)
        self.unk104 = self.unk104 - SPIN_SPEEDS_Q[2]
        if self.unk104 <= 0 then
            self.rotation = 0
            self:stop_sound("se.tails.tail_spin")
            set_claw_anims(self, 0)
            self.unk8 = 200
        end
        pose_arms(self, 5)
    elseif self.unk8 == 200 then
        self.unkED = 2
        self.unk8 = 210
    elseif self.unk8 == 210 then
        if self.unkEE ~= 0 then
            self.unkED = 0
            self.unk1[0] = 0
        end
    end
end

-- State 5: BossExtra_ActionDefeated (Defeat flicker & arc away)
local function state_defeat_arc(self)
    if self.unk8 == 0 then
        self.unk4 = 240
        self.unk8 = 10
    elseif self.unk8 == 10 then
        self.unk4 = self.unk4 - 1
        if self.unk4 <= 0 then
            self.unk4 = 120
            self.unk8 = 100
        end
    elseif self.unk8 == 100 then
        if band(self.unk4, 1) ~= 0 then
            self.unk108 = (self.unk108 == 0) and 1 or 0
        end
        self.unk4 = self.unk4 - 1
        if self.unk4 <= 0 then
            self.unk4 = 180
            self.unkED = 8
            self.unkA4 = -q_from_px(2)
            self.unkA8 = -q_from_px(1)
            self.unkEF = 150
            self.unk8 = 200
        end
    elseif self.unk8 == 200 then
        self.unk4 = self.unk4 - 1
        if self.unk4 <= 0 then
            self.unk108 = 0
            self.unkED = 0
            self.unk12 = 3000
            self.unk8 = 300
        end
    end
    pose_arms(self, self.unkD)
end

-- State 7: BossExtra_ActionIdleAfterPlayerDeath (Super Sonic 0-ring death cleanup)
local function state_death_cleanup(self)
    if self.unk8 == 0 then
        self.unk4 = 1
        self.unk8 = 1000
        clear_laser_fx()
    end
    pose_arms(self, self.unkD)
end

-- ---- Phase & Defeat Manager (BossExtra_UpdateHitState & BossExtra_UpdateRingDrain) ----

local function update_phase_and_defeat(self, p1, p2)
    if self.unk12 == 0 then
        if check_eggman_weakspot(self, p2, select(3, get_camera_xy())) then
            trigger_boss_phase_hit(self, 0)
        end
    elseif self.unk12 == 10 then
        self.unk10 = self.unk10 - 1
        if self.unk10 <= 0 then
            self.unkEF = 100
            self.unk12 = 0
        elseif (self.hp or 0) > 0 and check_sonic_weakspot(self, p1, select(3, get_camera_xy())) then
            trigger_boss_phase_hit(self, 1)
        end
    elseif self.unk12 == 100 then
        self.unk14 = self.unk14 - 1
        if self.unk14 <= 0 then
            if (self.hp or 0) > 0 then
                self.unk10 = self.unk10 - 120
                if self.unk10 <= 0 then
                    self.unk10 = 0
                    self.unk12 = 0
                    self.unkEF = 100
                else
                    self.unk12 = 10
                end
            else
                clear_laser_fx()
                self.unk1[0] = 5
                self.unk4 = 1
                self.unk8 = 0
                if sa3 and sa3.stage then sa3.stage.state = 6 end
                self.unk10 = 120
                self.unk12 = 1000
                self.unkEF = 100
                if p1 then
                    p1.unk48 = 1
                    p1:set_flag(0x08000000, true)
                end
                if p2 then
                    p2.unk48 = 1
                    p2:set_flag(0x08000000, true)
                end
            end
        end
    elseif self.unk12 == 1000 then
        self.unk10 = self.unk10 - 1
        if self.unk10 <= 0 then
            for i = 0, 3 do
                spawn_explosion(self, q_to_px(self.claws[i].x_q), q_to_px(self.claws[i].y_q), 0x200, 0, 30)
                self.claws[i].alive = 0
            end
            self:play_sound("se.boss_hit")
            self.unk10 = 15
            self.unk12 = 1010
        end
    elseif self.unk12 == 1010 then
        self.unk10 = self.unk10 - 1
        if self.unk10 <= 0 then
            local node_j = self.unkE
            for i = 0, 3 do
                local ang = i * 0x100 + 0x80
                local n = self.nodes[i][node_j]
                if n.x_q == self.qUnk9C and n.y_q == self.qUnkA0 then
                    n.x_q = n.x_q + math.floor((cos_q14(ang) * 28) / 0x40)
                    n.y_q = self.qUnkA0 + math.floor((sin_q14(ang) * 28) / 0x40)
                end
                spawn_explosion(self, q_to_px(n.x_q), q_to_px(n.y_q), 0x200, 0, 30)
                n.alive = 0
            end
            self:play_sound("se.boss_hit")
            self.unkE = self.unkE + 1
            if self.unkE <= 5 then
                self.unk10 = 15
            else
                self.unk10 = 120
                self.unk12 = 1020
            end
        end
    elseif self.unk12 == 1020 then
        self.unk10 = self.unk10 - 1
        if self.unk10 <= 0 then
            self:play_sound("se.boss_hit")
            self.unk12 = 2000
        end
    elseif self.unk12 == 2000 then
        if band(self.timer, 1) ~= 0 then
            local ang = rand32() % 1024
            local rad = rand32() % 48
            local ox = q_to_px(math.floor((cos_q14(ang) * rad) / 0x40))
            local oy = q_to_px(math.floor((sin_q14(ang) * rad) / 0x40))
            spawn_explosion(self, q_to_px(self.qUnk9C) + ox, q_to_px(self.qUnkA0) + oy, 0x300, ang, 30)
        end
        self.unk10 = self.unk10 + 1
        if band(self.unk10, 0x3F) == 0 then
            self:play_sound("se.boss_hit")
        end
    elseif self.unk12 == 3000 then
        self.hit_flash_timer = 0
        self.charge_flash_timer = 0
        update_palette_flashes(self, false)
        clear_laser_fx()
        if self.trigger_extra_ending then
            self:trigger_extra_ending()
        end
        self:destroy()
        return true
    end
    return false
end

local function update_ring_drain(self, p1, p2)
    local st = sa3 and sa3.stage
    if not st then return end
    local rings = st.rings or 0
    if rings > 0 and (self.hp or 0) > 0 then
        if st.state == 7 then
            self.unk1[0] = 7
            return
        end
        if p1 and not p1.dead then
            self.ring_countdown = self.ring_countdown - 1
            if self.ring_countdown <= 0 then
                self.ring_countdown = 60
                st.rings = rings - 1
                if st.rings == 0 and self.kill_nonaggression_players then
                    self:kill_nonaggression_players()
                end
            end
        end
    else
        if st.state ~= 7 and self.kill_nonaggression_players then
            self:kill_nonaggression_players()
        end
        if p1 and p1.unk148_a_unk7 == 1 then
            p1.unk148_a_unk7 = 2
            self.unk4 = 1
            self.unk8 = 0
            self.unk1[0] = 7
            self.unkD = self.unkC
        end
    end
end

-- ---- Boss Definition ----

local def = {
    style = "autorun",
    hp = 12, -- 12 Normal / 10 Easy
    invuln_frames = INVULN_FRAMES,
    music = "mus.vs.ex_boss",
    pinch_music = "mus.vs.ex_boss_pinch",
    track = { loop_x0 = LOOP_X0, loop_x1 = LOOP_X1 },

    on_intro = function(self)
        local vw, vh = get_view_size()
        local cam_x = get_camera_xy()
        self.timer = 0
        self.intro_done = false
        self.is_nonaggression = is_nonaggression_stage()

        self.pinch_hp = is_easy_mode() and 5 or 6
        if is_easy_mode() and self.hp == 12 then
            self.hp = 10
        end

        self.unk1 = { [0] = 0, [1] = 0, [2] = 0 }
        self.unk4 = 1
        self.unk8 = 0
        self.unkA = 0
        self.unkC = 0
        self.unkD = 0
        self.unkE = 0
        self.unkF = 0
        self.unk10 = 1
        self.unk12 = 0
        self.unk14 = 0
        self.unk17 = 0
        self.unk18 = 0
        self.unk34 = 0
        self.ring_countdown = 60
        self.rotation = 0
        self.unkA4 = 0x400
        self.unkA8 = 0
        self.unkBA = 0
        self.unkBB = 0
        self.unkBC = { [0]=0, 0, 0, 0, 0, 0, 0 }
        self.unkC4 = { [0]=0, 0, 0, 0, 0, 0, 0 }
        self.unkCC = 0
        self.unkCE = 0
        self.unkD0 = { [0]=0, 0, 0 }
        self.unkE0 = 0
        self.unkE2 = 0
        self.unkE3 = 0
        self.unkE4 = { [0]=0, 0 }
        self.unkED = 0
        self.unkEE = 0
        self.unkEF = 0
        self.unkF0 = 0
        self.unkF2 = 0
        self.unkFC = 0
        self.unk100 = 0
        self.unk104 = 0
        self.unk108 = 1
        self.beam_box = { cx = 0, cy = 0, hw = 0, hh = 0 }

        self.hit_flash_timer = 0
        self.flash_qdelay = 0
        self.flash_phase = false
        self.charge_flash_timer = 0
        self.charge_flash_idx = 0
        self.flash_applied = "off"

        if not self.is_nonaggression then
            sa3.bosses.set_loop_region(LOOP_X0, LOOP_X1)
            self:set_scroll(SCROLL_P1)
            self:set_autorun({
                scroll_speed = SCROLL_P1,
                min_screen_x = 20,
                fall_behind_x = -16,
                fly = true,
            })
        end

        local rest_b0 = math.min(120, math.floor(vw / 2))
        self.qUnk9C = q_from_px(cam_x + vw)
        self.qUnkA0 = q_from_px(120)
        self.qUnkF4 = q_from_px(cam_x + (vw - rest_b0))
        self.qUnkF8 = q_from_px(120)
        self.qUnkB0 = q_from_px(rest_b0)
        self.qUnkB4 = 0
        self.weak_x_q = self.qUnk9C - q_from_px(32)
        self.weak_y_q = self.qUnkA0

        local fx = sa3 and sa3.stage_fx
        if fx and fx.set_bg_scroll then fx.set_bg_scroll(0, 104, 48) end
        clear_laser_fx()

        self:set_screen_pos(vw, 120)
        self:set_music("mus.vs.ex_boss")

        self.claws = {}
        self.nodes = {}
        for i = 0, 3 do
            self.claws[i] = { x_q = self.qUnk9C, y_q = self.qUnkA0, ang = i * 0x100 + 0x80, speed_q = 0, alive = 1, m_timer = 0, m_dir = 0, m_state = 0 }
            self.nodes[i] = {}
            for j = 0, 5 do
                self.nodes[i][j] = { x_q = self.qUnk9C, y_q = self.qUnkA0, alive = 1 }
                self:add_part("arm_" .. i .. "_" .. j, {
                    anim = "boss_extra_arm_node",
                    variant = 0,
                    ox = 0,
                    oy = 0,
                    visible = false,
                    oam_order = 19,
                    priority = 1,
                })
            end
        end

        self:add_part("core", {
            anim = "boss_extra_body",
            variant = 0,
            ox = 0,
            oy = 0,
            visible = false,
            oam_order = 10,
            priority = 1,
        })

        for i = 0, 3 do
            self:add_part("claw_" .. i, {
                anim = "boss_extra_claw",
                variant = 1,
                ox = 0,
                oy = 0,
                visible = false,
                oam_order = 10,
                priority = 1,
            })
        end

        self:add_part("spark_top", {
            anim = "boss_extra_electric_spark",
            variant = 0,
            ox = -32,
            oy = -16,
            visible = false,
            oam_order = 9,
            priority = 1,
        })
        self:add_part("spark_bot", {
            anim = "boss_extra_electric_spark",
            variant = 0,
            ox = -32,
            oy = 16,
            flip_v = true,
            visible = false,
            oam_order = 9,
            priority = 1,
        })

        self.missiles = {}
        for i = 1, 2 do
            local mname = "missile_" .. i
            self.missiles[i] = { part_name = mname, active = false, x_q = 0, y_q = 0, vy_q = 0, target_y_q = 0, timer = 0, state = 0 }
            self:add_part(mname, {
                anim = "boss_extra_missile",
                variant = 0,
                ox = 0,
                oy = 0,
                visible = false,
                oam_order = 11,
                priority = 1,
            })
        end
        pose_arms(self, 0)
    end,

    on_update = function(self)
        local p1, p2 = get_players()

        if not self.intro_done then
            if sa3 and sa3.stage and sa3.stage.state == 3 then
                if self.clear_camera_freeze then self:clear_camera_freeze() end
                self.intro_done = true
                self.ring_countdown = 60
                self.unk4 = 1
                self.unk8 = 0
                pose_arms(self, 0)
                self:play_sound("se.extra_boss.charge") -- 0x23F
                local core = self:get_part("core")
                if core then core:set_visible(true) end
                for i = 0, 3 do
                    local cp = self:get_part("claw_" .. i)
                    if cp then cp:set_visible(true) end
                    for j = 0, 5 do
                        local np = self:get_part("arm_" .. i .. "_" .. j)
                        if np then np:set_visible(true) end
                    end
                end
                update_boss_movement(self, p1, p2)
                sync_visuals(self)
            end
            return
        end

        self.timer = self.timer + 1
        self.unk34 = 0
        update_palette_flashes(self, true)
        update_boss_movement(self, p1, p2)

        local s = self.unk1[0]
        if s == 0 then
            state_choose_attack(self)
        elseif s == 1 then
            state_laser_lunge(self, p1)
        elseif s == 2 then
            state_missiles(self)
        elseif s == 3 then
            state_plasma_beam(self)
        elseif s == 4 then
            state_center_spin(self)
        elseif s == 5 then
            state_defeat_arc(self)
        elseif s == 7 then
            state_death_cleanup(self)
        end

        update_missiles_and_hits(self, p1, p2)
        check_all_player_collisions(self, p1, p2)
        local ending = update_phase_and_defeat(self, p1, p2)
        update_explosions(self)
        if ending then
            return
        end
        update_shell_anim(self)
        sync_visuals(self)

        if self.is_nonaggression then
            update_ring_drain(self, p1, p2)
        end
    end,

    on_hit = function(self, player, part)
        self.unk14 = INVULN_FRAMES
        self.hit_flash_timer = INVULN_FRAMES
        self.flash_qdelay = 0
        self.flash_phase = false
        update_palette_flashes(self, true)
        self.unk12 = 100
        self:play_sound("se.boss_explosion") -- SFX_BOSS_HIT

        if (self.hp or 0) == 0 then
            self.unkD = self.unkC
            self.unkE = 0
            for i = 0, 3 do
                self.claws[i].alive = 1
                for j = 0, 5 do
                    self.nodes[i][j].alive = 1
                end
            end
        end
        if self.hp ~= nil and self.hp > 0 and self.hp <= (self.pinch_hp or 6) and (self.phase or 1) < 2 then
            self:set_phase(2)
            if not self.is_nonaggression then
                self:set_scroll(SCROLL_P2, 0.05, SCROLL_P2)
            end
            self:set_music("mus.vs.ex_boss_pinch")
        end
    end,

    on_mp_sync = function(self, cmd, val)
        if (cmd == 5 or cmd == 6) and self.unk12 == 0 then
            trigger_boss_phase_hit(self, 0)
        end
    end,

    on_phase_change = function(self, phase)
        self:play_sound("se.extra_boss.attack_1")
    end,

    on_fall_behind = function(self, player)
        if player and player.set_state then
            player:set_state("autorun_hurt")
        end
    end,

    on_defeat = function(self)
        local core = self:get_part("core")
        if core then core:set_box("hurtbox", nil) end
        self:play_sound("se.boss_explosion")
    end,

    on_despawn = function(self)
        self:stop_sound("se.tails.tail_spin")
        self.hit_flash_timer = 0
        self.charge_flash_timer = 0
        update_palette_flashes(self, false)
        clear_laser_fx()
        clear_explosions(self)
        if sa3 and sa3.bosses and sa3.bosses.clear_loop_region then
            sa3.bosses.clear_loop_region()
        end
    end,
}

if sa3 and sa3.bosses and sa3.bosses.add then
    sa3.bosses.add("boss_extra", def)
end

return def
