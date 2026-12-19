-- Final Boss: Hyper Egg Robo (Altar Emerald) — 1:1 C-to-Lua port
-- Ported from 048cca61:src/game/sa3/bosses/boss_final.c (BossFinal_TaskIntro..BossFinal_TaskDefeated).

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

-- Exact GBA MathGeom_NormalizeVector(&toPlayer, fracBits)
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
local MOVE_FLAG_FACING_LEFT         = 0x00000001
local MOVE_FLAG_IN_AIR              = 0x00000004
local MOVE_FLAG_ON_ENTITY           = 0x00000020
local MOVE_FLAG_DEAD                = 0x00000100
local MOVE_FLAG_ATTACK_REBOUND      = 0x00004000
local MOVE_FLAG_TAG_ACTION_CHARGING = 0x00400000
local MOVE_FLAG_TAG_ACTION_CHARGED  = 0x00800000
local MOVE_FLAG_TAG_SUMMONED        = 0x01000000
local MOVE_FLAG_IGNORE_INPUT        = 0x08000000
local DPAD_RIGHT                    = 0x0010
local DPAD_LEFT                     = 0x0020
local DPAD_UP                       = 0x0040
local DPAD_DOWN                     = 0x0080

-- kBossFinalEmeraldLaunchVel[0..6]: Chaos Emerald initial scatter velocities (Q24.8)
local EMERALD_INIT_VEL = {
    { -192,  -512 },
    { -128, -1024 },
    {  -64,  -896 },
    {    0,  -256 },
    {   64, -1152 },
    {  128,  -384 },
    {  192,  -640 },
}

local function box_overlap(ax1, ay1, ax2, ay2, bx1, by1, bx2, by2)
    return ax2 >= bx1 and ax1 <= bx2 and ay2 >= by1 and ay1 <= by2
end

local function player_hurtbox_overlaps(p, bx1, by1, bx2, by2)
    if not p or p.dead then return false end
    local hx1, hy1, hx2, hy2 = p:box("hurtbox")
    if not hx1 then return false end
    return box_overlap(bx1, by1, bx2, by2, hx1, hy1, hx2, hy2)
end

-- kBossFinalLeftHandAnimPairs / Right: {variant, {x1,y1,x2,y2}}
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

-- kBossFinalDefeatDelays[0..7]
local WAIT_BEFORE_RETURN = { [0] = 1, 30, 30, 30, 60, 60, 60, 60 }
-- kBossFinalOrbSpeeds[0..2]
local ORB_SPEEDS_Q = { [0] = 256, 384, 512 }
-- kBossFinalHandPauseFrames[0..3]
local PLAT_SLAM_WAITS = { [0] = 1, 60, 120, 60 }
-- kBossFinalHandPunchOrder[0..1][0..3]
local PUNCH_SEQ = {
    [0] = { [0] = 1, [1] = 0, [2] = 1, [3] = 0 },
    [1] = { [0] = 0, [1] = 1, [2] = 0, [3] = 0 },
}
-- kBossFinalBodyShakeOffsets[0..7]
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
-- kBossFinalAttackOrder[0..3]
local NON_PINCH_ATTACKS = { [0] = 2, [1] = 1, [2] = 2, [3] = 3 }
-- kBossFinalOrbCollideStart[0..3]
local ORB_COLL_START = { [0] = 1, [1] = 2, [2] = 3, [3] = 0 }

-- Hitboxes from baserom_sa3.gba
local PLAT_SOLID_BOX = { x1 = -36, y1 = -11, x2 = 36, y2 = 27 } -- (-36,-11,36,-5) + bottom+=32
local GLASS_BOX      = { x1 = -9,  y1 = -14, x2 = 9,  y2 = 9  } -- ANIMATION_BOSS_FINAL_GLASS (1266)
local ORB_SOLID_BOX  = { x1 = -11, y1 = -11, x2 = 11, y2 = 11 } -- ANIMATION_BOSS_FINAL_PROJ (1264)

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

-- The arena lock re-applies its limits every frame for as long as the fight's trigger is active (until the
-- cutscene ends), so every later change to the GBA camera limits goes through it.
local function set_arena_limits(self, min_x, max_x, min_y, max_y)
    self.arena_min_x, self.arena_max_x = min_x, max_x
    self.arena_min_y, self.arena_max_y = min_y, max_y
    self:lock_arena(min_x, max_x, min_y, max_y)
end

-- Top of the GBA's 240x160 view during the fight: the camera's own player-centred target, held between the
-- arena's top limit (16) and floor limit (216) less the GBA screen height. Used where the GBA ties something to
-- the top of its screen, so it stays the same at every aspect ratio and zoom.
local function gba_view_top_y(self)
    local cam = sa3.camera
    local focus_y = (cam.target_y or cam.y) + (cam.view_center_y or math.floor(cam.view_height / 2))
    local top = focus_y - 80
    local lo, hi = self.arena_min_y or 16, (self.arena_max_y or 216) - 160
    if top < lo then top = lo elseif top > hi then top = hi end
    return top
end

-- The intro starts the pod below and the hands beside the GBA's 240x160 screen (boss_final.c:546, 618, 1576-1580),
-- out of sight until they rise or slide in. A larger view would show them waiting there, so during the intro each
-- is drawn only once it reaches the GBA screen (with a sprite's half-size of margin, so at 3:2 1.0x nothing that is
-- partly on screen is ever hidden).
local function show_intro_parts_in_gba_view(self)
    local left = self.origin_x - 120
    local top = gba_view_top_y(self)
    local margin = 40
    for _, name in ipairs({ "eggman", "core_glass", "hand_l", "hand_r" }) do
        local pt = self:get_part(name)
        if pt then
            local x, y = pt.x, pt.y
            pt:set_visible(x + margin >= left and x - margin <= left + 240
                and y + margin >= top and y - margin <= top + 160)
        end
    end
end

-- PlayerTag_AbortCharge (player.c:15242): drop a tag-action charge in progress and a completed one. A completed
-- charge has summoned the partner, who rejoins the leader and is no longer held as summoned (otherwise
-- PlayerControl_TaskUpdate keeps zeroing its input and skipping its partner AI).
local function abort_tag_charge(p)
    p:tag_effect_advance()
    p:stop_sound("tag_charging")
    if band(p.move_state, MOVE_FLAG_TAG_ACTION_CHARGING) ~= 0 then
        p.tag_charge = 0
        p:set_flag(MOVE_FLAG_TAG_ACTION_CHARGING, false)
    end
    if band(p.move_state, MOVE_FLAG_TAG_ACTION_CHARGED) ~= 0 then
        p:set_flag(MOVE_FLAG_TAG_ACTION_CHARGED, false)
        local partner = p.partner
        if partner then
            partner.x_q = p.x_q
            partner.y_q = p.y_q
            partner:set_flag(MOVE_FLAG_TAG_SUMMONED, false)
        end
    end
end

-- BossFinal_ReleaseNonPlatformRiders: anyone standing on something other than a floating platform falls off
local function release_non_platform_riders(self, plist)
    for _, p in ipairs(plist) do
        if player_is_active(p) and band(p.move_state or 0, MOVE_FLAG_ON_ENTITY) ~= 0
            and not (self.on_plat and self.on_plat[p]) then
            p:set_flag(MOVE_FLAG_ON_ENTITY, false)
            p:set_flag(MOVE_FLAG_IN_AIR, true)
            abort_tag_charge(p)
            p.launched_into_air = false
            p:set_state("shared.ground")
        end
    end
end

local function is_tag_charging(p)
    return band(p.move_state or 0, MOVE_FLAG_TAG_ACTION_CHARGING + MOVE_FLAG_TAG_ACTION_CHARGED) ~= 0
end

-- The boss's player states that do nothing on their own: only the boss moves a player out of them.
local BOSS_HOLD_STATES = {
    final_boss_hand_grabbed = true, -- BossFinalPlayer_CbCaughtHold
    final_boss_intro_frozen = true, -- BossFinalPlayer_CbPoseHold
    final_boss_intro_stumble = true, -- BossFinalPlayer_EnterCaughtPose (becomes final_boss_intro_frozen)
    final_boss_intro_stand = true, -- BossFinalPlayer_EnterIdlePose (becomes final_boss_intro_frozen)
}

-- Safety net for the hold states above: when the boss stops being able to release a player (the hands have left
-- the clap, the fight is over, the boss is gone), anyone still held goes back to normal play.
local function release_boss_held_players()
    for _, p in ipairs(get_players()) do
        if not p.dead and BOSS_HOLD_STATES[p.state] then
            p.cam_offset_y_q = 0
            p:set_flag(MOVE_FLAG_ON_ENTITY + MOVE_FLAG_IGNORE_INPUT, false)
            p:set_state("shared.ground")
        end
    end
end

-- BossFinalPlayer_EnterCaughtHold (boss_final.c:4711): speeds zeroed, the caught pose shown, then held by the
-- empty BossFinalPlayer_CbCaughtHold. final_boss_intro_stumble is BossFinalPlayer_EnterCaughtPose, which does the
-- same before its own hold: running it now applies the speeds and pose this frame (set_state alone only installs
-- it). The caught pose has no hurtbox, so the cockpit cannot hit the player while the hands carry them past it.
local function enter_caught_hold(p)
    p:stop_sound("fly")
    p:set_state("final_boss_intro_stumble")
    p:run_state()
    p:set_state("final_boss_hand_grabbed")
end

-- The clap lets go of a player it may not hurt (boss_final.c:2256-2261): knocked out of the hands, with the
-- hurt knockback but no damage.
local function knock_out_of_hands(p)
    p.cam_offset_y_q = 0
    p:set_flag(MOVE_FLAG_ON_ENTITY, false)
    p:set_state("shared.hurt_knockback")
    p.invulnerable_frames = INVULN_FRAMES
end

-- Exact GBA BossPalAnim_Create / BG0 + OBJ 120f (0x78) palette hit flash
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
-- so we can carry their y_q by -dy_q (matching BossFinal_CollideSolidCarryPlayers / BossFinal_CollidePlatform) since C Pass 2 carries dx only.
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

-- Exact GBA BossFinalHand_SetHitbox(s, tf, mode, side)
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

