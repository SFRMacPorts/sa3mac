-- Hub Portal Object: Bonus / Boss UFO (IA 099).
-- 1:1 GBA port of bonus_ufo.c with sa3.hubs custom-portal support.

local I = sa3.int

local ACT_SLOT_BOSS          = 7
local ACT_SLOT_BONUS_CAPSULE = 8
local ACT_SLOT_BONUS_ENEMIES = 9

local UFO_ACTS = {
    [0] = ACT_SLOT_BOSS,
    [1] = ACT_SLOT_BONUS_CAPSULE,
    [2] = ACT_SLOT_BONUS_ENEMIES,
}

local SLOT_PORTALS = {
    [0] = "boss",
    [1] = "bonus_capsule",
    [2] = "bonus_enemies",
}

local MS_BLOCK_ABDUCT = 0x01000304 -- MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_EXITING_ACT | MOVE_FLAG_DEAD | MOVE_FLAG_IN_AIR

local function draw_ufo(self)
    local wx, wy = self.world_x, self.world_y
    if not sa3.collision.is_world_pt_active(wx, wy) then
        self:despawn(true)
        return false
    end
    self.ufo_left:update()
    self.ufo_right:update()
    self.ufo_left:display(wx, wy)
    self.ufo_right:display(wx, wy)
    return true
end

local function draw_ray(self)
    local wx, wy = self.world_x, self.world_y
    self.ray_left:update()
    self.ray_right:update()
    self.ray_left:display(wx, wy)
    self.ray_right:display(wx, wy)
end

local function set_ufo_variant(self, v)
    self.ufo_left.variant = v
    self.ufo_right.variant = v
end

