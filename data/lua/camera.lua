-- Vanilla camera behavior (`camera.c:Camera_FollowLocalPlayer` & `Camera_FollowLinkedPlayer` -> Lua, Step 4A-2).
--
-- Registered through `sa3.camera` (Rule 13 verbs). Mods can tune following speed, deadzones,
-- or look-ahead via `sa3.camera.overwrite("default", { deadzone_x = 16, speed_y = 16 })`,
-- replace `on_update` completely, or add custom camera behaviors and switch with
-- `sa3.camera.set_active(id)`.
--
-- View size (`view_width`, `view_height`) and `zoom` remain read-only engine display settings (Rule W12).

local function clamp(v, lo, hi)
    if v < lo then return lo end
    if v > hi then return hi end
    return v
end

local function ashr(v, n)
    return v // (1 << n)
end

local function resolve_view_clamp(min_v, max_v, view_span, level_max, center_narrow, pre_ease)
    local eff_max = (level_max > 0 and max_v > level_max) and level_max or max_v
    if (eff_max - min_v) >= view_span then
        local hi = eff_max - (pre_ease and (view_span + 1) or view_span)
        if hi < min_v then hi = min_v end
        return min_v, hi
    end
    local pos = center_narrow and ((min_v + eff_max - view_span) // 2) or (eff_max - view_span)
    if level_max > 0 then
        local lvl_hi = math.max(0, level_max - view_span)
        if pos > lvl_hi then pos = lvl_hi end
    end
    if pos < 0 then pos = 0 end
    return pos, pos
end

local function update_default(cam, player, cfg, arg0)
    cam = cam or sa3.camera
    if not cam then return end
    cfg = cfg or {}
    local view_w = cam.view_width
    local view_h = cam.view_height
    local center_x = cam.view_center_x
    local center_y = cam.view_center_y

    local target = cam.resolved_target
    local target_x = target.x
    local target_y = target.y
    local target_speed_x_q = target.speed_x_q
    local is_point = target.is_point

    local max_lvl_x = 0
    local max_lvl_y = 0
    if not target.is_single_pak then
        max_lvl_x = cam.max_level_x
        max_lvl_y = cam.max_level_y
        if cam.max_y > max_lvl_y then cam.max_y = max_lvl_y end
        if cam.max_x > max_lvl_x then cam.max_x = max_lvl_x end
        if cam.min_y > max_lvl_y then cam.min_y = 0 end
        if cam.min_x > max_lvl_x then cam.min_x = 0 end
    end

    local new_x = cam.x
    local new_y = cam.y
    cam.dx = new_x
    cam.dy = new_y
    cam.shift_x = target.shift_x or 0
    cam.shift_y = target.shift_y or 0

    local lo_cam_x1, hi_cam_x1 = resolve_view_clamp(cam.min_x, cam.max_x, view_w, max_lvl_x, true, true)
    local lo_cam_y1, hi_cam_y1 = resolve_view_clamp(cam.min_y, cam.max_y, view_h, max_lvl_y, false, true)
    new_x = clamp(new_x, lo_cam_x1, hi_cam_x1)
    new_y = clamp(new_y, lo_cam_y1, hi_cam_y1)

    local delay = cam.follow_delay
    if delay ~= 0 then
        cam.follow_delay = delay - 1
    else
        local locks = cam.lock_flags
        local look_shift = cfg.look_ahead_shift or 5
        local vert_step = cfg.vertical_ease_step or 5

        if (locks & 1) == 0 then
            local vel_avg = ashr(target_speed_x_q + (cam.cam_x_vel_avg * 15), 4)
            cam.cam_x_vel_avg = vel_avg
            cam.target_x = target_x + cam.shift_x - center_x + ashr(vel_avg, look_shift)
        end

        if (locks & 2) == 0 then
            local v_off = cam.vertical_offset
            local desired_off = 0
            if not is_point then
                desired_off = (target.sprite_offset_y or 14) - 4
                if target.gravity_flipped then
                    desired_off = -desired_off
                end
            end
            if v_off ~= desired_off then
                if v_off < desired_off then
                    v_off = v_off + vert_step
                    if v_off > desired_off then v_off = desired_off end
                else
                    v_off = v_off - vert_step
                    if v_off < desired_off then v_off = desired_off end
                end
                cam.vertical_offset = v_off
            end
            cam.target_y = target_y + cam.shift_y - center_y + cam.look_offset_y + v_off
        end

        local dz_x = cam.deadzone_x
        local spd_x = ashr(cam.speed_x_q, 8)
        local diff_x = cam.target_x - new_x
        if diff_x > dz_x then
            local step = diff_x - dz_x
            if spd_x < step then step = spd_x end
            new_x = new_x + step
        elseif diff_x < -dz_x then
            local step = diff_x + dz_x
            if -spd_x > step then step = -spd_x end
            new_x = new_x + step
        end

        local lo_cam_x, hi_cam_x = resolve_view_clamp(cam.min_x, cam.max_x, view_w, max_lvl_x, true, false)
        new_x = clamp(new_x, lo_cam_x, hi_cam_x)

        local max_spd_x_q = cfg.max_speed_x_q or 4096 -- Q(16)
        local accel_x_q = cfg.accel_speed_x_q or 32   -- Q(0.125)
        if cam.speed_x_q < max_spd_x_q then
            cam.speed_x_q = cam.speed_x_q + accel_x_q
        end

        local air_max = cfg.air_deadzone_max or 24
        local air_step = cfg.air_deadzone_step or 4
        local dz_y = cam.deadzone_y
        if target.air_deadzone then
            dz_y = math.min(dz_y + air_step, air_max)
        else
            dz_y = math.max(dz_y - air_step, 0)
        end
        cam.deadzone_y = dz_y

        local spd_y = cam.speed_y
        local diff_y = cam.target_y - new_y
        if diff_y > dz_y then
            local step = diff_y - dz_y
            if spd_y < step then step = spd_y end
            new_y = new_y + step
        elseif diff_y < -dz_y then
            local step = diff_y + dz_y
            if -spd_y > step then step = -spd_y end
            new_y = new_y + step
        end

        local lo_cam_y, hi_cam_y = resolve_view_clamp(cam.min_y, cam.max_y, view_h, max_lvl_y, false, false)
        new_y = clamp(new_y, lo_cam_y, hi_cam_y)
    end

    local lo_cam_x, hi_cam_x = resolve_view_clamp(cam.min_x, cam.max_x, view_w, max_lvl_x, true, false)
    local lo_cam_y, hi_cam_y = resolve_view_clamp(cam.min_y, cam.max_y, view_h, max_lvl_y, false, false)
    new_x = clamp(new_x, lo_cam_x, hi_cam_x)
    new_y = clamp(new_y, lo_cam_y, hi_cam_y)

    new_x = new_x + cam.shake_x + cam.shake2_x
    new_y = new_y + cam.shake_y + cam.shake2_y
    cam.x = new_x
    cam.y = new_y

    if (arg0 or 0) == 0 then
        cam.dx = cam.dx - new_x
        cam.dy = cam.dy - new_y
    end
end

local function update_multiplayer(cam, player, cfg)
    cam = cam or sa3.camera
    if not cam then return end
    cfg = cfg or {}
    local view_w = cam.view_width
    local view_h = cam.view_height
    local center_y = cam.view_center_y
    local wrap_len = cfg.wrap_length or 0xA50

    local target = cam.resolved_target
    local max_lvl_x = (not target.is_single_pak) and (cam.max_level_x or 0) or 0
    local max_lvl_y = (not target.is_single_pak) and (cam.max_level_y or 0) or 0
    local locks = cam.lock_flags or 0
    local is_extra = sa3.stage and sa3.constants and (sa3.stage.zone == sa3.constants.ZONE_EXTRA)
    local eff_max_lvl_x = max_lvl_x
    if (locks & 1) == 0 and eff_max_lvl_x > 0 and eff_max_lvl_x < (wrap_len + view_w) then
        eff_max_lvl_x = wrap_len + view_w
    end
    -- While the stage scrolls by itself the camera runs the whole loop, 0 up to wrap_len, whatever the view's
    -- width. The GBA's map is wrap_len + 240 px wide, which is all a 240-px view needs; held to that map's right
    -- edge, a wider view stops short of the wrap point each lap, and the jump back to 0 then throws everything
    -- that flies along with the scroll across the screen.
    local cam_max_x = cam.max_x
    if (locks & 1) == 0 and cam_max_x < wrap_len + view_w then
        cam_max_x = wrap_len + view_w
    end
    local new_x = cam.x
    local new_y = cam.y
    cam.dx = new_x
    cam.dy = new_y
    cam.shift_x = target.shift_x or 0
    cam.shift_y = target.shift_y or 0

    local lo_cam_x1, hi_cam_x1 = resolve_view_clamp(cam.min_x, cam_max_x, view_w, eff_max_lvl_x, true, true)
    local lo_cam_y1, hi_cam_y1 = resolve_view_clamp(cam.min_y, cam.max_y, view_h, max_lvl_y, false, true)
    if is_extra and view_h > 240 then
        lo_cam_y1 = (240 - view_h) // 2
        hi_cam_y1 = lo_cam_y1
    end
    new_x = clamp(new_x, lo_cam_x1, hi_cam_x1)
    new_y = clamp(new_y, lo_cam_y1, hi_cam_y1)

    local delay = cam.follow_delay
    if delay ~= 0 then
        cam.follow_delay = delay - 1
    else
        local vert_step = cfg.vertical_ease_step or 5

        if (locks & 1) == 0 then
            local timer = sa3.stage.timer or 0
            local tx = ((timer * 4) % wrap_len) & (~3)
            local threshold = ((sa3.stage.player_index or 0) * 4) + 4
            cam.target_x = tx
            if tx < threshold and cam.wrap_offset == 0 then
                cam.wrap_offset = -wrap_len
                cam.x = tx
                new_x = 0
            else
                cam.wrap_offset = 0
            end
        end

        if (locks & 2) == 0 then
            local v_off = cam.vertical_offset
            local desired_off = 0
            if not target.is_point then
                desired_off = (target.sprite_offset_y or 14) - 4
                if target.gravity_flipped then
                    desired_off = -desired_off
                end
            end
            if v_off ~= desired_off then
                if v_off < desired_off then
                    v_off = math.min(v_off + vert_step, desired_off)
                else
                    v_off = math.max(v_off - vert_step, desired_off)
                end
                cam.vertical_offset = v_off
            end
            cam.target_y = target.y + cam.shift_y - center_y + cam.look_offset_y + v_off
        end

        local dz_x = cam.deadzone_x
        local spd_x = ashr(cam.speed_x_q, 8)
        local diff_x = cam.target_x - cam.x
        if diff_x > dz_x then
            local step = diff_x - dz_x
            if spd_x < step then step = spd_x end
            new_x = new_x + step
        elseif diff_x < -dz_x then
            local step = diff_x + dz_x
            if -spd_x > step then step = -spd_x end
            new_x = new_x + step
        end

        local lo_cam_x, hi_cam_x = resolve_view_clamp(cam.min_x, cam_max_x, view_w, eff_max_lvl_x, true, false)
        new_x = clamp(new_x, lo_cam_x, hi_cam_x)

        local max_spd_x_q = cfg.max_speed_x_q or 4096
        local accel_x_q = cfg.accel_speed_x_q or 32
        if cam.speed_x_q < max_spd_x_q then
            cam.speed_x_q = cam.speed_x_q + accel_x_q
        end

        local air_max = cfg.air_deadzone_max or 24
        local air_step = cfg.air_deadzone_step or 4
        local dz_y = cam.deadzone_y
        if target.air_deadzone then
            dz_y = math.min(dz_y + air_step, air_max)
        else
            dz_y = math.max(dz_y - air_step, 0)
        end
        cam.deadzone_y = dz_y

        local spd_y = cam.speed_y
        local diff_y = cam.target_y - new_y
        if diff_y > dz_y then
            local step = diff_y - dz_y
            if spd_y < step then step = spd_y end
            new_y = new_y + step
        elseif diff_y < -dz_y then
            local step = diff_y + dz_y
            if -spd_y > step then step = -spd_y end
            new_y = new_y + step
        end

        local lo_cam_y, hi_cam_y = resolve_view_clamp(cam.min_y, cam.max_y, view_h, max_lvl_y, false, false)
        if is_extra and view_h > 240 then
            lo_cam_y = (240 - view_h) // 2
            hi_cam_y = lo_cam_y
        end
        new_y = clamp(new_y, lo_cam_y, hi_cam_y)
    end

    local lo_cam_x, hi_cam_x = resolve_view_clamp(cam.min_x, cam_max_x, view_w, eff_max_lvl_x, true, false)
    local lo_cam_y, hi_cam_y = resolve_view_clamp(cam.min_y, cam.max_y, view_h, max_lvl_y, false, false)
    if is_extra and view_h > 240 then
        lo_cam_y = (240 - view_h) // 2
        hi_cam_y = lo_cam_y
    end
    new_x = clamp(new_x, lo_cam_x, hi_cam_x)
    new_y = clamp(new_y, lo_cam_y, hi_cam_y)

    cam.x = new_x + cam.shake_x + cam.shake2_x
    cam.y = new_y + cam.shake_y + cam.shake2_y
end

local default_def = {
    deadzone_x = 8,
    max_speed_x_q = 4096,
    accel_speed_x_q = 32,
    speed_y = 12,
    air_deadzone_max = 24,
    air_deadzone_step = 4,
    vertical_ease_step = 5,
    look_ahead_shift = 5,
    on_update = update_default,
    on_update_multiplayer = update_multiplayer,
}

local multiplayer_def = {
    deadzone_x = 8,
    max_speed_x_q = 4096,
    accel_speed_x_q = 32,
    speed_y = 12,
    air_deadzone_max = 24,
    air_deadzone_step = 4,
    vertical_ease_step = 5,
    wrap_length = 0xA50,
    on_update = update_multiplayer,
    on_update_multiplayer = update_multiplayer,
}

local reg = (sa3.camera and sa3.camera.add) and sa3.camera or sa3.camera_behaviors
if reg and reg.add then
    reg.add("default", default_def)
    reg.add("multiplayer", multiplayer_def)
end

return {
    default = default_def,
    multiplayer = multiplayer_def,
}