-- Exact GBA BossFinal_ScriptPlayers(arg0)
local function fire_boss_event(self, code)
    local plist = get_players()
    local p1, p2 = plist[1], plist[2]
    if p1 and p1.dead then
        -- The GBA ignores every event once the leader is dead (boss_final.c:3292-3294), and the leader's death
        -- restarts the act. Until it does, the events that hand control back still free a living partner from a
        -- boss hold or input lock, leaving the stage state to the death sequence.
        if code == 2 or code == 20 or code == 150 or code == 250 then
            for _, p in ipairs(plist) do
                if not p.dead then
                    p:set_flag(MOVE_FLAG_IGNORE_INPUT, false)
                end
            end
            release_boss_held_players()
        end
        return
    end
    if p2 and p2.dead and code ~= 250 and code ~= 20 and code ~= 10 and code ~= 150 and code ~= 160 then
        -- Follow GBA BossFinal_ScriptPlayers: skips switch if partner is dead, except cleanup/unlock
        if code ~= 0 then return end
    end
    if code == 0 then
        for _, p in ipairs(plist) do
            p:set_flag(MOVE_FLAG_IGNORE_INPUT, true)
        end
    elseif code == 2 then
        for _, p in ipairs(plist) do
            p:set_flag(MOVE_FLAG_IGNORE_INPUT, false)
        end
    elseif code == 10 then
        if sa3 and sa3.stage then sa3.stage.state = 9 end
        for _, p in ipairs(plist) do
            p.keys = 0
            p.keys_pressed = 0
        end
    elseif code == 11 then
        -- boss_final.c:3334-3350
        for _, p in ipairs(plist) do
            if is_tag_charging(p) then
                abort_tag_charge(p)
                p.launched_into_air = false
            end
        end
        for _, p in ipairs(plist) do
            if not p.dead then
                p:set_state("shared.ground")
            end
            p:set_flag(MOVE_FLAG_ON_ENTITY, false)
        end
    elseif code == 20 then
        if sa3 and sa3.stage then sa3.stage.state = 3 end
        for _, p in ipairs(plist) do
            p:set_flag(MOVE_FLAG_IGNORE_INPUT, false)
            p.keys = 0
            p.keys_pressed = 0
        end
    elseif code == 150 then
        release_non_platform_riders(self, plist)
        if p1 and p1.state == "final_boss_hand_grabbed" then
            p1:set_state("shared.ground")
        end
    elseif code == 160 then
        -- Both tag-action charges are aborted (a charged leader's summoned partner rejoins and is freed); only a
        -- partner that was charging is put back to idle (boss_final.c:3377-3388).
        if p1 and is_tag_charging(p1) then
            abort_tag_charge(p1)
            p1.launched_into_air = false
        end
        if p2 and is_tag_charging(p2) then
            abort_tag_charge(p2)
            p2.launched_into_air = false
            if not p2.dead then
                p2:set_state("shared.ground")
            end
        end
    elseif code == 210 then
        if p1 then p1:set_flag(MOVE_FLAG_FACING_LEFT, true) end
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

-- Exact GBA BossFinal_UpdateBodyMotion + BossFinal_SetBodyMotion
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

-- Exact GBA BossFinal_UpdatePlatforms(boss)
local function update_platforms(self, plist)
    local lives = self.hp or 0
    local on_plat = {}
    for i = 1, PLATFORM_COUNT do
        local pl = self.platforms[i]
        if lives == 0 and (pl.state == 100 or pl.state == 110) then
            pl.vy_q = -q_from_px(4)
            pl.state = 200
        end

        local old_y_q = pl.y_q
        local riders = find_players_riding_box(plist, q_to_f(pl.x_q), q_to_f(old_y_q),
            { PLAT_SOLID_BOX.x1, PLAT_SOLID_BOX.y1, PLAT_SOLID_BOX.x2, PLAT_SOLID_BOX.y2 })
        for _, p in ipairs(riders) do
            on_plat[p] = true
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
    self.on_plat = on_plat
end

-- ---- Bouncing Solid Orbs (BossFinal_DrawOrbs .. BossFinalOrb_CollideWithOrbs) ----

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
            o.speed_q = ORB_SPEEDS_Q[self.orb_speed_index]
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
            self.orb_speed_index = (self.orb_speed_index + 1) % 3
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

-- The GBA drops an orb once it leaves its 240x160 screen (boss_final.c:1463). A wider view still shows that
-- spot, so a harmless copy of the orb flies on, bouncing between the same floor and ceiling, until it is out of
-- view; the orb itself is freed at the GBA's bound as before.
local function launch_orb_ghost(self, o)
    self.orb_ghosts = self.orb_ghosts or {}
    self.orb_ghost_serial = (self.orb_ghost_serial or 0) + 1
    local name = "orb_ghost_" .. self.orb_ghost_serial
    self:add_part(name, {
        anim = "boss_final_proj",
        variant = 0,
        x = q_to_f(o.x_q),
        y = q_to_f(o.y_q),
        visible = true,
        oam_order = 20,
        priority = 1,
    })
    self.orb_ghosts[#self.orb_ghosts + 1] = { name = name, x_q = o.x_q, y_q = o.y_q, vx_q = o.vx_q, vy_q = o.vy_q }
end

local function remove_orb_ghosts(self)
    for _, g in ipairs(self.orb_ghosts or {}) do
        self:remove_part(g.name)
    end
    self.orb_ghosts = {}
end

local function update_orb_ghosts(self)
    local ghosts = self.orb_ghosts
    if not ghosts or #ghosts == 0 then return end
    local cam = sa3.camera
    local ceil_y = gba_view_top_y(self)
    for i = #ghosts, 1, -1 do
        local g = ghosts[i]
        g.x_q = g.x_q + g.vx_q
        g.y_q = g.y_q + g.vy_q
        local x, y = q_to_f(g.x_q), q_to_f(g.y_q)
        if (y <= ceil_y and g.vy_q < 0) or ((y + 8) > 0xBF and g.vy_q > 0) then
            g.vy_q = -g.vy_q
        end
        if x + 16 < cam.x or x - 16 > cam.x + cam.view_width or y + 16 < cam.y or y - 16 > cam.y + cam.view_height then
            self:remove_part(g.name)
            table.remove(ghosts, i)
        else
            local gp = self:get_part(g.name)
            if gp then gp:set_pos(x, y) end
        end
    end
end

local function bounce_orb_screen(self, o)
    local cam_x = (sa3 and sa3.camera and sa3.camera.x) or 0
    local cam_y = (sa3 and sa3.camera and sa3.camera.y) or 0
    local vw, vh = view_width(), view_height()
    local wx_px = q_to_px(o.x_q)
    local wy_px = q_to_px(o.y_q)
    local sx = wx_px - cam_x
    local sy = wy_px - cam_y
    local bounced = 0
    -- Orbs bounce off the top of the GBA screen (screenY <= 0, boss_final.c:1447-1452)
    local ceil_y = (vw == 240 and vh == 160) and cam_y or gba_view_top_y(self)
    if wy_px <= ceil_y and o.angle > 0x200 then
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
        local out_of_bounds
        if vw == 240 and vh == 160 then
            out_of_bounds = (sy > (vh + 19) or sx <= -20 or sx > (vw + 19))
        else
            local floor_cull_y = ((vh < 160) and 216 or math.min(cam_y + vh, 216)) + 19
            local left_cull_x = (self.origin_x or 1656) - 140
            local right_cull_x = (self.origin_x or 1656) + 139
            out_of_bounds = (wy_px > floor_cull_y or wx_px <= left_cull_x or wx_px > right_cull_x)
            if (wx_px <= left_cull_x or wx_px > right_cull_x) and o.blink_timer == 0 then
                launch_orb_ghost(self, o)
            end
        end
        if out_of_bounds then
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
                local lives = self.hp or 0
                if o.blink_timer == 0 then
                    carry_riders_y(riders, dy_q)
                    if op then op:set_box("solid", ORB_SOLID_BOX) end
                    local rider_map = {}
                    for idx, p in ipairs(riders) do
                        rider_map[p] = true
                        if idx == 1 and q_to_px(o.y_q) <= 32 and (p.invulnerable_frames or 0) == 0 and lives > 0 then
                            self:hurt_player(p)
                        end
                    end
                    if lives > 0 then
                        local ox, oy = q_to_f(o.x_q), q_to_f(o.y_q)
                        local qBottomY = o.y_q + q_from_px(ORB_SOLID_BOX.y2)
                        for _, p in ipairs(plist) do
                            if not rider_map[p] and p.y_q > qBottomY and (p.invulnerable_frames or 0) == 0 then
                                if player_hurtbox_overlaps(p, ox + ORB_SOLID_BOX.x1, oy + ORB_SOLID_BOX.y1,
                                    ox + ORB_SOLID_BOX.x2, oy + ORB_SOLID_BOX.y2) then
                                    self:hurt_player(p)
                                end
                            end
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
            self:play_sound("se.final_boss.beam") -- SFX_ELECTRIC_ARC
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

-- ---- Hand State Machines (BossFinalHand_ModeDeflectOrbs..BossFinalHand_ModeFallAway) ----

local function init_hand_state(self, side, state)
    local h = self.hands[side]
    if h.state == 3 then
        -- The hands leave the clap: nobody can be left in its caught hold.
        release_boss_held_players()
    end
    h.vx_q = 0
    h.vy_q = 0
    h.timer = 1
    h.sub_state = 0
    h.state = state
    h.target_orb = 0
    h.hurt_enabled = 1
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
            h.target_orb = hit
            h.sub_state = 10
        end
    elseif h.sub_state == 10 then
        local orb_idx = band(h.target_orb, 0x7F)
        local o = self.orbs[orb_idx]
        if not o or o.state == 0 then
            h.target_orb = 0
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
                h.target_orb = 0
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
        h.target_platform = 0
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
        if band(h.target_platform, 0x80) ~= 0 then
            local tidx = band(h.target_platform, 0x7F) + 1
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
        self.hand_slam_active = true
        h.solid_now = true
        local old_y_q = h.y_q
        local riders = find_players_riding_box(plist, q_to_f(h.x_q), q_to_f(old_y_q), h.cur_box)
        h.y_q = h.y_q + h.vy_q
        local dy_q = old_y_q - h.y_q
        carry_riders_y(riders, dy_q)

        local tidx = band(h.target_platform, 0x7F) + 1
        local pl = self.platforms[tidx]
        if pl and pl.vy_q <= 0 then
            local diff_px = q_to_px(math.abs(h.y_q - pl.y_q))
            if diff_px < 20 then
                pl.vy_q = h.vy_q
                pl.state = 100
                self:play_sound("se.final_boss.charge") -- SFX_FINAL_BOSS_SMASH_PLATFORM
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
            h.hurt_enabled = 1
        end
    elseif h.sub_state == 120 then
        update_hand_box_for_mode(self, side, 1)
        self.hand_slam_active = true
        h.solid_now = true
        local old_y_q = h.y_q
        local riders = find_players_riding_box(plist, q_to_f(h.x_q), q_to_f(old_y_q), h.cur_box)
        h.y_q = h.y_q + h.vy_q
        local dy_q = old_y_q - h.y_q
        carry_riders_y(riders, dy_q)

        local top_y_q = self.body_y_q - q_from_px(64)
        if h.y_q <= top_y_q then
            for _, p in ipairs(riders) do
                p:set_flag(MOVE_FLAG_ON_ENTITY, false)
                if not p.dead then p:set_state("shared.ground") end
            end
            h.hurt_enabled = 0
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
            h.hurt_enabled = 1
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
            h.hurt_enabled = 0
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
        -- The closing hands are solid and shove anyone in their way toward the middle (boss_final.c:2160-2177)
        h.solid_now = true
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
                release_non_platform_riders(self, plist)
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
                        enter_caught_hold(p1)
                        p1.x_q = self.body_x_q
                        p1.y_q = h.y_q
                    end
                end
                self:play_sound("se.final_boss.shockwave") -- SFX_FINAL_BOSS_CLAP_A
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
                self:play_sound("se.final_boss.shield") -- SFX_FINAL_BOSS_CLAP_B
                self:screen_shake(0x800, 0x20, 0, -1, 0x91)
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
                        knock_out_of_hands(p1)
                    else
                        p1:hurt()
                        -- The hit can be refused (a mod cancelled it, or the stage is finishing); the hands
                        -- open regardless, so the player is never left in the empty caught hold.
                        if not p1.dead and p1.state == "final_boss_hand_grabbed" then
                            knock_out_of_hands(p1)
                        end
                    end
                end
                h.sub_state = 500
                h.hurt_enabled = 1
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
            h.hurt_enabled = 0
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
            h.hurt_enabled = 1
        end
        if done ~= 3 then return end
        h.timer = 10
        h.sub_state = 220
    elseif h.sub_state == 220 then
        h.timer = h.timer - 1
        if h.timer <= 0 then
            h.sub_state = 230
            h.hurt_enabled = 0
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
        h.hurt_enabled = 1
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

-- Exact GBA BossFinalHand_ModeGuardCockpit (Guard cockpit)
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
                self.task_phase = 10
            end
        else
            h.rot = band(h.rot + 8, 0x3FF)
            if h.rot == 0x100 then
                h.sub_state = 100
            end
        end
    end
end

-- Exact GBA BossFinalHand_ModeReturnToSides (Return to rest)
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
                self.task_phase = 100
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

-- Exact GBA BossFinalHand_ModeFallAway (Defeat fall)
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
        self.hand_slam_active = false
        local h = self.hands[side]
        update_hand_box_for_mode(self, side, 0)
        h.solid_now = false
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

        if h.hurt_enabled ~= 0 and lives > 0 then
            local b = h.cur_box
            local hx1, hy1 = q_to_f(h.x_q) + b[1], q_to_f(h.y_q) + b[2]
            local hx2, hy2 = q_to_f(h.x_q) + b[3], q_to_f(h.y_q) + b[4]
            local h_bottom_q = h.y_q + q_from_px(b[4])
            for _, p in ipairs(plist) do
                if not p.dead and (p.invulnerable_frames or 0) == 0 then
                    local colliding = band(p.move_state or 0, MOVE_FLAG_ON_ENTITY) ~= 0
                    if (not colliding) or (self.on_plat and self.on_plat[p]) then
                        if (not self.hand_slam_active) or (p.y_q > h_bottom_q) then
                            if player_hurtbox_overlaps(p, hx1, hy1, hx2, hy2) then
                                self:hurt_player(p)
                            end
                        end
                    end
                end
            end
        end

        local part = self:get_part(h.part_name)
        if part then
            part:set_pos(q_to_f(h.x_q), q_to_f(h.y_q))
            part:set_rotation((h.rot * 360.0) / 1024.0)
            part:set_scale(h.scale_x_q / 256.0, h.scale_y_q / 256.0)
            if h.solid_now and lives > 0 then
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
    self.task_timer = WAIT_BEFORE_RETURN[idx] or 30
    self.task_phase = 0
    self.attack_id = 5
end

-- ---- Combat States (kBossFinalAttackTable[0..5]) ----

local function combat_choose_attack(self)
    local r = rand32() % 10000
    local pinch = (self.hp or 0) <= (self.pinch_hp or 4)
    if not pinch then
        self.attack_id = NON_PINCH_ATTACKS[self.attack_order_index]
        self.attack_order_index = band(self.attack_order_index + 1, 3)
    else
        if r < 2500 then
            self.attack_id = 1
        elseif r < 5000 then
            self.attack_id = 2
        elseif r < 7500 then
            self.attack_id = 3
        else
            self.attack_id = 4
        end
    end
    self.task_timer = 1
    self.task_phase = 0
end

local function combat_attack_orbs(self, plist)
    local done_flag = false
    if self.task_phase == 0 then
        for i = 1, 3 do
            local o = self.orbs[i]
            o.state = 0
            o.x_q = self.body_x_q
            o.y_q = self.body_y_q - q_from_px(32)
        end
        self.attack_variant = band(rand32(), 1)
        self.sub_timer = 600
        self.task_timer = 1
        self.task_phase = 10
        init_hand_state(self, 0, 1)
        init_hand_state(self, 1, 1)
    elseif self.task_phase == 10 then
        if self.attack_variant == 0 then
            self.sub_timer = self.sub_timer - 1
            if self.sub_timer <= 0 then done_flag = true end
        elseif self.damage_phase ~= 0 then
            done_flag = true
        end
        if done_flag then
            for i = 1, 3 do
                if self.orbs[i].state == 1 then
                    self.orbs[i].stand_timer = 239
                end
            end
            self.task_timer = 60
            self.task_phase = 1000
        else
            self.task_timer = self.task_timer - 1
            if self.task_timer <= 0 then
                if not any_orb_near_spawn(self) then
                    spawn_orb(self)
                    self.task_timer = 60
                else
                    self.task_timer = 1
                end
            end
        end
    elseif self.task_phase == 1000 then
        self.task_timer = self.task_timer - 1
        if self.task_timer <= 0 then
            init_hand_state(self, 0, 5)
            init_hand_state(self, 1, 5)
            begin_return_guard(self)
        end
    end
    update_orbs(self, plist)
end

local function combat_attack_plat_slam(self)
    if self.task_phase == 0 then
        init_hand_state(self, 0, 2)
        init_hand_state(self, 1, 2)
        self.task_timer = 240
        self.step_count = 1
        self.task_phase = 10
    elseif self.task_phase == 10 then
        self.task_timer = self.task_timer - 1
        if self.task_timer <= 0 then self.task_phase = 20 end
    elseif self.task_phase == 20 then
        self.hand_combo_id = band(math.floor((rand32() % 10000) / 4), 3)
        if self.hand_combo_id == 0 then
            self.hands[0].target_platform = 0x80; self.hands[1].target_platform = 0x82
        elseif self.hand_combo_id == 1 then
            self.hands[0].target_platform = 0x80; self.hands[1].target_platform = 0x83
        elseif self.hand_combo_id == 2 then
            self.hands[0].target_platform = 0x81; self.hands[1].target_platform = 0x82
        else
            self.hands[0].target_platform = 0x81; self.hands[1].target_platform = 0x83
        end
        self.task_phase = 100
    elseif self.task_phase == 100 then
        if self.hands[0].sub_state == 1000 and self.hands[1].sub_state == 1000 then
            self.step_count = self.step_count + 1
            self.task_phase = 200
        end
    elseif self.task_phase == 200 then
        self.hands[0].sub_state = 300
        self.hands[1].sub_state = 300
        self.task_phase = 500
    elseif self.task_phase == 500 then
        if self.hands[0].sub_state == 350 and self.hands[1].sub_state == 350 then
            self.task_phase = 1000
        end
    elseif self.task_phase == 1000 then
        init_hand_state(self, 0, 5)
        init_hand_state(self, 1, 5)
        begin_return_guard(self)
    end
end

local function combat_attack_clap(self)
    if self.task_phase == 0 then
        init_hand_state(self, 0, 3)
        init_hand_state(self, 1, 3)
        self.task_timer = 1
        self.step_count = 0
        self.task_phase = 10
    elseif self.task_phase == 10 then
        if self.hands[0].sub_state == 1000 and self.hands[1].sub_state == 1000 then
            self.task_phase = 1000
        end
    elseif self.task_phase == 1000 then
        init_hand_state(self, 0, 5)
        init_hand_state(self, 1, 5)
        begin_return_guard(self)
    end
end

local function combat_attack_zoom_punch(self, plist)
    if self.task_phase == 0 then
        init_hand_state(self, 0, 4)
        init_hand_state(self, 1, 4)
        self.task_timer = 1
        self.step_count = 0
        self.task_phase = 10
    elseif self.task_phase == 10 then
        if self.hands[0].sub_state == 110 and self.hands[1].sub_state == 110 then
            self.task_timer = 30
            self.task_phase = 100
        end
    elseif self.task_phase == 100 then
        self.task_timer = self.task_timer - 1
        if self.task_timer <= 0 then
            self.task_phase = 110
        end
        if self.task_timer == 10 then
            if self.step_count == 0 and plist[1] then
                if view_width() == 240 then
                    local cam_x = (sa3 and sa3.camera and sa3.camera.x) or 0
                    local psx = q_to_px(plist[1].x_q) - cam_x
                    self.attack_variant = (psx <= (view_center_x() - 1)) and 0 or 1
                else
                    self.attack_variant = (q_to_px(plist[1].x_q) <= ((self.origin_x or 1656) - 1)) and 0 or 1
                end
            end
            local hand_side = PUNCH_SEQ[self.attack_variant][self.step_count]
            aim_punch_hand(self, hand_side, plist)
        end
    elseif self.task_phase == 110 then
        if self.hands[0].sub_state == 110 and self.hands[1].sub_state == 110 then
            self.step_count = self.step_count + 1
            if self.step_count <= 2 then
                self.task_timer = 30
                self.task_phase = 100
            else
                -- Note: matches boss_final.c:1120 (phase = 0x1FE = 510, timer = 60)
                self.task_phase = 510
                self.task_timer = 60
            end
        end
    elseif self.task_phase == 500 then
        if self.hands[0].sub_state == 1000 and self.hands[1].sub_state == 1000 then
            self.task_phase = 1000
        end
    elseif self.task_phase == 510 then
        self.task_timer = self.task_timer - 1
        if self.task_timer <= 0 then
            self.task_phase = 1000
        end
    elseif self.task_phase == 1000 then
        init_hand_state(self, 0, 5)
        init_hand_state(self, 1, 5)
        begin_return_guard(self)
    end
end

local function combat_wait_return(self)
    if self.task_phase == 10 then
        self.task_timer = self.task_timer - 1
        if self.task_timer <= 0 then
            self.task_phase = 20
            init_hand_state(self, 0, 10)
            init_hand_state(self, 1, 10)
        end
    elseif self.task_phase == 100 then
        self.task_timer = 1
        self.task_phase = 0
        self.attack_id = 0
    end
end

-- Exact GBA BossFinal_UpdateDamage (Hit shake/flash & Defeat sequence)
local function update_damage_and_defeat(self, plist)
    if self.damage_phase == 0 then
        local vulnerable = (self.main_phase == "combat" and self.attack_id >= 1 and self.attack_id <= 4)
        local gl = self:get_part("core_glass")
        if gl then
            if vulnerable then
                if self.register_homing_target then
                    self:register_homing_target(q_to_px(self.cockpit_x_q), q_to_px(self.cockpit_y_q))
                end
                gl:set_box("hurtbox", GLASS_BOX)
                gl:set_box("attack", GLASS_BOX)
            else
                gl:set_box("hurtbox", nil)
                gl:set_box("attack", nil)
            end
        end
    elseif self.damage_phase == 1 then
        local gl = self:get_part("core_glass")
        if gl then
            gl:set_box("hurtbox", nil)
            gl:set_box("attack", nil)
        end
        self.damage_timer = self.damage_timer - 1
        if self.damage_timer <= 0 then
            trigger_body_motion(self, 1)
            if (self.hp or 0) > 0 then
                set_eggman_anim(self, 0)
                self.damage_phase = 0
            else
                self.damage_timer = 60
                set_eggman_anim(self, 0)
                self.damage_phase = 100
            end
        end
    elseif self.damage_phase == 100 then
        self.damage_timer = self.damage_timer - 1
        if self.damage_timer <= 0 then
            for _, p in ipairs(plist) do
                if p.dead and p.y < 230 then
                    self.damage_timer = 4
                    return
                end
            end
            if sa3 and sa3.stage then sa3.stage.state = 4 end
            trigger_body_motion(self, 10)
            self:screen_shake(0x800, 4, 0, -1, 0xD3)
            self.task_timer = WAIT_BEFORE_RETURN[0]
            self.task_phase = 0
            self.attack_id = 5
            init_hand_state(self, 0, 11)
            init_hand_state(self, 1, 11)
            for i = 1, 3 do
                local o = self.orbs[i]
                o.state = 0
                local op = self:get_part(o.part_name)
                if op then
                    op:set_visible(false)
                    op:set_box("solid", nil)
                end
            end
            remove_orb_ghosts(self)
            set_eggman_anim(self, 3)
            self:play_sound("se.boss_hit") -- 0x221
            fire_boss_event(self, 150)
            fire_boss_event(self, 0)
            self.damage_phase = 200
        end
    elseif self.damage_phase == 200 then
        if (self.damage_timer % 2) == 1 then
            local ang = rand32() % 1024
            local rad = rand32() % 48
            local ox = q_to_px(math.floor((cos_q14(ang) * rad) / 0x40))
            local oy = q_to_px(math.floor((sin_q14(ang) * rad) / 0x40))
            escape.spawn_effect_particle(self, 7, q_to_px(self.body_x_q) + ox, q_to_px(self.body_y_q) + oy - 48,
                0x300, ang, 30, 0)
        end
        self.damage_timer = self.damage_timer + 1
        if band(self.damage_timer, 0x3F) == 0 then
            self:play_sound("se.boss_hit") -- 0x221
        end
        if self.body_mode ~= 0 then return end
        self.damage_phase = 210
        self.damage_timer = 60
        fire_boss_event(self, 10)
    elseif self.damage_phase == 210 then
        for _, p in ipairs(get_players()) do
            p.idle_frames = 0x168
        end
        self.damage_timer = self.damage_timer - 1
        if self.damage_timer <= 0 then
            self.damage_timer = 180
            self.damage_phase = 220
            self:play_sound("se.boss_hit")
            sa3.audio.music.stop(320 / 60)
        end
    elseif self.damage_phase == 220 then
        for _, p in ipairs(get_players()) do
            p.idle_frames = 0x168
        end
        if (self.damage_timer % 2) == 1 then
            local ang = band(rand32(), 0xFF) + 0x280
            local rad = rand32() % 48
            local ox = q_to_px(math.floor((cos_q14(ang) * rad) / 0x40))
            local oy = q_to_px(math.floor((sin_q14(ang) * rad) / 0x40))
            local spd = bor(0x400, q_from_px(band(rad, 3)))
            escape.spawn_effect_particle(self, 7, q_to_px(self.body_x_q) + ox, q_to_px(self.body_y_q) + oy - 96,
                spd, ang, 30, 0)
        end
        if band(self.damage_timer, 0x3F) == 0 then
            self:play_sound("se.boss_hit")
        end
        if self.damage_timer == 0x3C then
            self.cs_bld_y = 0
            if sa3 and sa3.stage_fx and sa3.stage_fx.set_blend then
                sa3.stage_fx.set_blend(0x3FBF, 8, 0)
            end
        elseif self.damage_timer <= 0x3B and band(self.damage_timer, 1) ~= 0 and (self.cs_bld_y or 0) < 0x10 then
            self.cs_bld_y = (self.cs_bld_y or 0) + 1
            if sa3 and sa3.stage_fx and sa3.stage_fx.set_blend then
                sa3.stage_fx.set_blend(0x3FBF, 8, self.cs_bld_y)
            end
        end
        self.damage_timer = self.damage_timer - 1
        if self.damage_timer <= 0 then
            self.damage_timer = 0x3C
            self.damage_phase = 1000
            return true
        end
        return false
    elseif self.damage_phase == 1000 then
        self.damage_timer = self.damage_timer - 1
        if self.damage_timer <= 0 then
            self.hurt_anim_timer = 0
            apply_hit_flash(self, false)
            self.bg0_hidden = true
            if self.set_bg0_scroll then
                self:set_bg0_scroll(0, 0, false)
            end
            for _, pname in ipairs({ "eggman", "core_glass", "hand_l", "hand_r", "orb_1", "orb_2", "orb_3" }) do
                local pt = self:get_part(pname)
                if pt then
                    pt:set_visible(false)
                    pt:set_box("solid", nil)
                    pt:set_box("hurtbox", nil)
                    pt:set_box("attack", nil)
                end
            end
            self:clear_projectiles()
            if sa3 and sa3.stage and sa3.stage.game_mode == 0 and plist[1] and plist[2] then
                plist[2]:set_flag(MOVE_FLAG_DEAD, false)
                plist[2]:set_state("shared.ground")
                plist[2].x_q = plist[1].x_q
                plist[2].y_q = plist[1].y_q
                plist[2].layer = plist[1].layer
            end
            self.task_timer = 1
            self.task_phase = 0
            self.main_phase = "post_boss_cutscene"
            return true
        end
        return true
    end
    return false
end

-- ---- Post-Boss Cutscenes (048cca61: boss_final.c:2981-4160 & boss_extra.c:1788-1915) ----

-- ExtraBoss_MeetsEnableConditions (stage_clear_results.c:2361-2369): Sonic leads, plus the save conditions.
-- char_id is the character's string id.
local function met_extra_boss_unlock(p1)
    local leader_id = (p1 and p1.char_id) or ""
    if sa3 and sa3.campaigns and sa3.campaigns.check_extra_boss_unlock then
        return sa3.campaigns.check_extra_boss_unlock(leader_id) == true
    end
    if not (sa3 and sa3.emeralds and sa3.emeralds.all and sa3.emeralds.all()) then
        return false
    end
    return leader_id == "sonic"
end

local function spawn_cs_sprite(list, opts)
    if not (sa3 and sa3.sprites and sa3.sprites.spawn) then return nil end
    local spr = sa3.sprites.spawn(opts)
    if spr then list[#list + 1] = spr end
    return spr
end

local function destroy_cs_sprite(list, spr)
    if not spr then return end
    for i = 1, #list do
        if list[i] == spr then
            table.remove(list, i)
            break
        end
    end
    if spr.destroy then spr:destroy() end
end

local function fire_cutscene_player_event(self, code, plist)
    local p1, p2 = plist[1], plist[2]
    if not p1 or p1.dead then return end
    if code == 1 then
        if sa3 and sa3.stage then sa3.stage.rings = 0 end
        p1:set_flag(MOVE_FLAG_FACING_LEFT, false)
        if p2 then
            p2:set_flag(MOVE_FLAG_FACING_LEFT + MOVE_FLAG_DEAD, false)
            p2.ground_speed_q = 0
            p2.speed_x_q = 0
            p2.speed_y_q = 0
            p2.invulnerable_frames = 0
            p2:set_state("shared.ground")
            p2.x_q = q_from_px(1624)
            p2.y_q = q_from_px(179)
            p2:set_flag(MOVE_FLAG_ON_ENTITY, true)
        end
        p1.ground_speed_q = 0
        p1.speed_x_q = 0
        p1.speed_y_q = 0
        p1.invulnerable_frames = 0
        p1:set_state("shared.ground")
        p1.x_q = q_from_px(1656)
        p1.y_q = q_from_px(179)
        p1:set_flag(MOVE_FLAG_ON_ENTITY, true)
    elseif code == 2 then
        for _, p in ipairs(plist) do
            p:set_flag(MOVE_FLAG_IGNORE_INPUT, false)
        end
    elseif code == 100 then
        p1:set_state("super_sonic_transform")
    elseif code == 200 and p2 then
        p2.speed_x_q = 0
        p2.speed_y_q = 0
        p2:set_state("super_sonic_transform_hold")
    end
end

local function knockback_player_cutscene(self, p)
    if not p then return end
    if p.set_state then
        p:set_state("shared.hurt_knockback")
    else
        p.invulnerable_frames = 120
        p:set_anim("hit")
        p.speed_x_q = (band(p.move_state or 0, MOVE_FLAG_FACING_LEFT) ~= 0) and 0x180 or -0x180
        p.speed_y_q = -0x300
    end
end

local function cleanup_post_boss_cutscene(self)
    local cs = self.cs
    if not cs then return end
    for i = #cs.sprites, 1, -1 do
        local s = cs.sprites[i]
        if s and s.destroy then s:destroy() end
    end
    cs.sprites = {}
    self.cs = nil
    if sa3 and sa3.stage_fx then
        if sa3.stage_fx.clear_win then sa3.stage_fx.clear_win() end
        if sa3.stage_fx.clear_blend then sa3.stage_fx.clear_blend() end
    end
end

local SCENE_CAM_Y = 56 -- GBA floor max_y (216) - 160
local EXTRA_SCENE_CX = 2136 -- GBA Extra Ending camera center (2016 + 120)

local function init_cutscene_actors(self, extra_mode)
    local vw, vh = view_width(), view_height()
    local cam_x = (sa3 and sa3.camera and sa3.camera.x) or 1536
    local cam_y = (sa3 and sa3.camera and sa3.camera.y) or 0
    local cx = (vw == 240 and vh == 160) and (cam_x + 120) or (self.origin_x or 1656)
    local base_y = (vw == 240 and vh == 160) and cam_y or SCENE_CAM_Y
    local base_h = (vw == 240 and vh == 160) and vh or 160
    local cs = {
        extra_mode = extra_mode,
        sprites = {},
        timer = 0,
        em = {
            mode = extra_mode,
            emeralds_visible = 0,
            ring_angle = 0,
            q_radius_x = 0,
            q_radius_y = 0,
            emerald_phase = 0,
            emerald_timer = 0,
            script_timer = 1,
            script_phase = 0,
            keys_player1 = 0,
            keys_player2 = 0,
            items = {},
        },
        esc = {
            arg0 = extra_mode,
            rot = 0,
            slots = {},
        },
        ult = nil,
    }

    for i = 1, 7 do
        local spr = spawn_cs_sprite(cs.sprites, {
            anim = "chaos_emeralds",
            variant = i - 1,
            world_space = true,
            x = cx,
            y = base_y,
            priority = 1,
            oam_order = 10,
            visible = false,
        })
        cs.em.items[i] = { x_q = 0, y_q = 0, vx_q = 0, vy_q = 0, spr = spr }
    end

    local start_state = (extra_mode ~= 0) and 1000 or 0
    for i = 0, 2 do
        local wx = (i ~= 2) and cx or (cx + 20)
        local wy = (i ~= 2) and (base_y + base_h + 20) or (base_y + base_h + 52)
        cs.esc.slots[i] = {
            x_q = q_from_px(wx),
            y_q = q_from_px(wy),
            vx_q = 0,
            vy_q = 0,
            timer = 1,
            sub = 0,
            state = start_state,
        }
    end
    cs.esc.egg_spr = spawn_cs_sprite(cs.sprites, {
        anim = "eggman_side",
        variant = 4,
        world_space = true,
        x = cx,
        y = base_y + base_h + 20,
        priority = 1,
        oam_order = 21,
    })
    cs.esc.mob_spr = spawn_cs_sprite(cs.sprites, {
        anim = "neo_eggmobile",
        variant = 0,
        world_space = true,
        x = cx,
        y = base_y + base_h + 20,
        priority = 1,
        oam_order = 22,
    })
    cs.esc.gem_spr = spawn_cs_sprite(cs.sprites, {
        anim = "gemerl_hover_away",
        variant = 0,
        world_space = true,
        x = cx + 20,
        y = base_y + base_h + 52,
        priority = 1,
        oam_order = 20,
    })
    self.cs = cs
end

local function init_cutscene_ult_gemerl(self)
    local cs = self.cs
    if not cs then return end
    local vw, vh = view_width(), view_height()
    local cam_x = (sa3 and sa3.camera and sa3.camera.x) or 1800
    local cam_y = (sa3 and sa3.camera and sa3.camera.y) or 0
    local cx = (vw == 240 and vh == 160) and (cam_x + 120) or EXTRA_SCENE_CX
    local cy = (vw == 240 and vh == 160) and (cam_y + 80) or (SCENE_CAM_Y + 80)
    local ult = {
        x_q = q_from_px(cx),
        y_q = q_from_px(cy),
        base_x_q = q_from_px(cx),
        base_y_q = q_from_px(cy),
        off_x_q = 0,
        off_y_q = 0,
        vx_q = 0,
        vy_q = 0,
        motion_mode = 0,
        orbit_angle = 0,
        orbit_radius = 0,
        step = 0,
        timer = 1,
        arm_length_0 = 0,
        arm_length_1 = 0,
        claw2_spd = 0,
        arm_curl_0 = 0,
        arm_curl_1 = 0,
        claw_pos = {},
        nodes = {},
        node_sprs = {},
        claw_sprs = {},
    }
    ult.body_spr = spawn_cs_sprite(cs.sprites, {
        anim = "boss_extra_body",
        variant = 0,
        world_space = true,
        x = cx,
        y = cy,
        priority = 1,
        oam_order = 10,
    })
    local ang = 0x80
    for i = 0, 3 do
        local ox_q = math.floor((cos_q14(ang) * 28) / 0x40)
        local oy_q = math.floor((sin_q14(ang) * 28) / 0x40)
        ult.claw_pos[i] = { x_q = ult.x_q + ox_q, y_q = ult.y_q + oy_q, rot = ang }
        ult.claw_sprs[i] = spawn_cs_sprite(cs.sprites, {
            anim = "boss_extra_claw",
            variant = (i == 2) and 1 or 0,
            world_space = true,
            x = q_to_f(ult.claw_pos[i].x_q),
            y = q_to_f(ult.claw_pos[i].y_q),
            priority = 1,
            oam_order = 18,
            rotation = (i == 2) and ((band(ang - 0x280, 0x3FF) * 360.0) / 1024.0) or 0,
        })
        ult.nodes[i] = {}
        ult.node_sprs[i] = {}
        for j = 0, 5 do
            ult.nodes[i][j] = { x_q = ult.x_q, y_q = ult.y_q }
            if i == 2 then
                ult.node_sprs[i][j] = spawn_cs_sprite(cs.sprites, {
                    anim = "boss_extra_arm_node",
                    variant = 0,
                    world_space = true,
                    x = cx,
                    y = cy,
                    priority = 1,
                    oam_order = 19,
                })
            end
        end
        ang = band(ang + 0x100, 0x3FF)
    end
    cs.ult = ult
end

local function update_cutscene_emeralds_motion(self, cs, p1)
    local em = cs.em
    local vw, vh = view_width(), view_height()
    local cam_x = (sa3 and sa3.camera and sa3.camera.x) or 1536
    local cam_y = (sa3 and sa3.camera and sa3.camera.y) or 0
    local cx = (vw == 240 and vh == 160) and (cam_x + 120) or EXTRA_SCENE_CX
    local base_y = (vw == 240 and vh == 160) and cam_y or SCENE_CAM_Y

    if em.emerald_phase == 10 then
        for i = 1, 7 do
            local it = em.items[i]
            it.x_q = q_from_px(cx)
            it.y_q = p1 and p1.y_q or q_from_px(179)
            it.vx_q = EMERALD_INIT_VEL[i][1]
            it.vy_q = EMERALD_INIT_VEL[i][2]
        end
        em.emeralds_visible = 1
        em.emerald_phase = 20
    elseif em.emerald_phase == 20 then
        local landed = 0
        for i = 1, 7 do
            local it = em.items[i]
            if q_to_px(it.y_q) >= 0xBC then
                it.y_q = q_from_px(0xBC)
                landed = landed + 1
            else
                it.x_q = it.x_q + it.vx_q
                it.vy_q = it.vy_q + 0x2A
                it.y_q = it.y_q + it.vy_q
            end
        end
        if landed == 7 then
            em.emerald_timer = 0xB4
            em.emerald_phase = 30
        end
    elseif em.emerald_phase == 30 then
        em.emerald_timer = em.emerald_timer - 1
        if em.emerald_timer <= 0 then
            for i = 1, 7 do
                em.items[i].vy_q = math.floor(EMERALD_INIT_VEL[i][2] / 8)
            end
            em.emerald_phase = 40
        end
    elseif em.emerald_phase == 40 then
        for i = 1, 7 do
            local it = em.items[i]
            it.y_q = it.y_q + it.vy_q
        end
        if (self.cs_bld_y or 0) >= 0x10 then
            em.emeralds_visible = 0
            em.emerald_phase = 1000
        end
    elseif em.emerald_phase == 100 then
        em.ring_angle = 0
        em.q_radius_y = 0x7800
        em.q_radius_x = em.q_radius_y * 4
        em.orbit_cx_q = q_from_px(cx)
        em.orbit_cy_q = q_from_px(base_y + 104)
        local r7 = 0
        for i = 1, 7 do
            local it = em.items[i]
            it.x_q = math.floor((cos_q14(r7) * em.q_radius_x) / 0x4000) + em.orbit_cx_q
            it.y_q = math.floor((sin_q14(r7) * em.q_radius_y) / 0x4000) + em.orbit_cy_q
            r7 = band(r7 + 146, 0x3FF)
        end
        em.emeralds_visible = 1
        em.emerald_phase = 110
    elseif em.emerald_phase == 110 then
        em.ring_angle = band(em.ring_angle - 8, 0x3FF)
        em.q_radius_y = em.q_radius_y - 0x40
        if q_to_px(em.q_radius_y) <= 8 then em.q_radius_y = q_from_px(8) end
        em.q_radius_x = em.q_radius_y * 4
        local r7 = em.ring_angle
        for i = 1, 7 do
            local it = em.items[i]
            it.x_q = math.floor((cos_q14(r7) * em.q_radius_x) / 0x4000) + em.orbit_cx_q
            it.y_q = math.floor((sin_q14(r7) * em.q_radius_y) / 0x4000) + em.orbit_cy_q
            if it.spr then
                it.spr.oam_order = (r7 < 0x200) and 8 or 19
            end
            r7 = band(r7 + 0x92, 0x3FF)
        end
    end

    for i = 1, 7 do
        local it = em.items[i]
        if it.spr then
            it.spr.visible = (em.emeralds_visible ~= 0)
            it.spr.x = q_to_f(it.x_q)
            it.spr.y = q_to_f(it.y_q)
        end
    end
end

local function update_cutscene_emeralds(self, cs, plist)
    local em = cs.em
    local p1, p2 = plist[1], plist[2]
    em.keys_player1 = 0
    em.keys_player2 = 0
    local jump_btn = (sa3 and sa3.stage and sa3.stage.jump_button) or 1

    if em.mode == 0 then
        -- BossFinalEmeralds_ScriptWalkAndJump (Normal Ending run to Altar Emerald)
        if em.script_phase == 0 then
            em.script_timer = 0x172
            em.script_phase = 10
        elseif em.script_phase == 10 then
            em.script_timer = em.script_timer - 1
            if em.script_timer <= 0 then
                em.script_timer = 0xB4
                em.script_phase = 100
            end
        elseif em.script_phase == 100 then
            em.keys_player1 = bor(em.keys_player1, DPAD_RIGHT)
            if em.script_timer <= 0x95 then
                em.keys_player2 = bor(em.keys_player2, DPAD_RIGHT)
            end
            em.script_timer = em.script_timer - 1
            if em.script_timer <= 0 then
                em.script_phase = 300
            end
        elseif em.script_phase == 300 and p1 then
            if q_to_px(p1.x_q) > 0x898 then
                em.keys_player1 = bor(em.keys_player1, DPAD_LEFT)
            end
            if q_to_px(p1.x_q) > 0x8CB and band(p1.move_state or 0, MOVE_FLAG_FACING_LEFT) ~= 0 then
                em.script_timer = 0x3C
                p1.ground_speed_q = 0
                p1.speed_x_q = 0
                p1.speed_y_q = 0
                p1:set_state("shared.ground")
                em.script_phase = 310
            end
        elseif em.script_phase == 310 then
            em.script_timer = em.script_timer - 1
            if em.script_timer <= 0 then
                em.script_timer = 0x14
                em.script_phase = 320
            end
            if p2 and q_to_px(p2.x_q) > 0x897 and p2.speed_x_q ~= 0 then
                p2.ground_speed_q = 0
                p2.speed_x_q = 0
                p2.speed_y_q = 0
                p2:set_state("shared.ground")
            end
        elseif em.script_phase == 320 and p1 then
            em.keys_player1 = bor(em.keys_player1, DPAD_RIGHT)
            em.script_timer = em.script_timer - 1
            if em.script_timer <= 0 then
                em.keys_player1 = bor(em.keys_player1, jump_btn)
                em.script_phase = 330
            end
        elseif em.script_phase == 330 and p1 then
            em.keys_player1 = bor(em.keys_player1, bor(DPAD_RIGHT, jump_btn))
            if q_to_px(p1.x_q) >= 0x910 then
                p1.speed_x_q = I.asr(-p1.speed_x_q, 1)
                p1.speed_y_q = -0x300
                p1:set_flag(MOVE_FLAG_ATTACK_REBOUND, true)
                p1:set_state("airborne_spin_ball")
                em.script_phase = 130
            end
        elseif em.script_phase == 130 and p1 then
            if q_to_px(p1.y_q) > 0xB0 and p1.speed_y_q > 0 then
                p1.ground_speed_q = 0
                p1.speed_x_q = 0
                p1.speed_y_q = 0
                p1:set_state("shared.ground")
                em.script_phase = 200
            end
        end
    else
        -- BossFinalEmeralds_ScriptSuperTransform (Extra Boss Unlock Super Sonic transformation)
        if sa3 and sa3.stage then sa3.stage.state = 9 end
        local vw, vh = view_width(), view_height()
        local cam_x = (sa3 and sa3.camera and sa3.camera.x) or 1800
        local cam_y = (sa3 and sa3.camera and sa3.camera.y) or 0
        local cx = (vw == 240 and vh == 160) and (cam_x + 120) or EXTRA_SCENE_CX
        local base_y = (vw == 240 and vh == 160) and cam_y or SCENE_CAM_Y

        if em.script_phase == 0 then
            em.script_timer = 0x181
            em.script_phase = 10
        elseif em.script_phase == 10 then
            em.script_timer = em.script_timer - 1
            if em.script_timer <= 0 then
                em.script_timer = 0x87
                em.script_phase = 100
            end
        elseif em.script_phase == 100 then
            em.keys_player1 = bor(em.keys_player1, DPAD_RIGHT)
            if em.script_timer <= 0x45 then
                em.keys_player2 = bor(em.keys_player2, DPAD_RIGHT)
            end
            em.script_timer = em.script_timer - 1
            if em.script_timer <= 0 then
                em.script_phase = 110
            end
        elseif em.script_phase == 110 and p1 then
            if q_to_px(p1.x_q) > 0x85C then
                p1.ground_speed_q = 0
                p1.speed_x_q = 0
                p1.speed_y_q = 0
                p1:set_state("shared.ground")
                em.script_timer = 0xD6
                em.script_phase = 120
                fire_cutscene_player_event(self, 200, plist)
            end
        elseif em.script_phase == 120 and p1 then
            em.script_timer = em.script_timer - 1
            if em.script_timer <= 0 then
                knockback_player_cutscene(self, p1)
                self:play_sound("se.cutscene_flash") -- SFX_CREDITS_SCENE_A (0x29A)
                em.emerald_phase = 10
                em.script_phase = 130
            end
        elseif em.script_phase == 130 and p1 then
            if q_to_px(p1.x_q) <= 0x803 then
                p1:set_flag(MOVE_FLAG_FACING_LEFT, false)
                p1.ground_speed_q = 0
                p1.speed_x_q = 0
                p1.speed_y_q = 0
                p1.invulnerable_frames = 0
                p1:set_state("shared.ground")
                em.script_phase = 140
            end
        elseif em.script_phase == 140 then
            if (self.cs_bld_y or 0) == 0x10 then
                em.keys_player1 = bor(em.keys_player1, DPAD_DOWN)
                em.script_timer = 0x1A4
                em.script_phase = 500
            end
        elseif em.script_phase == 500 and p1 then
            em.script_timer = em.script_timer - 1
            if em.script_timer <= 0 then
                knockback_player_cutscene(self, p1)
                em.script_timer = 0xB4
                em.script_phase = 510
            end
        elseif em.script_phase == 510 and p1 then
            em.script_timer = em.script_timer - 1
            if em.script_timer <= 0 then
                em.script_phase = 520
                p1.invulnerable_frames = 0
            end
        elseif em.script_phase == 520 and p1 then
            em.keys_player1 = bor(em.keys_player1, DPAD_RIGHT)
            if q_to_px(p1.x_q) >= cx then
                fire_cutscene_player_event(self, 100, plist)
                p1.x_q = q_from_px(cx)
                em.script_timer = 0x3C
                em.script_phase = 530
                self:play_sound("se.stopping") -- SFX_STOPPING (0x73)
            end
        elseif em.script_phase == 530 and p1 then
            em.script_timer = em.script_timer - 1
            if em.script_timer <= 0 then
                p1:set_anim("super_sonic_transformation_1")
                em.script_timer = 0x1E0
                em.script_phase = 170
                em.emerald_phase = 100
                self:set_music("mus.ex_demo_2") -- 0x3D
            end
        elseif em.script_phase == 170 and p1 then
            em.script_timer = em.script_timer - 1
            if em.script_timer <= 0 then
                p1:set_anim("super_sonic_transformation_2")
                em.script_timer = 30
                em.script_phase = 171
            end
        elseif em.script_phase == 171 and p1 then
            em.script_timer = em.script_timer - 1
            if em.script_timer <= 0 then
                p1.speed_y_q = -0x80
                em.script_phase = 172
            end
        elseif em.script_phase == 172 and p1 then
            p1.y_q = p1.y_q + p1.speed_y_q
            if q_to_px(p1.y_q) <= (base_y + 0x64) then
                em.script_timer = 1
                em.script_phase = 180
            end
        elseif em.script_phase == 180 and p1 then
            em.script_timer = em.script_timer - 1
            if em.script_timer <= 0 then
                p1:set_anim("super_sonic_transformation_3")
                em.script_timer = 0x78
                em.script_phase = 190
            end
        elseif em.script_phase == 190 then
            em.script_timer = em.script_timer - 1
            if em.script_timer <= 0 then
                self.cs_bld_y = 0
                if sa3 and sa3.stage_fx and sa3.stage_fx.set_blend then
                    sa3.stage_fx.set_blend(0x3FBF, 8, 0)
                end
                em.script_timer = 1
                em.script_phase = 200
            end
        elseif em.script_phase == 200 then
            em.script_timer = em.script_timer - 1
            if em.script_timer <= 0 then
                em.script_timer = 4
                self.cs_bld_y = (self.cs_bld_y or 0) + 1
                if sa3 and sa3.stage_fx and sa3.stage_fx.set_blend then
                    sa3.stage_fx.set_blend(0x3FBF, 8, self.cs_bld_y)
                end
                if self.cs_bld_y == 0x10 then
                    em.emeralds_visible = 0
                    em.emerald_phase = 1000
                    em.script_timer = 0x3C
                    em.script_phase = 210
                end
            end
        elseif em.script_phase == 210 and p1 then
            em.script_timer = em.script_timer - 1
            if em.script_timer <= 0 then
                p1:set_anim("super_sonic_transformation_4")
                em.script_phase = 220
                self:play_sound("se.extra_boss.charge") -- SFX_FINAL_BOSS_DEFEATED
            end
        elseif em.script_phase == 220 then
            self.cs_bld_y = math.max(0, (self.cs_bld_y or 1) - 1)
            if self.cs_bld_y == 0 then
                if sa3 and sa3.stage_fx and sa3.stage_fx.clear_blend then
                    sa3.stage_fx.clear_blend()
                end
                em.script_timer = 120
                em.script_phase = 600
            elseif sa3 and sa3.stage_fx and sa3.stage_fx.set_blend then
                sa3.stage_fx.set_blend(0x3FBF, 8, self.cs_bld_y)
            end
        elseif em.script_phase == 600 and p1 then
            em.script_timer = em.script_timer - 1
            if em.script_timer <= 0 then
                p1:set_flag(MOVE_FLAG_FACING_LEFT, true)
                em.script_timer = 120
                em.script_phase = 230
            end
        elseif em.script_phase == 230 and p1 then
            em.script_timer = em.script_timer - 1
            if em.script_timer <= 0 then
                p1:set_flag(MOVE_FLAG_FACING_LEFT, false)
                p1:set_anim("super_sonic_transformation_5")
                em.script_timer = 0x1E
                em.script_phase = 240
            end
        elseif em.script_phase == 240 and p1 then
            em.script_timer = em.script_timer - 1
            if em.script_timer <= 0 then
                p1:set_anim("super_sonic_transformation_6")
                p1.speed_x_q = 0
                p1.speed_y_q = -0x200
                em.script_phase = 250
                self:play_sound("se.air_dash") -- SFX_AIR_DASH
            end
        elseif em.script_phase == 250 and p1 then
            p1.speed_y_q = p1.speed_y_q - 0x2A
            p1.y_q = p1.y_q + p1.speed_y_q
            if q_to_px(p1.y_q) < -16 then
                em.script_phase = 300
            end
        end
    end

    if p1 then
        local prev1 = p1.keys or 0
        p1.keys = em.keys_player1
        p1.keys_pressed = band(prev1 ~ em.keys_player1, em.keys_player1)
    end
    if p2 then
        local prev2 = p2.keys or 0
        p2.keys = em.keys_player2
        p2.keys_pressed = band(prev2 ~ em.keys_player2, em.keys_player2)
    end
    update_cutscene_emeralds_motion(self, cs, p1)
end

local function update_cutscene_eggman_and_gemerl(self, cs)
    local esc = cs.esc
    local s0 = esc.slots[0]
    local s1 = esc.slots[1]
    local s2 = esc.slots[2]
    local egg = esc.egg_spr
    local mob = esc.mob_spr
    local gem = esc.gem_spr
    local vw, vh = view_width(), view_height()
    local cam_y = (sa3 and sa3.camera and sa3.camera.y) or 0
    local base_y = (vw == 240 and vh == 160) and cam_y or SCENE_CAM_Y

    -- The scene ends, and its sprites go, once Eggman and Gemerl are both done (BossFinalEscape_TaskRun,
    -- boss_final.c:4002-4005). On the GBA that is below its screen; a taller view would still show them.
    if (s0.state == 200 and s2.state == 200) or (s0.state == 2000 and s2.state == 2000) then
        for _, key in ipairs({ "egg_spr", "mob_spr", "gem_spr" }) do
            if esc[key] then
                destroy_cs_sprite(cs.sprites, esc[key])
                esc[key] = nil
            end
        end
        return
    end

    if s0.state == 0 then
        s0.timer = 0x4B; s0.state = 10
    elseif s0.state == 10 then
        s0.timer = s0.timer - 1
        if s0.timer <= 0 then s0.vx_q = 0; s0.vy_q = -0x100; s0.state = 20 end
    elseif s0.state == 20 then
        s0.y_q = s0.y_q + s0.vy_q
        if q_to_px(s0.y_q) <= 110 then s0.timer = 0x28; s0.state = 30 end
    elseif s0.state == 30 then
        s0.timer = s0.timer - 1
        if s0.timer <= 0 then
            s0.vx_q = 0x180; s0.vy_q = 0; s0.state = 40
            if egg then egg.variant = 8; egg.flip_h = true end
            if mob then mob.flip_h = true end
            self:play_sound("voice.eggman.youre_going_to_pay_for_this")
        end
    elseif s0.state == 40 then
        s0.x_q = s0.x_q + s0.vx_q
        if q_to_px(s0.x_q) >= 2340 then
            s0.sub = 0; s0.timer = 0x20
            s0.vx_q = s0.x_q; s0.vy_q = s0.y_q
            s0.state = 50
            self:play_sound("voice.eggman.ow")
        elseif q_to_px(s0.x_q) > 0x833 then
            s0.vx_q = 0x180
        end
    elseif s0.state == 50 then
        local off = BODY_SHAKE_OFFSETS[s0.sub]
        s0.x_q = s0.vx_q + q_from_px(off[1])
        s0.y_q = s0.vy_q + q_from_px(off[2])
        s0.sub = (s0.sub + 1) % 8
        s0.timer = s0.timer - 1
        if s0.timer <= 0 then
            s0.vy_q = 0x80; s0.state = 100
            self:play_sound("se.boss_hit")
        end
    elseif s0.state == 100 then
        s0.sub = band(s0.sub + 8, 0x1FF)
        s0.x_q = s0.x_q + math.floor(sin_q14(s0.sub) / 0x40)
        s0.y_q = s0.y_q + s0.vy_q
        s0.timer = s0.timer + 1
        if s0.timer > 9 then
            if band(self.timer, 3) == 0 then
                local ang = band(rand32(), 0x3FF)
                local rad = rand32() % 16
                local ox = q_to_px(math.floor((cos_q14(ang) * rad) / 0x40))
                local oy = q_to_px(math.floor((sin_q14(ang) * rad) / 0x40))
                escape.spawn_effect_particle(self, 7, q_to_px(s0.x_q) + ox, q_to_px(s0.y_q) + oy, 0x100, 0x200, 30, 0)
            end
            if q_to_px(s0.x_q) <= 2454 and band(s0.timer, 0x3F) == 0 then
                self:play_sound("se.boss_hit")
            end
        end
        if s0.timer == 10 and egg then egg.variant = 4 end
        if q_to_px(s0.y_q) >= 250 then s0.state = 200 end
    elseif s0.state == 1000 then
        s0.timer = 75; s0.state = 1010
    elseif s0.state == 1010 then
        s0.timer = s0.timer - 1
        if s0.timer <= 0 then s0.vx_q = 0; s0.vy_q = -0x100; s0.state = 1020 end
    elseif s0.state == 1020 then
        s0.y_q = s0.y_q + s0.vy_q
        if q_to_px(s0.y_q) <= 0x6E then s0.timer = 0x28; s0.state = 1030 end
    elseif s0.state == 1030 then
        s0.timer = s0.timer - 1
        if s0.timer <= 0 then
            s0.vx_q = 0x180; s0.vy_q = 0; s0.state = 1040
            if egg then egg.variant = 8; egg.flip_h = true end
            if mob then mob.flip_h = true end
            self:play_sound("voice.eggman.youre_going_to_pay_for_this")
        end
    elseif s0.state == 1040 then
        s0.x_q = s0.x_q + s0.vx_q
        if q_to_px(s0.x_q) >= 2300 then
            s0.vx_q = -0x100
            if egg then egg.variant = 0; egg.flip_h = false end
            if mob then mob.flip_h = false end
            s0.state = 1050
        elseif q_to_px(s0.x_q) >= 2000 then
            s0.vx_q = 0x280
        end
    elseif s0.state == 1050 then
        s0.x_q = s0.x_q + s0.vx_q
        if q_to_px(s0.x_q) <= 2235 then s0.state = 1060 end
    elseif s0.state == 1070 then
        if egg then egg.variant = 8 end
        s0.state = 1060
    elseif s0.state == 1080 then
        if egg then egg.variant = 12; egg.oam_order = 10 end
        if mob then mob.variant = 5; mob.oam_order = 11 end
        esc.rot = 0x380
        s0.state = 1060
    elseif s0.state == 1100 then
        s0.vx_q = 0; s0.vy_q = 0x800; s0.state = 1110
    elseif s0.state == 1110 then
        s0.x_q = s0.x_q + s0.vx_q
        s0.y_q = s0.y_q + s0.vy_q
        if q_to_px(s0.y_q) >= (base_y + 121) then
            self:screen_shake(0x800, 0x40, 0, -1, 0x91)
            self:play_sound("voice.eggman.ow")
            s0.vy_q = -0x400; s0.state = 1120
        end
    elseif s0.state == 1120 then
        s0.vy_q = s0.vy_q + 0x2A
        s0.y_q = s0.y_q + s0.vy_q
        if esc.rot ~= 0x300 then esc.rot = esc.rot - 8 end
        if q_to_px(s0.y_q) >= (base_y + 0x79) and s0.vy_q > 0 then
            s0.vy_q = 0; s0.state = 1130
        end
    elseif s0.state == 1130 then
        s0.timer = 0x4E2; s0.state = 1140
    elseif s0.state == 1140 then
        s0.timer = s0.timer - 1
        if s0.timer <= 0 then s0.state = 1170 end
    elseif s0.state == 1170 then
        esc.rot = band(esc.rot + 8, 0x3FF)
        if esc.rot == 0 then s0.timer = 0xB4; s0.state = 1180 end
    elseif s0.state == 1180 then
        s0.timer = s0.timer - 1
        if s0.timer <= 0 then
            s0.vx_q = 0x400; s0.vy_q = -0x400; s0.state = 1190
            self:play_sound("se.air_dash")
        end
    elseif s0.state == 1190 then
        s0.x_q = s0.x_q + s0.vx_q
        s0.y_q = s0.y_q + s0.vy_q
        if s0.y_q < 0 then s0.state = 2000 end
    end
    s1.x_q = s0.x_q; s1.y_q = s0.y_q

    -- BossFinalEscape_UpdateGemerl: Gemerl
    if s2.state == 0 then
        s2.timer = 0x4B; s2.state = 10
    elseif s2.state == 10 then
        s2.timer = s2.timer - 1
        if s2.timer <= 0 then s2.vx_q = 0; s2.vy_q = -0x100; s2.state = 20 end
    elseif s2.state == 20 then
        s2.y_q = s2.y_q + s2.vy_q
        if q_to_px(s2.y_q) <= 0x8E then s2.timer = 0x28; s2.state = 30 end
    elseif s2.state == 30 then
        s2.timer = s2.timer - 1
        if s2.timer <= 0 then
            s2.vx_q = 0x180; s2.vy_q = 0; s2.state = 40
            if gem then gem.anim = "gemerl_hover_away"; gem.variant = 0; gem.flip_h = true end
        end
    elseif s2.state == 40 then
        s2.x_q = s2.x_q + s2.vx_q
        if q_to_px(s2.x_q) >= 2074 then s2.vx_q = 0x100; s2.state = 50 end
    elseif s2.state == 50 then
        s2.x_q = s2.x_q + s2.vx_q
        if q_to_px(s2.x_q) >= 2291 then s2.vx_q = 0; s2.vy_q = 0x80; s2.timer = 60; s2.state = 60 end
    elseif s2.state == 60 then
        s2.y_q = s2.y_q + s2.vy_q
        if q_to_px(s2.y_q) >= 180 then
            if gem then gem.anim = "gemerl_dash"; gem.variant = 1 end
            s2.timer = 0x14; s2.state = 70
        end
    elseif s2.state == 70 then
        s2.timer = s2.timer - 1
        if s2.timer <= 0 then
            s2.timer = 0x3C; s2.state = 80
            if gem then gem.anim = "gemerl_idle"; gem.variant = 0 end
        end
    elseif s2.state == 80 then
        s2.timer = s2.timer - 1
        if s2.timer <= 0 then
            s2.timer = 0x96; s2.state = 90
            if gem then gem.anim = "gemerl_dash"; gem.variant = 2; gem.flip_h = false end
        end
    elseif s2.state == 90 then
        s2.timer = s2.timer - 1
        if s2.timer <= 0 then
            s2.vx_q = 0x100; s2.vy_q = -0x400; s2.state = 100
            if gem then gem.anim = "gemerl_hover_away"; gem.variant = 0; gem.flip_h = true end
            self:play_sound("se.jump")
        end
    elseif s2.state == 100 then
        s2.vy_q = s2.vy_q + 0x2A
        s2.x_q = s2.x_q + s2.vx_q
        s2.y_q = s2.y_q + s2.vy_q
        if q_to_px(s2.y_q) >= 250 then s2.state = 200 end
    elseif s2.state == 1000 then
        s2.timer = 0x4B; s2.state = 1010
    elseif s2.state == 1010 then
        s2.timer = s2.timer - 1
        if s2.timer <= 0 then s2.vx_q = 0; s2.vy_q = -0x100; s2.state = 1020 end
    elseif s2.state == 1020 then
        s2.y_q = s2.y_q + s2.vy_q
        if q_to_px(s2.y_q) <= 142 then s2.timer = 0x28; s2.state = 1030 end
    elseif s2.state == 1030 then
        s2.timer = s2.timer - 1
        if s2.timer <= 0 then
            s2.vx_q = 0x180; s2.vy_q = 0; s2.state = 1040
            if gem then gem.anim = "gemerl_hover_away"; gem.variant = 0; gem.flip_h = true end
        end
    elseif s2.state == 1040 then
        s2.x_q = s2.x_q + s2.vx_q
        if q_to_px(s2.x_q) >= 2220 then
            s2.vx_q = 0; s2.vy_q = 0x200; s2.timer = 0x3C; s2.state = 1050
        elseif q_to_px(s2.x_q) >= 1900 then
            s2.vx_q = 0x200
        end
    elseif s2.state == 1050 then
        s2.y_q = s2.y_q + s2.vy_q
        if q_to_px(s2.y_q) >= 180 then
            if gem then gem.anim = "gemerl_dash"; gem.variant = 1 end
            s2.timer = 0x14; s2.state = 1060
        end
    elseif s2.state == 1060 then
        s2.timer = s2.timer - 1
        if s2.timer <= 0 then
            s2.timer = 0xB4; s2.state = 1070
            if gem then gem.anim = "gemerl_sniff"; gem.variant = 0 end
        end
    elseif s2.state == 1070 then
        s2.timer = s2.timer - 1
        if s2.timer <= 0 then
            s2.timer = 0xA; s2.state = 1075
            if gem then gem.anim = "gemerl_dash"; gem.variant = 0; gem.flip_h = false end
            self:play_sound("se.gemerl.warp")
        elseif band(s2.timer, 0x3F) == 0 then
            self:play_sound("se.gemerl.attack")
        end
    elseif s2.state == 1075 then
        s2.timer = s2.timer - 1
        if s2.timer <= 0 then s2.vx_q = -0x400; s2.state = 1080 end
    elseif s2.state == 1080 then
        s2.x_q = s2.x_q + s2.vx_q
        if q_to_px(s2.x_q) <= 2140 then
            if gem then gem.anim = "gemerl_sniff"; gem.variant = 0 end
            s2.vx_q = 0; s2.vy_q = 0; s2.timer = 0x78; s2.state = 1090
            self:stop_sound("se.gemerl.warp")
        end
    elseif s2.state == 1090 then
        s2.timer = s2.timer - 1
        if s2.timer <= 0 then
            if gem then gem.anim = "gemerl_transform_into_ultimate"; gem.variant = 0 end
            s2.timer = 0xB4; s2.state = 1100
        end
    elseif s2.state == 1100 then
        s2.timer = s2.timer - 1
        if s2.timer <= 0 then
            if gem then gem.anim = "gemerl_transform_into_ultimate"; gem.variant = 1 end
            s2.vy_q = -0x80; s2.state = 1110
        end
    elseif s2.state == 1110 then
        s2.y_q = s2.y_q + s2.vy_q
        if (self.cs_bld_y or 0) >= 0x10 then
            s2.state = 1120
        end
    elseif s2.state == 1120 then
        destroy_cs_sprite(cs.sprites, gem)
        esc.gem_spr = nil
        s2.state = 2000
    end

    if egg then egg.x = q_to_f(s0.x_q); egg.y = q_to_f(s0.y_q); egg.rotation = (esc.rot * 360.0) / 1024.0 end
    if mob then mob.x = q_to_f(s1.x_q); mob.y = q_to_f(s1.y_q); mob.rotation = (esc.rot * 360.0) / 1024.0 end
    if gem and esc.gem_spr then gem.x = q_to_f(s2.x_q); gem.y = q_to_f(s2.y_q) end
end

local function pose_ult_gemerl_grab_arm(ult)
    local b_ang = 0x280
    local sl = math.floor((cos_q14(b_ang) * 0x1C) / 0x40) + ult.x_q
    local sb = math.floor((sin_q14(b_ang) * 0x1C) / 0x40) + ult.y_q
    if ult.arm_length_1 ~= 0 then
        local step_r = math.floor(ult.arm_length_1 / 6)
        local r7 = band(math.floor(ult.arm_curl_1 / 256), 0x3FF)
        local dr = math.floor(ult.arm_curl_0 / 256)
        for j = 5, 0, -1 do
            ult.nodes[2][j].x_q = sl
            ult.nodes[2][j].y_q = sb
            sl = sl + math.floor((cos_q14(r7) * step_r) / 0x4000)
            sb = sb + math.floor((sin_q14(r7) * step_r) / 0x4000)
            r7 = band(r7 + dr, 0x3FF)
        end
        ult.claw_pos[2].rot = r7
        ult.claw_pos[2].x_q = sl
        ult.claw_pos[2].y_q = sb
    end
end

local function update_cutscene_ult_gemerl(self, cs)
    local ult = cs.ult
    if not ult then return end
    local esc = cs.esc
    local s0 = esc.slots[0]

    if ult.motion_mode == 3 then
        ult.off_x_q = math.floor((cos_q14(ult.orbit_angle) * ult.orbit_radius) / 0x40)
        ult.off_y_q = math.floor((sin_q14(ult.orbit_angle) * ult.orbit_radius) / 0x40)
    end
    ult.x_q = ult.base_x_q + ult.off_x_q
    ult.y_q = ult.base_y_q + ult.off_y_q

    if ult.step == 0 then
        ult.timer = 0x78; ult.step = 10
    elseif ult.step == 10 then
        ult.timer = ult.timer - 1
        if ult.timer <= 0 then ult.step = 100 end
    elseif ult.step == 100 then
        ult.arm_length_0 = 0x8C00; ult.arm_length_1 = 0
        ult.claw2_spd = 0x400
        ult.arm_curl_0 = 0; ult.arm_curl_1 = 0x36000
        self:play_sound("se.extra_boss.laser") -- SFX_EXTRA_BOSS_FIRE
        ult.step = 110
    elseif ult.step == 110 then
        if ult.arm_length_0 > ult.arm_length_1 then
            ult.arm_length_1 = ult.arm_length_1 + ult.claw2_spd
        else
            s0.state = 1070
            ult.timer = 0x3C; ult.step = 120
        end
        ult.arm_curl_0 = ult.arm_curl_0 + 0x180
        pose_ult_gemerl_grab_arm(ult)
    elseif ult.step == 120 then
        ult.timer = ult.timer - 1
        if ult.timer <= 0 then ult.step = 130 end
        pose_ult_gemerl_grab_arm(ult)
    elseif ult.step == 130 then
        ult.arm_curl_1 = ult.arm_curl_1 - q_from_px(2)
        if q_to_px(ult.arm_curl_1) <= 0x2E0 then
            s0.state = 1080
            ult.step = 140
        end
        pose_ult_gemerl_grab_arm(ult)
        s0.x_q = ult.claw_pos[2].x_q; s0.y_q = ult.claw_pos[2].y_q
        esc.slots[1].x_q = s0.x_q; esc.slots[1].y_q = s0.y_q
    elseif ult.step == 140 then
        ult.arm_curl_0 = ult.arm_curl_0 - q_from_px(8)
        if ult.arm_curl_0 <= -q_from_px(106) then
            s0.state = 1100
            ult.timer = 0x78; ult.step = 150
        end
        pose_ult_gemerl_grab_arm(ult)
        s0.x_q = ult.claw_pos[2].x_q; s0.y_q = ult.claw_pos[2].y_q
        esc.slots[1].x_q = s0.x_q; esc.slots[1].y_q = s0.y_q
    elseif ult.step == 150 then
        ult.timer = ult.timer - 1
        if ult.timer <= 0 then
            ult.claw2_spd = -q_from_px(4); ult.step = 160
        end
        pose_ult_gemerl_grab_arm(ult)
    elseif ult.step == 160 then
        if ult.arm_curl_0 ~= 0 then
            ult.arm_curl_0 = ult.arm_curl_0 + q_from_px(4)
            if ult.arm_curl_0 >= 0 then ult.arm_curl_0 = 0 end
        end
        if q_to_px(ult.arm_curl_1) ~= 0x2C0 then
            ult.arm_curl_1 = ult.arm_curl_1 - q_from_px(1)
        end
        ult.arm_length_1 = ult.arm_length_1 + ult.claw2_spd
        if ult.arm_length_1 <= 0 then
            ult.arm_length_1 = 0; ult.timer = 0x3C; ult.step = 200
        end
        pose_ult_gemerl_grab_arm(ult)
    elseif ult.step == 200 then
        ult.timer = ult.timer - 1
        if ult.timer <= 0 then
            ult.orbit_angle = atan2_1024(-80, 120)
            ult.orbit_radius = 0; ult.vx_q = 0; ult.motion_mode = 3; ult.step = 210
        end
    elseif ult.step == 210 then
        ult.vx_q = ult.vx_q + 0x80
        ult.orbit_radius = ult.orbit_radius + q_to_px(ult.vx_q)
        if ult.orbit_radius >= 200 then ult.step = 220 end
    elseif ult.step == 220 then
        destroy_cs_sprite(cs.sprites, ult.body_spr)
        for i = 0, 3 do
            destroy_cs_sprite(cs.sprites, ult.claw_sprs[i])
            for j = 0, 5 do
                destroy_cs_sprite(cs.sprites, ult.node_sprs[i][j])
            end
        end
        cs.ult = nil
        return
    end

    if ult.body_spr then
        ult.body_spr.x = q_to_f(ult.x_q); ult.body_spr.y = q_to_f(ult.y_q)
    end
    for i = 0, 3 do
        local cp = ult.claw_sprs[i]
        if cp then
            cp.x = q_to_f(ult.claw_pos[i].x_q); cp.y = q_to_f(ult.claw_pos[i].y_q)
            if i == 2 then
                cp.rotation = (band(ult.claw_pos[i].rot - 0x280, 0x3FF) * 360.0) / 1024.0
            end
        end
        if i == 2 then
            for j = 0, 5 do
                local np = ult.node_sprs[i][j]
                if np then np.x = q_to_f(ult.nodes[i][j].x_q); np.y = q_to_f(ult.nodes[i][j].y_q) end
            end
        end
    end
end

local function update_post_boss_cutscene(self, plist)
    if sa3 and sa3.stage then sa3.stage.rings = 0 end
    update_platforms(self, plist)
    if self.task_phase ~= 1030 then
        for _, p in ipairs(plist) do p.idle_frames = 0x168 end
    end

    local vw, vh = view_width(), view_height()
    local cx = (vw == 240 and vh == 160) and 120 or (EXTRA_SCENE_CX - ((sa3 and sa3.camera and sa3.camera.x) or (EXTRA_SCENE_CX - math.floor(vw / 2))))

    if self.task_phase == 0 then
        sa3.audio.music.stop()
        for _, p in ipairs(plist) do p.invulnerable_frames = 0 end
        if sa3 and sa3.stage_fx and sa3.stage_fx.clear_win then sa3.stage_fx.clear_win() end
        if sa3 and sa3.stage then sa3.stage.state = 9 end
        self.task_phase = 10
    elseif self.task_phase == 10 then
        self.task_phase = 100
    elseif self.task_phase == 100 then
        if met_extra_boss_unlock(plist[1]) then
            self.task_phase = 2000
        else
            self.task_phase = 1000
        end
    elseif self.task_phase == 1000 then
        fire_cutscene_player_event(self, 1, plist)
        init_cutscene_actors(self, 0)
        fire_cutscene_player_event(self, 2, plist)
        -- gCameraState.maxX += 0x258 (boss_final.c:3089): the players walk on to x 0x910 in the scripted ending.
        -- A view wider than the arena keeps its left edge where it is instead of jumping.
        set_arena_limits(self, math.min(self.arena_min_x, sa3.camera.x), self.arena_max_x + 0x258,
            self.arena_min_y, self.arena_max_y)
        self.task_timer = 0x4B0
        self.task_phase = 1001
    elseif self.task_phase == 1001 then
        self.cs_bld_y = math.max(0, (self.cs_bld_y or 1) - 1)
        if self.cs_bld_y == 0 then
            if sa3 and sa3.stage_fx and sa3.stage_fx.clear_blend then sa3.stage_fx.clear_blend() end
            self.task_timer = 0x4B0
            self.task_phase = 1010
        elseif sa3 and sa3.stage_fx and sa3.stage_fx.set_blend then
            sa3.stage_fx.set_blend(0x3FBF, 8, self.cs_bld_y)
        end
    elseif self.task_phase == 1010 then
        self.task_timer = self.task_timer - 1
        if self.task_timer <= 0 then self.task_phase = 1020 end
    elseif self.task_phase == 1020 then
        for _, p in ipairs(plist) do
            if not p.dead then p:set_state("goal_pose") end
        end
        self.task_phase = 1030
    elseif self.task_phase == 2000 then
        fire_cutscene_player_event(self, 1, plist)
        init_cutscene_actors(self, 1)
        fire_cutscene_player_event(self, 2, plist)
        -- gCameraState.maxX += 480; limitTop = camera y (boss_final.c:3126-3127)
        set_arena_limits(self, math.min(self.arena_min_x, sa3.camera.x), self.arena_max_x + 480,
            math.max(0, sa3.camera.y), self.arena_max_y)
        self.task_timer = 0x2E0
        sa3.audio.stop("master") -- m4aMPlayAllStop (boss_final.c:3129)
        self.task_phase = 2001
    elseif self.task_phase == 2001 then
        self.cs_bld_y = math.max(0, (self.cs_bld_y or 1) - 1)
        if self.cs_bld_y == 0 then
            if sa3 and sa3.stage_fx and sa3.stage_fx.clear_blend then sa3.stage_fx.clear_blend() end
            self.task_timer = 0x2E0
            self.task_phase = 2010
        elseif sa3 and sa3.stage_fx and sa3.stage_fx.set_blend then
            sa3.stage_fx.set_blend(0x3FBF, 8, self.cs_bld_y)
        end
    elseif self.task_phase == 2010 then
        self.task_timer = self.task_timer - 1
        if self.task_timer <= 0 then
            -- limitLeft = maxX - DISPLAY_WIDTH (boss_final.c:3146): the camera stops on the extra scene
            if vw <= 240 then
                set_arena_limits(self, self.arena_max_x - 240, self.arena_max_x, self.arena_min_y, self.arena_max_y)
            else
                local lock_max = math.min(2304, EXTRA_SCENE_CX + math.floor(vw / 2))
                local lock_min = math.max(0, lock_max - vw)
                set_arena_limits(self, lock_min, lock_max, self.arena_min_y, self.arena_max_y)
            end
            self.task_timer = 0xC8
            self:set_music("mus.ex_demo_1")
            self.task_phase = 2020
        end
    elseif self.task_phase == 2020 then
        self.task_timer = self.task_timer - 1
        if self.task_timer <= 0 then
            self.cs_bld_y = 8
            if sa3 and sa3.stage_fx then
                if sa3.stage_fx.set_dispcnt_bits then sa3.stage_fx.set_dispcnt_bits(0x2000, 0) end
                if sa3.stage_fx.set_win then sa3.stage_fx.set_win(0, cx - 1, cx, 0, vh, 0x3C, 0x1C) end
                if sa3.stage_fx.set_blend then sa3.stage_fx.set_blend(0x3FBF, 8, 8) end
            end
            self.sub_timer = 0
            self.task_phase = 2030
            self:play_sound("se.cutscene_rumble") -- SFX_CREDITS_SCENE_B
        end
    elseif self.task_phase == 2030 then
        self.sub_timer = self.sub_timer + 0x20
        if self.sub_timer >= 0x100 then
            self.task_timer = 0x78; self.sub_timer = 2; self.step_count = 0; self.task_phase = 2035
        end
        local r0 = math.floor(sin_q14(self.sub_timer) / 0x200)
        local x0 = math.max(0, cx - r0)
        local x1 = math.min(vw, cx + r0)
        if sa3 and sa3.stage_fx and sa3.stage_fx.set_win then
            sa3.stage_fx.set_win(0, x0, x1, 0, vh)
        end
    elseif self.task_phase == 2035 then
        local x0, x1 = cx - 32, cx + 32
        self.task_timer = self.task_timer - 1
        if self.task_timer <= 0 then
            self.sub_timer = 0; self.task_phase = 2040
        else
            self.sub_timer = self.sub_timer - 1
            if self.sub_timer <= 0 then
                self.sub_timer = 2
                self.step_count = (self.step_count == 0) and 1 or 0
                if self.step_count == 0 then x0, x1 = cx - 24, cx + 24 end
            end
        end
        if sa3 and sa3.stage_fx and sa3.stage_fx.set_win then
            sa3.stage_fx.set_win(0, math.max(0, x0), math.min(vw, x1), 0, vh)
        end
    elseif self.task_phase == 2040 then
        self.sub_timer = self.sub_timer + 8
        if self.sub_timer >= 0x100 then
            self.task_timer = 4
            self:stop_sound("se.cutscene_rumble")
            self.task_phase = 2050
        end
        local half_span = math.max(0, math.max(cx - 32, (vw - cx) - 32))
        local r0 = math.floor((sin_q14(self.sub_timer) * half_span) / 0x4000)
        local x0 = math.max(0, (cx - 32) - r0)
        local x1 = math.min(vw, (cx + 32) + r0)
        if sa3 and sa3.stage_fx and sa3.stage_fx.set_win then
            sa3.stage_fx.set_win(0, x0, x1, 0, vh)
        end
    elseif self.task_phase == 2050 then
        self.task_timer = self.task_timer - 1
        if self.task_timer <= 0 then
            self.cs_bld_y = math.min(0x10, (self.cs_bld_y or 8) + 1)
            if sa3 and sa3.stage_fx and sa3.stage_fx.set_blend then
                sa3.stage_fx.set_blend(0x3FBF, 8, self.cs_bld_y)
            end
            if self.cs_bld_y == 0x10 then
                self.task_timer = 0x78; self.task_phase = 2060
            else
                self.task_timer = 4
            end
        end
    elseif self.task_phase == 2060 then
        self.task_timer = self.task_timer - 1
        if self.task_timer <= 0 then
            init_cutscene_ult_gemerl(self)
            self:play_sound("se.extra_boss.charge") -- SFX_FINAL_BOSS_DEFEATED
            self.task_phase = 2070
        end
    elseif self.task_phase == 2070 then
        self.cs_bld_y = math.max(0, (self.cs_bld_y or 1) - 1)
        if self.cs_bld_y == 0 then
            if sa3 and sa3.stage_fx then
                if sa3.stage_fx.clear_win then sa3.stage_fx.clear_win() end
                if sa3.stage_fx.clear_blend then sa3.stage_fx.clear_blend() end
            end
            self.task_timer = 0x78A
            self.task_phase = 2080
        elseif sa3 and sa3.stage_fx and sa3.stage_fx.set_blend then
            sa3.stage_fx.set_blend(0x3FBF, 8, self.cs_bld_y)
        end
    elseif self.task_phase == 2080 then
        self.task_timer = self.task_timer - 1
        if self.task_timer <= 0 then self.task_phase = 2300 end
    elseif self.task_phase == 2300 then
        self:play_sound("mus.final_clear")
        cleanup_post_boss_cutscene(self)
        if self.trigger_final_ending then
            self:trigger_final_ending()
        end
        self.task_phase = 2330
        self:destroy()
        return
    end

    if self.cs then
        update_cutscene_emeralds(self, self.cs, plist)
        update_cutscene_eggman_and_gemerl(self, self.cs)
        update_cutscene_ult_gemerl(self, self.cs)
    end
end

-- ---- Boss Definition ----

local def = {
    style = "arena",
    hp = 8,
    invuln_frames = INVULN_FRAMES,
    music = "mus.vs.final_boss",
    pinch_music = "mus.vs.final_boss_pinch",

    on_intro = function(self)
        self.origin_x = math.floor(self.x + 0.5)
        self.origin_y = math.floor(self.y + 0.5)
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
        self.attack_id = 0
        self.attack_variant = 0
        self.hand_combo_id = 0
        self.task_timer = 1
        self.sub_timer = 0
        self.task_phase = 0
        self.step_count = 0
        self.orb_speed_index = 0
        self.attack_order_index = 0
        self.damage_timer = 1
        self.damage_phase = 0

        self.body_x_q = q_from_px(self.origin_x)
        self.body_y_q = q_from_px(352)
        self.body_base_x_q = self.body_x_q
        self.body_base_y_q = self.body_y_q
        self.body_shake_idx = 0
        self.body_mode = 0
        self.body_sink_vy_q = 0
        self.cockpit_x_q = self.body_x_q
        self.cockpit_y_q = self.body_y_q - q_from_px(72)

        set_arena_limits(self, self.origin_x - 120, self.origin_x + 120, 0, 216)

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
                target_orb = 0,
                target_platform = 0,
                grab_count = 0,
                hurt_enabled = 1,
                solid_now = false,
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
        update_orb_ghosts(self)

        if self.main_phase == "pre_intro" then
            if self.task_phase == 0 then
                fire_boss_event(self, 0)
                fire_boss_event(self, 10)
                fire_boss_event(self, 11)
                self.task_timer = 5
                self.task_phase = 10
            elseif self.task_phase == 10 then
                self.task_timer = self.task_timer - 1
                if self.task_timer <= 0 then
                    self:set_music("mus.vs.final_boss")
                    self.task_phase = 100
                end
            elseif self.task_phase == 100 then
                if p2 and (p2.dead or p2.x < (self.origin_x - 136)) and p1 and not p1.dead then
                    p2:set_flag(MOVE_FLAG_DEAD, false)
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
                    self.task_timer = 30
                    self.task_phase = 110
                end
            elseif self.task_phase == 110 then
                self.task_timer = self.task_timer - 1
                if self.task_timer <= 0 then
                    self.task_phase = 200
                end
            elseif self.task_phase == 200 then
                -- gCameraState.limitTop = 0x10 (boss_final.c:373)
                set_arena_limits(self, self.arena_min_x, self.arena_max_x, 16, self.arena_max_y)
                self.body_x_q = q_from_px(1656)
                self.body_y_q = q_from_px(352)
                if self.init_bg0_hyper_eggrobo then
                    self:init_bg0_hyper_eggrobo()
                end
                capture_bg0_palettes(self)
                self.main_phase = "intro_rise"
                self.orb_speed_index = 0
                self.attack_order_index = 0
                self.task_timer = 1
                self.task_phase = 0
            end
            self:check_player_hits()
            return
        end

        if self.main_phase == "intro_rise" then
            if self.task_phase == 0 then
                self.task_timer = 60
                self.task_phase = 1
            elseif self.task_phase == 1 then
                self.task_timer = self.task_timer - 1
                if self.task_timer <= 0 then
                    self:play_sound("se.final_boss.attack_1")
                    self.task_timer = 120
                    self.task_phase = 10
                    self.bg0_active = true
                    self:screen_shake(0x800, 4, 0, -1, 0xD3)
                    fire_boss_event(self, 210)
                end
            elseif self.task_phase == 10 then
                self.task_timer = self.task_timer - 1
                if self.task_timer <= 0 then
                    self.task_phase = 12
                end
            elseif self.task_phase == 12 then
                if q_to_px(self.body_y_q) < 0xB8 then
                    fire_boss_event(self, 220)
                    self.task_phase = 11
                end
                self.body_y_q = self.body_y_q - 0x80
                if self.body_y_q <= 0x9800 then
                    self.task_timer = 60
                    self.task_phase = 20
                end
            elseif self.task_phase == 11 then
                self.body_y_q = self.body_y_q - 0x80
                if self.body_y_q <= 0x9800 then
                    self.task_timer = 60
                    self.task_phase = 20
                end
            elseif self.task_phase == 20 then
                self.task_timer = self.task_timer - 1
                if self.task_timer <= 0 then
                    self.task_phase = 21
                end
            elseif self.task_phase == 21 then
                self.hands[0].x_q = self.hands[0].x_q + q_from_px(1)
                self.hands[1].x_q = self.hands[1].x_q - q_from_px(1)
                if self.hands[0].x_q > 0x613FF then
                    self.task_timer = 30
                    self.task_phase = 30
                    self:stop_sound("se.final_boss.attack_1")
                    set_eggman_anim(self, 1)
                end
            elseif self.task_phase == 30 then
                self.task_timer = self.task_timer - 1
                if self.task_timer <= 0 then
                    self.task_timer = 36
                    self.task_phase = 31
                    set_eggman_anim(self, 0)
                    set_hand_anim(self, 0, 4)
                    set_hand_anim(self, 1, 4)
                end
            elseif self.task_phase == 31 then
                self.task_timer = self.task_timer - 1
                if self.task_timer <= 0 then
                    self.task_timer = 36
                    self.task_phase = 32
                    set_hand_anim(self, 0, 5)
                    set_hand_anim(self, 1, 5)
                end
            elseif self.task_phase == 32 then
                self.task_timer = self.task_timer - 1
                if self.task_timer <= 0 then
                    fire_boss_event(self, 250)
                    fire_boss_event(self, 20)
                    self.task_timer = 30
                    self.task_phase = 100
                end
            elseif self.task_phase == 100 then
                self.task_timer = self.task_timer - 1
                if self.task_timer <= 0 then
                    self.task_phase = 200
                end
            elseif self.task_phase == 200 then
                self.task_timer = 1
                self.task_phase = 0
                self.attack_id = 0
                self.main_phase = "combat"
            end

            update_body_and_cockpit(self)
            update_hands(self, plist)
            if self.main_phase == "combat" then
                for _, name in ipairs({ "eggman", "core_glass", "hand_l", "hand_r" }) do
                    local pt = self:get_part(name)
                    if pt then pt:set_visible(true) end
                end
            else
                show_intro_parts_in_gba_view(self)
            end
            self:check_player_hits()
            return
        end

        if self.main_phase == "post_boss_cutscene" then
            update_post_boss_cutscene(self, plist)
            return
        end

        -- main_phase == "combat" (BossFinal_TaskFight)
        if self.attack_id == 0 then
            combat_choose_attack(self)
        elseif self.attack_id == 1 then
            combat_attack_orbs(self, plist)
        elseif self.attack_id == 2 then
            combat_attack_plat_slam(self)
        elseif self.attack_id == 3 then
            combat_attack_clap(self)
        elseif self.attack_id == 4 then
            combat_attack_zoom_punch(self, plist)
        elseif self.attack_id == 5 then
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
        self.damage_timer = INVULN_FRAMES
        self.damage_phase = 1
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
            gl:set_box("attack", nil)
        end

        self:play_sound("se.boss_explosion") -- 0xEB (boss_final.c:2936)
        escape.play_hit_voice(self, self.hit_count)

        if self.hp ~= nil and self.hp > 0 and self.hp <= (self.pinch_hp or 4) and (self.phase or 1) < 2 then
            self:set_phase(2)
            self:set_music("mus.vs.final_boss_pinch")
        end
    end,

    on_phase_change = function(self, phase)
    end,

    on_defeat = function(self)
        -- BossFinal_TakeHit + BossFinal_UpdateDamage case 1 handle 120f flash/shake then 100->200->210->220 defeat!
        self:stop_sound("se.final_boss.attack_1")
        local gl = self:get_part("core_glass")
        if gl then
            gl:set_box("hurtbox", nil)
            gl:set_box("attack", nil)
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
        release_boss_held_players()
        -- The boss is already inactive here, so its parts can no longer be removed by name;
        -- they are destroyed along with it. Only the bookkeeping needs clearing.
        self.orb_ghosts = {}
        self:stop_sound("se.final_boss.attack_1")
        self.hurt_anim_timer = 0
        set_bg0_flash_state(self, false)
        if self.set_bg0_scroll then
            self:set_bg0_scroll(0, 0, false)
        end
        cleanup_post_boss_cutscene(self)
    end,
}

if sa3 and sa3.bosses and sa3.bosses.add then
    sa3.bosses.add("boss_final", def)
end

return def
