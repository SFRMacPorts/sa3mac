-- Shared Eggman Escape & Boss Defeat Helpers
-- 1:1 GBA port of src/game/sa3/bosses/eggman_escape.c (EggmanEscape_Create / EggmanEscape_TaskWaitThenFlee..EDC).
-- Usable both as a helper module via `require("bosses/eggman_escape")` and as a
-- registered boss sequence (`sa3.bosses.add("eggman_escape", ...)`).
--
-- GBA C sprites (EggmanEscape_Create):
--   - eggman:     ANIMATION_EGGMAN_SIDE (1272, "eggman_side") var 4 -> var 8 on flee, OAM 19 (11 in Z5/Z6)
--   - egg_mobile: ANIMATION_NEO_EGGMOBILE (1271, "neo_eggmobile") var 0, OAM 20 (12 in Z5/Z6)
--   - gemerl:     ANIMATION_GEMERL_IDLE (1286, "gemerl_idle") var 0
--                 -> ANIMATION_GEMERL_HOVER_AWAY (1290) or ANIMATION_GEMERL_HANGING (1303, Zone 4), OAM 18 (10 in Z5/Z6)
--   - explosions: ANIMATION_BOSS_EXPLOSION (1273, "explosion_1273")
--   - debris:     ANIMATION_BOSS_DEBRIS_A/B/C (1274..1276, "boss_debris_a"/"b"/"c")

local M = {}

-- Exact GBA BossCommon_PlayEggmanHitVoice (eggman_escape.c:1141): alternates OW / YOU_LITTLE
local HIT_VOICES = {
    "voice.eggman.ow",
    "voice.eggman.you_little",
}

local DEBRIS_ANIMS = {
    "boss_debris_a",
    "boss_debris_b",
    "boss_debris_c",
}

-- kBossParticleKinds[0..9]: particle table for BossParticle_Create (stateIndex 0..9)
local EFFECT_PARTICLES = {
    [0] = { anim = "boss_debris_a", variant = 0 },
    [1] = { anim = "boss_debris_a", variant = 0 },
    [2] = { anim = "boss_debris_b", variant = 0 },
    [3] = { anim = "boss_debris_b", variant = 0 },
    [4] = { anim = "boss_debris_c", variant = 0 },
    [5] = { anim = "boss_debris_c", variant = 0 },
    [6] = { anim = "explosion_1273", variant = 0 },
    [7] = { anim = "explosion_1273", variant = 0 },
    [8] = { anim = "small_dust_particle", variant = 0 },
    [9] = { anim = "explosion_1273", variant = 1 },
}

-- MOVE_FLAG_* bitmasks (include/constants/move_states.h)
local MOVE_FLAG_DEAD = 0x00000100
local MOVE_FLAG_TAG_ACTION_CHARGED = 0x00800000
local MOVE_FLAG_TAG_SUMMONED = 0x01000000

-- Zone-specific rise thresholds matching EggmanEscape_TaskRiseDefault / RiseHanging / RiseHovering / RiseThenFinish / RiseLong (++timer > threshold)
local ZONE_RISE_FRAMES = {
    [1] = 50,  -- EggmanEscape_TaskRiseDefault (> 0x32 -> 51 frames)
    [2] = 100, -- EggmanEscape_TaskRiseHovering (> 100 -> 101 frames)
    [3] = 50,  -- EggmanEscape_TaskRiseDefault (> 0x32 -> 51 frames)
    [4] = 140, -- EggmanEscape_TaskRiseHanging (> 140 -> 141 frames)
    [5] = 180, -- EggmanEscape_TaskRiseLong (> 0xB4 -> 181 frames)
    [6] = 400, -- EggmanEscape_TaskRiseThenFinish (> 0x190 -> 401 frames, voice at 160, exits directly)
    [7] = 50,  -- EggmanEscape_TaskRiseDefault (> 0x32 -> 51 frames)
    [8] = 50,
}

-- kEggmanEscapeExitX[0..6]: world X exit thresholds for EggmanEscape_TaskFlyAway (1-indexed by zone)
local ZONE_EXIT_X = {
    [1] = 1984,
    [2] = 1592,
    [3] = 1656,
    [4] = 1760,
    [5] = 1496,
    [6] = 1680,
    [7] = 1280,
}