return {
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        props = props or {}
        self.world_x = math.floor(self.x + 0.5)
        self.world_y = math.floor(self.y + 0.5)
        self.from_map_entity = (props.from_map_entity == true)
        self.hub_id = props.hub_id or (sa3.hubs and sa3.hubs.active and sa3.hubs.active()) or nil

        local zone = sa3.stage and sa3.stage.zone or 0
        if zone > 6 then zone = 0 end

        local slot
        if self.from_map_entity then
            slot = sa3.objects.first_set_bit(props.u4 or 0, 3)
            self.q_left   = I.shl(self.world_x + (props.s0 or 0) * 8, 8)
            self.q_right  = self.q_left + I.shl((props.u2 or 0) * 8, 8)
            self.q_top    = I.shl(self.world_y + (props.s1 or 0) * 8, 8)
            self.q_bottom = self.q_top + I.shl((props.u3 or 0) * 8, 8)
        else
            slot = props.slot or 0
            local bx = props.beam_x or -16
            local by = props.beam_y or 0
            local bw = props.beam_w or 32
            local bh = props.beam_h or 64
            self.q_left   = I.shl(self.world_x + bx, 8)
            self.q_right  = I.shl(self.world_x + bx + bw, 8)
            self.q_top    = I.shl(self.world_y + by, 8)
            self.q_bottom = I.shl(self.world_y + by + bh, 8)
        end

        self.portal_id = props.portal_id or SLOT_PORTALS[slot] or ("bonus_ufo_" .. tostring(slot))
        self.ufo_act = UFO_ACTS[slot] or ACT_SLOT_BOSS
        self.warp_delay = 60
        self.ray_active = 0
        self.phase = "idle"

        local stage_bits = (sa3.save and sa3.save.get_stage_bits) and sa3.save:get_stage_bits(zone) or 0
        local played_flags = sa3.objects.get_stage_field("bonus_games_played", zone)
        local base_var
        if self.ufo_act == ACT_SLOT_BOSS then
            if I.band(stage_bits, 0x8) ~= 0 then
                base_var = 8 -- boss already cleared ("closed")
            elseif I.band(stage_bits, 0x7) == 0x7 then
                base_var = 4 -- acts 1-3 cleared ("active")
            else
                base_var = 7 -- locked
            end
        elseif (self.ufo_act == ACT_SLOT_BONUS_CAPSULE and I.band(played_flags, 0x1) == 0)
            or (self.ufo_act == ACT_SLOT_BONUS_ENEMIES and I.band(played_flags, 0x2) == 0) then
            base_var = 0
        else
            base_var = 3
        end
        self.base_variant = base_var

        local ufo_anim = props.icon or "bonus_ufo"
        local ray_anim = props.ray_icon or "bonus_ufo_ray"

        self.ufo_left = self:add_sprite({
            anim = ufo_anim,
            variant = base_var,
            priority = 1,
            oam_order = 11,
            world_space = true,
            auto_update = false,
            update_on_spawn = true,
        })
        self.ufo_right = self:add_sprite({
            anim = ufo_anim,
            variant = base_var,
            flip_h = true,
            priority = 1,
            oam_order = 11,
            world_space = true,
            auto_update = false,
            update_on_spawn = true,
        })
        self.ray_left = self:add_sprite({
            anim = ray_anim,
            variant = 0,
            priority = 1,
            oam_order = 12,
            world_space = true,
            auto_update = false,
            update_on_spawn = true,
        })
        self.ray_right = self:add_sprite({
            anim = ray_anim,
            variant = 0,
            flip_h = true,
            priority = 1,
            oam_order = 12,
            world_space = true,
            auto_update = false,
            update_on_spawn = true,
        })
        self.sprite = self.ufo_left
    end,

    on_update = function(self)
        local p = sa3.player()

        if self.phase == "abduct_close" then
            if self.ray_left.anim_over and self.ray_active ~= 0 then
                self.ray_active = 0
                set_ufo_variant(self, self.base_variant + 2)
                sa3.objects.stop_se("se.bonus_ufo")
            elseif self.ufo_left.anim_over and self.ufo_left.variant ~= (self.base_variant + 3) then
                set_ufo_variant(self, self.base_variant + 3)
                if self.from_map_entity then
                    if p then
                        p.gimmick_arg = self.ufo_act + sa3.stage.zone * 10
                        p:set_state("bonus_ufo_abducted")
                    end
                elseif self.hub_id and sa3.hubs and sa3.hubs.enter_portal then
                    sa3.hubs.enter_portal(self.hub_id, self.portal_id, 0)
                end
            end

            if draw_ufo(self) and self.ray_active ~= 0 then
                draw_ray(self)
            end
            return
        end

        if self.phase == "abduct_pull" then
            if self.warp_delay == 0 then
                if p then
                    local qwx = I.shl(self.world_x, 8)
                    local qwy = I.shl(self.world_y, 8)
                    if p.x_q < qwx then
                        p.x_q = p.x_q + 0x100
                    elseif p.x_q > qwx then
                        p.x_q = p.x_q - 0x100
                    end
                    if p.y_q > qwy then
                        p.y_q = p.y_q - 0x100
                    end
                    if p.y_q <= qwy then
                        self.ray_left.variant = self.ray_left.variant + 1
                        self.ray_right.variant = self.ray_right.variant + 1
                        self.phase = "abduct_close"
                    end
                end
            else
                self.warp_delay = self.warp_delay - 1
            end

            if draw_ufo(self) then
                draw_ray(self)
            end
            return
        end

        -- Idle (BonusUfo_TaskWatchPlayers)
        local zone = sa3.stage.zone
        if zone > 6 then zone = 0 end
        local stage_bits = (sa3.save and sa3.save.get_stage_bits) and sa3.save:get_stage_bits(zone) or 0
        local played_flags = sa3.objects.get_stage_field("bonus_games_played", zone)

        local available
        if self.from_map_entity then
            available = (self.ufo_act == ACT_SLOT_BOSS and I.band(stage_bits, 0x7) == 0x7)
                or (self.ufo_act == ACT_SLOT_BONUS_CAPSULE and I.band(played_flags, 0x1) == 0)
                or (self.ufo_act == ACT_SLOT_BONUS_ENEMIES and I.band(played_flags, 0x2) == 0)
        else
            available = (not (self.hub_id and sa3.hubs and sa3.hubs.is_portal_unlocked))
                or sa3.hubs.is_portal_unlocked(self.hub_id, self.portal_id)
        end

        if available and p and I.band(p.move_state, MS_BLOCK_ABDUCT) == 0 then
            local a0 = p.anim_state
            local abs_gs = p.ground_speed_q < 0 and -p.ground_speed_q or p.ground_speed_q
            if a0 ~= 238 and a0 ~= 239 and a0 ~= 244 and a0 ~= 245
                and sa3.stage.player_index == 0
                and abs_gs < 0x80
                and p.x_q > self.q_left and p.x_q < self.q_right
                and p.y_q > self.q_top and p.y_q < self.q_bottom then
                sa3.objects.set_stage_field("stage_state", 8)
                sa3.objects.player_reset_move_fx(p)
                sa3.objects.play_se("se.bonus_ufo")

                p:set_anim("look_up")
                p:set_state("frozen_for_stage_exit")
                self.ray_active = 1

                if self.ufo_act == ACT_SLOT_BOSS then
                    if I.band(stage_bits, 0x8) ~= 0 then
                        self.base_variant = 8
                    elseif I.band(stage_bits, 0x7) == 0x7 then
                        self.base_variant = 4
                    end
                else
                    self.base_variant = 0
                end

                set_ufo_variant(self, self.base_variant + 1)
                self.phase = "abduct_pull"
            end
        end

        draw_ufo(self)
    end,
}
