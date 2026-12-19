-- Multiplayer Item Box (MP 023).
-- 1:1 GBA parity port of src/game/sa3/interactables/item_box_mp.c.

local function q8_low(res)
    return sa3.int.s8(res & 0xFF) * 256
end

local function q8_high(res)
    return sa3.int.s16(res & 0xFF00)
end

local function draw_mp_box(self, wx, wy, draw_box, idle_ticks, item_kind)
    local sy_off = sa3.int.i(self.icon_y_q)
    local scale_y = 1.0
    if draw_box then
        local t = idle_ticks or 0x100
        if t < 32 then
            scale_y = (t * 8) / 256.0
        elseif t < 416 then
            scale_y = 1.0
        else
            scale_y = ((480 - t) * 4) / 256.0
        end
    end

    if scale_y > 0.0 and scale_y < 2.0 then
        self.content_sprite.scale_y = scale_y
        self.content_sprite.variant = 15 + ((item_kind or self.item_kind) & 1)
        self.content_sprite:update()
        self.content_sprite:display(wx, wy + sy_off)

        if draw_box then
            self.box_sprite.scale_y = scale_y
            self.box_sprite:update()
            self.box_sprite:display(wx, wy + sy_off)
        end
    end
end

local function trigger_break(self, wx, wy, bp)
    local cfg = self.config or {}
    local spr = self.box_sprite

    if bp and bp.in_air then
        bp.speed_y_q = -3 * 256
        bp:set_anim("jump")
        bp.anim_prev = -1
        bp.in_air = true
        bp:set_state("shared.airborne_keep_anim")
    end

    local p_idx = sa3.stage.player_index or 0
    local p_local = sa3.players.get(p_idx)
    if p_local then
        spr:detach_player(p_local)
    end

    self.timer = 0
    self.item_kind = sa3.objects.get_stage_field("mp_itembox_kind")
    self.reward_bits = (self.item_kind + 1) << 4
    sa3.objects.play_se(cfg.sound or "se.itembox")

    self.cloud = self:add_sprite({
        anim = cfg.cloud_anim or "item_box_cloud_effect",
        variant = 0,
        priority = 1,
        oam_order = 12,
        auto_update = false,
        update_on_spawn = false,
    })

    if bp then
        local effect_type = self.reward_bits & 0xF0
        if effect_type == 0x10 then
            sa3.objects.mp_notify_itembox_effect(1, p_idx, 0x10)
            bp.timer_invisibility = 900
            bp.reserved_69 = 0x10
        elseif effect_type == 0x20 then
            local opp_idx = sa3.objects.get_stage_field("mp_opponent_index")
            local target_flags
            if opp_idx == p_idx then
                target_flags = 0xF & ~(1 << p_idx)
            else
                target_flags = 0xF & (1 << opp_idx)
            end
            self.reward_bits = self.reward_bits | target_flags
            sa3.objects.mp_notify_itembox_effect(2, p_idx, self.reward_bits)
        end
    end

    self.phase = 1 -- rising icon
end

return {
    anim = "item_box",
    icon_anim = "item_box_type",
    cloud_anim = "item_box_cloud_effect",
    sound = "se.itembox",
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local cfg = self.config or {}
        self.slot_id = (props and props.u4) or 0
        self.icon_y_q = 0
        self.timer = 0
        self.reward_bits = 0
        self.cycle_timer = 33
        self.item_kind = 0
        self.phase = 0 -- 0=intact, 1=rising, 2=holding, 3=respawn_wait
        self.cloud = nil

        self.box_sprite = self:add_sprite({
            anim = cfg.anim or "item_box",
            variant = 0,
            mosaic = true,
            priority = 1,
            oam_order = 24,
            speed = 1.0,
            auto_update = false,
            update_on_spawn = true,
        })
        self.content_sprite = self:add_sprite({
            anim = cfg.icon_anim or "item_box_type",
            variant = 15,
            mosaic = true,
            priority = 1,
            oam_order = 24,
            speed = 1.0,
            auto_update = false,
            update_on_spawn = true,
        })
    end,

    on_update = function(self)
        local wx = math.floor(self.x + 0.5)
        local wy = math.floor(self.y + 0.5)

        if self.cloud then
            if self.cloud:update() then
                self:remove_sprite(self.cloud)
                self.cloud = nil
            else
                self.cloud:display(wx, wy)
            end
        end

        if self.phase == 0 then
            if not sa3.collision.is_world_pt_active(wx, wy) then
                self:despawn(true)
                return
            end

            if sa3.objects.get_stage_field("mp_itembox_group") ~= self.slot_id then
                return
            end

            local idle_ticks = sa3.objects.get_stage_field("mp_itembox_timer")
            if idle_ticks > 480 then
                return
            end

            local item_kind = sa3.objects.get_stage_field("mp_itembox_kind") & 1
            local p = sa3.players.get(sa3.stage.player_index)
            local spr = self.box_sprite

            if sa3.objects.get_stage_field("item_box_claimed") == 1 then
                trigger_break(self, wx, wy, nil)
                draw_mp_box(self, wx, wy, false, idle_ticks, self.item_kind)
                return
            elseif idle_ticks > 32 and idle_ticks < 416 then
                if p then
                    if spr:collide_player(p, 0, 1, wx, wy) then
                        trigger_break(self, wx, wy, p)
                        draw_mp_box(self, wx, wy, false, idle_ticks, self.item_kind)
                        return
                    else
                        local res = spr:collide_solid(p, 0, wx, wy)
                        if res ~= 0 then
                            if (res & 0x10000) ~= 0 then
                                p.y_q = p.y_q + q8_low(res)
                                p.speed_y_q = 0
                            elseif (res & 0xC0000) ~= 0 then
                                p.x_q = p.x_q + q8_high(res)
                                p.speed_x_q = 0
                                p.ground_speed_q = 0
                            end
                        end
                    end
                end
            elseif p then
                spr:detach_player(p)
            end

            draw_mp_box(self, wx, wy, true, idle_ticks, item_kind)
        elseif self.phase == 1 then
            local t = self.timer
            self.timer = t + 1
            if t >= 60 then
                self.timer = 0
                self.phase = 2
            else
                self.icon_y_q = self.icon_y_q - 256
            end
            draw_mp_box(self, wx, wy, false, 0x100, self.item_kind)
        elseif self.phase == 2 then
            local t = self.timer
            self.timer = t + 1
            if t >= 30 then
                self.timer = 0
                self.phase = 3
            else
                draw_mp_box(self, wx, wy, false, 0x100, self.item_kind)
            end
        else
            if sa3.objects.get_stage_field("mp_itembox_timer") >= 480 then
                self.icon_y_q = 0
                self.timer = 0
                self.reward_bits = 0
                self.phase = 0
            end
        end
    end,
}