-- Helper: BossParticle_Create(stateIndex, x, y, speed_q, angle, life, gravity_q)
-- Uses exact GBA Q2.14 trig (COS/SIN >> 14) and kBossParticleKinds anim/variant.
function M.spawn_effect_particle(boss, state_index, wx, wy, speed_q, angle, life, gravity_q)
    local I = sa3 and sa3.int
    local entry = EFFECT_PARTICLES[state_index] or EFFECT_PARTICLES[6]
    local ang = (angle or 0) % 1024
    local vx_q, vy_q = 0, 0
    if I and I.cos and I.sin and I.mul and I.asr then
        local sq = speed_q or 0
        vx_q = I.asr(I.mul(I.cos(ang), sq), 14)
        vy_q = I.asr(I.mul(I.sin(ang), sq), 14)
    else
        local rad = (ang / 1024.0) * math.pi * 2.0
        local spd = (speed_q or 0) / 256.0
        vx_q = math.floor(math.cos(rad) * spd * 256.0)
        vy_q = math.floor(math.sin(rad) * spd * 256.0)
    end
    boss:spawn_projectile({
        x = wx,
        y = wy,
        vx = vx_q / 256.0,
        vy = vy_q / 256.0,
        gravity = (gravity_q or 0) / 256.0,
        radius = 0,
        life = life or 20,
        damage = false,
        anim = entry.anim,
        variant = entry.variant,
        priority = 1,
    })
end

-- Exact GBA BossCommon_RecallPartner(): respawns partner onto player 1 if dead or outside [8..W-8, 8..H-8].
function M.respawn_partner_if_offscreen()
    if not (sa3 and sa3.player and sa3.camera and sa3.stage and sa3.int) then
        return false
    end
    local gm = sa3.stage.game_mode
    if gm ~= nil and gm ~= 0 then
        return false
    end
    local p1 = sa3.player(0)
    local p2 = sa3.player(1)
    if not p1 or not p2 then
        return false
    end
    local I = sa3.int
    local ms1 = p1.move_state or 0
    local ms2 = p2.move_state or 0
    if I.band(ms1, MOVE_FLAG_TAG_ACTION_CHARGED) ~= 0 or I.band(ms2, MOVE_FLAG_TAG_SUMMONED) ~= 0 then
        return false
    end
    local view_w = (sa3.camera and sa3.camera.view_width) or 240
    local view_h = (sa3.camera and sa3.camera.view_height) or 160
    local cx = sa3.camera.x or 0
    local cy = sa3.camera.y or 0
    local px2 = p2.x or 0
    local py2 = p2.y or 0
    local left_x = cx + 8
    local right_x = cx + view_w - 8
    local top_y = cy + 8
    local bot_y = cy + view_h - 8
    if view_w < 240 then
        local mid_x = cx + math.floor(view_w / 2)
        left_x = mid_x - 112
        right_x = mid_x + 112
    elseif view_w > 240 and sa3.camera then
        local cmin_x = sa3.camera.min_x or 0
        local cmax_x = sa3.camera.max_x or 0
        if cmax_x > cmin_x then
            left_x = math.max(left_x, cmin_x + 8)
            right_x = math.min(right_x, cmax_x - 8)
        end
    end
    if view_h < 160 then
        local mid_y = cy + math.floor(view_h / 2)
        top_y = mid_y - 72
        bot_y = mid_y + 72
    end
    local offscreen = I.band(ms2, MOVE_FLAG_DEAD) ~= 0
        or (left_x > px2)
        or (right_x < px2)
        or (top_y > py2)
        or (bot_y < py2)
    if offscreen then
        p2:set_flag(MOVE_FLAG_DEAD, false)
        p2:set_state("shared.ground")
        p2.x_q = p1.x_q
        p2.y_q = p1.y_q
        return true
    end
    return false
end

