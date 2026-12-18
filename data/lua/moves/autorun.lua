-- Forced-run move for Advance 2-style autorunner bosses (Step 4B-3e).
-- Bundle file returning { ["autorun"] = ..., ["autorun_hurt"] = ..., ["autorun_fly"] = ... }.
-- Uses character animation slots (Rule 12 item 3) and active collision shapes (Owner Req #9).

local I = sa3.int

local DPAD_RIGHT = 0x0010
local DPAD_LEFT  = 0x0020
local DPAD_UP    = 0x0040
local DPAD_DOWN  = 0x0080

local MS_FACING_LEFT = 0x00000001
local MS_SPIN_ATTACK = 0x00000002
local MS_IN_AIR      = 0x00000004
local MS_JUMPING     = 0x00000006

local REL_MOVE_SPEED = 2.5
local JUMP_VEL_Q     = -1408 -- -5.5 px/frame in Q24.8
local GRAVITY_Q      = 56    -- ~0.22 px/frame^2 in Q24.8
local FLY_SPEED      = 3.0
local KNOCKBACK_VX   = -2.2
local RECOVER_FRAMES = 32

-- Per-player recovery timers (Player userdata has no autorun_recover field).
local autorun_recover = {}

local function get_autorun_cfg()
    if sa3 and sa3.bosses and sa3.bosses.get_autorun_state then
        return sa3.bosses.get_autorun_state()
    end
    return nil
end

local function clamp(v, lo, hi)
    if v < lo then return lo end
    if v > hi then return hi end
    return v
end

-- GBA PlayerAnim_UpdateRunSpeedTier + PlayerAnim_ScaleRunAnimSpeed + PlayerAnim_UpdateBodyAnim(case 8/250): speed-scaled run variant & animSpeed.
local function play_speed_scaled_run(p, gs_q)
    local abs_gs = gs_q < 0 and -gs_q or gs_q
    local variant = 5
    if abs_gs <= 0x140 then
        variant = 0
    elseif abs_gs <= 0x280 then
        variant = 1
    elseif abs_gs <= 0x400 then
        variant = 2
    elseif abs_gs <= 0x700 then
        variant = 3
    elseif abs_gs <= 0x900 then
        variant = 4
    end
    -- Amy partnered with Sonic runs with amy.run_2 (5 variants 0..4, capped at 4 in PlayerAnim_UpdateBodyAnim).
    if variant > 4 and p.char_id == "amy" and p.role ~= 1 and p.partner and p.partner.char_id == "sonic" then
        variant = 4
    end
    if p.slot_variants then
        local max_v = p:slot_variants("run") - 1
        if max_v >= 0 and variant > max_v then
            variant = max_v
        end
    end
    local anim_spd = I.asr(gs_q, 5) + I.asr(gs_q, 6)
    if anim_spd < 0 then
        anim_spd = -anim_spd
    end
    if anim_spd < 8 then
        anim_spd = 8
    elseif anim_spd > 128 then
        anim_spd = 128
    end
    p:play("run", { variant = variant, speed = anim_spd / 16.0 })
end

return {
    ["autorun"] = {
        on_enter = function(p)
            p.move_state = I.band(p.move_state, I.bnot(MS_FACING_LEFT))
            play_speed_scaled_run(p, p.ground_speed_q or 0)
            p:set_collision("standing")
        end,

        on_update = function(p)
            local cfg = get_autorun_cfg()
            if not cfg or not cfg.active then
                p:set_state("shared.ground")
                return
            end
            if cfg.fly then
                p:set_state("autorun_fly")
                return
            end

            local cam_x = sa3.camera.x
            local scroll = cfg.scroll_speed or 4.0
            local view_w = cfg.screen_w or (sa3.camera and sa3.camera.view_width) or 240
            local min_sx = cfg.min_screen_x or 24
            local max_sx = cfg.max_screen_x or (view_w - 48)
            if view_w ~= 240 then
                if max_sx > view_w - 24 then max_sx = view_w - 24 end
                if min_sx > max_sx - 16 then min_sx = math.max(8, max_sx - 16) end
            end
            local fall_x = cfg.fall_behind_x or -16

            local keys = p.keys or 0
            local rel_vx = 0.0

            if I.band(keys, DPAD_RIGHT) ~= 0 then
                rel_vx = REL_MOVE_SPEED
            elseif I.band(keys, DPAD_LEFT) ~= 0 then
                rel_vx = -REL_MOVE_SPEED
            end

            -- Forced run: advance at track scroll speed + relative input
            local target_vx = scroll + rel_vx
            local new_x = p.x + target_vx
            local screen_x = new_x - cam_x

            -- Check fall-behind edge before clamping
            if screen_x < fall_x then
                if cfg.boss and cfg.boss.notify_fall_behind then
                    cfg.boss:notify_fall_behind(p)
                end
                screen_x = min_sx
            else
                screen_x = clamp(screen_x, min_sx, max_sx)
            end

            p.x = cam_x + screen_x
            p.speed_x = target_vx
            p.ground_speed = target_vx
            p.move_state = I.band(p.move_state, I.bnot(MS_FACING_LEFT))

            local in_air = I.band(p.move_state, MS_IN_AIR) ~= 0
            if not in_air then
                if p:pressed("jump") then
                    p.move_state = I.bor(p.move_state, MS_JUMPING)
                    p.speed_y = JUMP_VEL_Q / 256.0
                    p:play("jump")
                    p:set_collision("curled")
                    p:sound("jump")
                else
                    play_speed_scaled_run(p, p.ground_speed_q or 0)
                    p:set_collision("standing")
                    p:collide_ground()
                end
            else
                p.speed_y = p.speed_y + (GRAVITY_Q / 256.0)
                p.y = p.y + p.speed_y
                local ev = p:collide_air()
                if ev == "land" or ev == "land_rolling" or ev == "land_tag_charged" then
                    p.move_state = I.band(p.move_state, I.bnot(MS_JUMPING))
                    p.speed_y = 0
                    play_speed_scaled_run(p, p.ground_speed_q or 0)
                    p:set_collision("standing")
                end
            end

            -- Attack action (B button) while running
            if p:pressed("attack") then
                p.move_state = I.bor(p.move_state, MS_SPIN_ATTACK)
            end
        end,
    },

    ["autorun_hurt"] = {
        on_enter = function(p)
            autorun_recover[p.index] = RECOVER_FRAMES
            p:play("hit")
            p:set_collision("standing")
        end,

        on_update = function(p)
            local cfg = get_autorun_cfg()
            if not cfg or not cfg.active then
                autorun_recover[p.index] = nil
                p:set_state("shared.ground")
                return
            end

            local cam_x = sa3.camera.x
            local scroll = cfg.scroll_speed or 4.0
            local fall_x = cfg.fall_behind_x or -16
            local min_sx = cfg.min_screen_x or 24

            local t = autorun_recover[p.index] or 0
            if t > RECOVER_FRAMES * 0.5 then
                -- Knocked back relative to scrolling screen
                p.x = p.x + scroll + KNOCKBACK_VX
            else
                -- Recover forward toward safe position
                p.x = p.x + scroll + 1.5
            end

            local sx = p.x - cam_x
            if sx < fall_x then
                if cfg.boss and cfg.boss.notify_fall_behind then
                    cfg.boss:notify_fall_behind(p)
                end
                p.x = cam_x + min_sx
            end

            local next_t = t - 1
            autorun_recover[p.index] = next_t
            if next_t <= 0 then
                autorun_recover[p.index] = nil
                p:set_state(cfg.fly and "autorun_fly" or "autorun")
            end
        end,
    },

    ["autorun_fly"] = {
        on_enter = function(p)
            p.move_state = I.band(p.move_state, I.bnot(MS_FACING_LEFT))
            play_speed_scaled_run(p, p.ground_speed_q or 0)
            p:set_collision("standing")
        end,

        on_update = function(p)
            local cfg = get_autorun_cfg()
            if not cfg or not cfg.active then
                p:set_state("shared.ground")
                return
            end

            local cam_x = sa3.camera.x
            local cam_y = sa3.camera.y
            local scroll = cfg.scroll_speed or 4.5
            local view_w = cfg.screen_w or (sa3.camera and sa3.camera.view_width) or 240
            local view_h = cfg.screen_h or (sa3.camera and sa3.camera.view_height) or 160
            local min_sx = cfg.min_screen_x or 20
            local max_sx = cfg.max_screen_x or (view_w - 40)
            if view_w ~= 240 then
                if max_sx > view_w - 24 then max_sx = view_w - 24 end
                if min_sx > max_sx - 16 then min_sx = math.max(8, max_sx - 16) end
            end
            local min_sy = 20
            local max_sy = math.max(min_sy, view_h - 20)

            local keys = p.keys or 0
            local rx, ry = 0.0, 0.0
            if I.band(keys, DPAD_RIGHT) ~= 0 then rx = FLY_SPEED
            elseif I.band(keys, DPAD_LEFT) ~= 0 then rx = -FLY_SPEED end
            if I.band(keys, DPAD_DOWN) ~= 0 then ry = FLY_SPEED
            elseif I.band(keys, DPAD_UP) ~= 0 then ry = -FLY_SPEED end

            local sx = clamp((p.x + scroll + rx) - cam_x, min_sx, max_sx)
            local sy = clamp((p.y + ry) - cam_y, min_sy, max_sy)

            p.x = cam_x + sx
            p.y = cam_y + sy
            p.speed_x = scroll + rx
            p.speed_y = ry
            play_speed_scaled_run(p, I.q(scroll + rx))
        end,
    },
}