function M.play_hit_voice(boss, idx)
    local pick
    if sa3 and sa3.int and sa3.int.rand32 then
        pick = HIT_VOICES[(sa3.int.band(sa3.int.rand32(), 1)) + 1]
    else
        pick = HIT_VOICES[((idx or (boss.hit_count or 1)) % #HIT_VOICES) + 1]
    end
    boss:play_sound(pick)
end

function M.check_pinch(boss, threshold, pinch_cue)
    local lim = threshold or 4
    if boss.hp ~= nil and boss.hp > 0 and boss.hp <= lim and (boss.phase or 1) < 2 then
        boss:set_phase(2)
        boss:set_music(pinch_cue or "mus.vs.boss_pinch")
        return true
    end
    return false
end

function M.spawn_explosion(boss, ox, oy)
    boss:spawn_projectile({
        x = boss.x + (ox or 0),
        y = boss.y + (oy or 0),
        vx = 0,
        vy = 0,
        gravity = 0,
        radius = 0,
        life = 32,
        damage = false,
        anim = "explosion_1273",
    })
end

function M.spawn_debris(boss, count)
    local n = count or 6
    for i = 1, n do
        local angle = (i / n) * math.pi * 2.0 + 0.3
        local speed = 1.6 + (i % 3) * 0.9
        boss:spawn_projectile({
            x = boss.x + math.cos(angle) * 10,
            y = boss.y + math.sin(angle) * 10,
            vx = math.cos(angle) * speed,
            vy = -math.abs(math.sin(angle) * speed) - 1.8,
            gravity = 0.14,
            radius = 0,
            life = 90,
            damage = false,
            anim = DEBRIS_ANIMS[((i - 1) % #DEBRIS_ANIMS) + 1],
        })
    end
end

function M.start_escape(boss, opts)
    opts = opts or {}
    local zone = opts.zone or 0
    local gemerl_ox = opts.gemerl_ox or -28
    local gemerl_oy = opts.gemerl_oy or -6
    local eggman_ox = opts.eggman_ox or 0
    local eggman_oy = opts.eggman_oy or 0
    local exact_c = opts.exact_c == true
    boss.escape = {
        timer = 0,
        zone = zone,
        exact_c = exact_c,
        explode_frames = opts.explode_frames or (exact_c and 150 or 90),
        rise_frames = opts.rise_frames or ZONE_RISE_FRAMES[zone] or 50,
        flee_frames = opts.flee_frames or 120,
        flee_vx = opts.flee_vx or (exact_c and 1.0 or 2.5),
        flee_vy = opts.flee_vy or (exact_c and 0.0 or -0.6),
        eggman_ox = eggman_ox,
        eggman_oy = eggman_oy,
        gemerl_ox = gemerl_ox,
        gemerl_oy = gemerl_oy,
        gemerl_stay_on_rise = (zone == 1 or zone == 3 or zone == 7),
        use_world_exit = opts.use_world_exit or false,
        no_explode_fx = opts.no_explode_fx or exact_c,
        no_clear_music = (opts.no_clear_music ~= nil) and opts.no_clear_music or exact_c,
        unlock_add_x = opts.unlock_add_x,
        unlock_max_y = opts.unlock_max_y,
        unlock_min_y = opts.unlock_min_y,
        voiced = false,
        stage = "explode",
        done = false,
    }
    -- Clear lingering boss machine parts, attack boxes, and active projectiles
    if boss.clear_projectiles then
        boss:clear_projectiles()
    end
    if boss.hide_all_parts then
        boss:hide_all_parts()
    end
    -- Spawn the 3 canonical GBA escape sprites (EggmanEscape_Create: Eggman 19, Neo Eggmobile 20, Gemerl 18)
    boss:add_part("egg_mobile", {
        anim = "neo_eggmobile",
        variant = 0,
        ox = 0,
        oy = 0,
        visible = true,
        oam_order = 20,
        priority = 2,
    })
    boss:add_part("eggman", {
        anim = "eggman_side",
        variant = 4,
        ox = eggman_ox,
        oy = eggman_oy,
        visible = true,
        oam_order = 19,
        priority = 2,
    })
    boss:add_part("gemerl", {
        anim = "gemerl_idle",
        variant = 0,
        ox = gemerl_ox,
        oy = gemerl_oy,
        visible = true,
        oam_order = 18,
        priority = 2,
    })
    if not boss.escape.no_explode_fx then
        boss:screen_shake(0x600, 0x10, 0, -1, 0x91)
        boss:play_sound("se.boss_explosion")
        M.spawn_explosion(boss, 0, 0)
        M.spawn_debris(boss, 6)
    end
end

local function update_escape_parts(boss, stage, esc)
    local em = boss:get_part("egg_mobile")
    local eg = boss:get_part("eggman")
    local gm = boss:get_part("gemerl")

    if stage == "rise" then
        if esc.zone == 5 or esc.zone == 6 then
            -- EggmanEscape_TaskWaitThenFlee: bring all 3 sprites to priority 0 / OAM 11, 12, 10
            if eg then eg:set_priority(0); eg:set_oam_order(11) end
            if em then em:set_priority(0); em:set_oam_order(12) end
            if gm then gm:set_priority(0); gm:set_oam_order(10) end
        end
        if gm then
            if esc.zone == 4 then
                gm:set_anim("gemerl_hanging", 0)
                gm:set_flip(true, false)
            elseif esc.zone == 2 or esc.zone == 5 or esc.zone == 6 then
                gm:set_anim("gemerl_hover_away", 0)
            end
        end
    elseif stage == "flee" then
        if eg then
            eg:set_anim("eggman_side", 8)
            eg:set_flip(true, false)
        end
        if em then
            em:set_flip(true, false)
        end
        if gm then
            if esc.zone == 4 then
                gm:set_flip(false, false)
            else
                gm:set_anim("gemerl_hover_away", 0)
                gm:set_flip(true, false)
            end
        end
    end
end

local function finish_escape(boss, esc)
    esc.done = true
    boss:unlock_arena(esc.unlock_add_x or 480, esc.unlock_max_y, esc.unlock_min_y)
    return true
end

local function all_parts_past_exit(boss, esc, cam_x, view_w)
    local em = boss:get_part("egg_mobile")
    local eg = boss:get_part("eggman")
    local gm = boss:get_part("gemerl")
    local xs = {
        em and (boss.x + (em.ox or 0)) or boss.x,
        eg and (boss.x + (eg.ox or 0)) or (boss.x + esc.eggman_ox),
        gm and (boss.x + (gm.ox or 0)) or (boss.x + esc.gemerl_ox),
    }
    if esc.zone == 2 then
        -- EggmanEscape_TaskFlyAway: if (gStageData.zone == 1) checks s->x < DISPLAY_WIDTH + 80
        local thr = (view_w == 240) and (cam_x + 320) or math.min(cam_x + view_w + 32, 1720)
        return xs[1] >= thr and xs[2] >= thr and xs[3] >= thr
    end
    local exit_x = ZONE_EXIT_X[esc.zone] or (cam_x + view_w + 80)
    return xs[1] >= exit_x and xs[2] >= exit_x and xs[3] >= exit_x
end

function M.tick_escape(boss)
    local esc = boss.escape
    if not esc or esc.done then
        return true
    end
    esc.timer = esc.timer + 1

    if esc.stage == "explode" then
        if not esc.no_explode_fx then
            if esc.timer % 12 == 0 then
                local ex = math.sin(esc.timer * 1.7) * 26
                local ey = math.cos(esc.timer * 2.3) * 22
                boss:play_sound("se.boss_explosion")
                boss:screen_shake(0x400, 0x10, 0, -1, 0x91)
                M.spawn_explosion(boss, ex, ey)
            end
            if esc.timer % 30 == 0 then
                M.spawn_debris(boss, 3)
            end
        end
        local done_wait = esc.exact_c and (esc.timer > esc.explode_frames) or (esc.timer >= esc.explode_frames)
        if done_wait then
            esc.stage = "rise"
            esc.timer = 0
            update_escape_parts(boss, "rise", esc)
            if not esc.no_clear_music then
                boss:set_music("mus.boss_clear")
            end
        end
        return false

    elseif esc.stage == "rise" then
        -- EggmanEscape_TaskRiseDefault/B8C/C60/D40/DFC: ascend 1 px/frame before horizontal retreat
        boss.y = boss.y - 1.0
        if esc.gemerl_stay_on_rise then
            -- EggmanEscape_TaskRiseDefault: in Zones 1/3/7 Gemerl holds his Y while Eggman rises
            esc.gemerl_oy = esc.gemerl_oy + 1.0
            local gm = boss:get_part("gemerl")
            if gm then
                gm:set_offset(esc.gemerl_ox, esc.gemerl_oy)
            end
        end
        if esc.zone == 6 and esc.timer == 160 and not esc.voiced then
            esc.voiced = true
            boss:play_sound("voice.eggman.youre_going_to_pay_for_this")
        end
        local done_rise = esc.exact_c and (esc.timer > esc.rise_frames) or (esc.timer >= esc.rise_frames)
        if done_rise then
            if esc.zone == 6 and esc.use_world_exit then
                -- EggmanEscape_TaskRiseThenFinish: Zone 6 exits directly after rising 401 frames
                return finish_escape(boss, esc)
            end
            esc.stage = "flee"
            esc.timer = 0
            if not esc.voiced then
                esc.voiced = true
                boss:play_sound("voice.eggman.youre_going_to_pay_for_this")
            end
            update_escape_parts(boss, "flee", esc)
        end
        return false

    elseif esc.stage == "flee" then
        -- EggmanEscape_TaskFlyAway: Eggman & Gemerl flee right off-screen
        boss.x = boss.x + esc.flee_vx
        boss.y = boss.y + esc.flee_vy
        if esc.use_world_exit then
            local cam_x = sa3 and sa3.camera and sa3.camera.x or 0
            local view_w = (sa3 and sa3.camera and sa3.camera.view_width) or 240
            if all_parts_past_exit(boss, esc, cam_x, view_w) then
                return finish_escape(boss, esc)
            end
            return false
        end
        if esc.timer >= esc.flee_frames then
            return finish_escape(boss, esc)
        end
        return false
    end
    return true
end

if sa3 and sa3.bosses and sa3.bosses.add and not (sa3.bosses.get and sa3.bosses.get("eggman_escape")) then
    sa3.bosses.add("eggman_escape", {
        style = "arena",
        hp = nil,
        on_intro = function(self)
            local zone_1based = (sa3 and sa3.stage and sa3.stage.zone or 0) + 1
            M.start_escape(self, {
                zone = zone_1based,
                explode_frames = 150,
                flee_vx = 1.0,
                flee_vy = 0.0,
                use_world_exit = true,
                exact_c = true,
                no_clear_music = true,
            })
        end,
        on_update = function(self)
            if M.tick_escape(self) then
                self:destroy()
            end
        end,
    })
end

return M
