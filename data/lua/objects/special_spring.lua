-- Hub Portal Object: Special Spring (IA 097).
-- 1:1 GBA port of special_spring.c with sa3.hubs custom-portal support.

local I = sa3.int

local GAME_MODE_SINGLE_PLAYER = 0
local DPAD_RIGHT              = 0x0010
local DPAD_LEFT               = 0x0020
local MOVESTATE_40            = 0x00000040

return {
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        props = props or {}
        self.world_x = math.floor(self.x + 0.5)
        self.world_y = math.floor(self.y + 0.5)
        self.from_map_entity = (props.from_map_entity == true)
        self.hub_id = props.hub_id or (sa3.hubs and sa3.hubs.active and sa3.hubs.active()) or nil
        self.portal_id = props.portal_id or "special_spring"
        self.custom_triggered = false
        self.custom_timer = 0

        self.sprite = self:add_sprite({
            anim = props.icon or "special_spring",
            variant = props.variant or 0,
            priority = 1,
            oam_order = 24,
            world_space = true,
            auto_update = false,
            update_on_spawn = true,
        })

        local zone = sa3.stage and sa3.stage.zone or 0
        local has_emerald = sa3.emeralds and sa3.emeralds.has and sa3.emeralds.has(zone) or false
        self.was_completed = has_emerald
        if has_emerald then
            self.crown_sprite = self:add_sprite({
                anim = "act_ring",
                variant = 3,
                priority = 1,
                oam_order = 24,
                world_space = true,
                auto_update = false,
                update_on_spawn = true,
            })
        end
    end,

    on_update = function(self)
        local wx, wy = self.world_x, self.world_y
        local p = sa3.player()

        if self.custom_triggered then
            self.custom_timer = self.custom_timer + 1
            if self.custom_timer == 18 and self.sprite then
                self.sprite.variant = 1
            end
            if self.custom_timer >= 48 then
                self.custom_triggered = false
                if sa3.hubs and sa3.hubs.enter_portal and self.hub_id then
                    sa3.hubs.enter_portal(self.hub_id, self.portal_id, 0)
                end
            end
        elseif p and sa3.collision.is_player_interactive(p) and self.sprite then
            local mask = self.sprite:collide_solid(p, 0, wx, wy)
            if mask ~= 0 then
                if I.band(mask, 0x10000) ~= 0 then
                    local zone = sa3.stage.zone
                    local sp_keys = (sa3.save and sa3.save.get_special_keys) and sa3.save:get_special_keys(zone) or 0
                    if self.from_map_entity then
                        if sp_keys > 0 and sa3.stage.game_mode == GAME_MODE_SINGLE_PLAYER then
                            sa3.save:set_special_keys(zone, sp_keys - 1)
                            p:set_state("special_spring_launch")
                            local partner = p.partner
                            if partner and partner.role == 2 then
                                partner:set_state("warp_ring_enter")
                            end
                            self.sprite.variant = 2
                            sa3.objects.play_se("se.special_spring")
                            sa3.objects.set_stage_field("unk4", 4)
                        else
                            local q_dy = I.s16(I.shl(I.band(mask, 0x00FF), 8))
                            p.y_q = p.y_q + q_dy
                        end
                    elseif self.hub_id and sa3.hubs and sa3.hubs.enter_portal then
                        local unlocked = (not sa3.hubs.is_portal_unlocked) or sa3.hubs.is_portal_unlocked(self.hub_id, self.portal_id)
                        if unlocked then
                            self.custom_triggered = true
                            self.custom_timer = 0
                            self.sprite.variant = 2
                            sa3.objects.play_se("se.special_spring")
                            p:set_state("stage_flow.special_spring_launch")
                            local partner = p.partner
                            if partner and partner.role == 2 then
                                partner:set_state("stage_flow.act_ring_warp")
                            end
                        else
                            local q_dy = I.s16(I.shl(I.band(mask, 0x00FF), 8))
                            p.y_q = p.y_q + q_dy
                        end
                    end
                elseif I.band(mask, 0xC0000) ~= 0 then
                    p.speed_x_q = 0
                    p.ground_speed_q = 0
                    local q_dx = I.s16(I.band(mask, 0xFF00))
                    p.x_q = p.x_q + q_dx
                    if I.band(mask, 0x40000) ~= 0 and I.band(p.keys, DPAD_LEFT) ~= 0 then
                        p.x_q = p.x_q - 256
                        p.move_state = I.bor(p.move_state, MOVESTATE_40)
                    elseif I.band(mask, 0x80000) ~= 0 and I.band(p.keys, DPAD_RIGHT) ~= 0 then
                        p.x_q = p.x_q + 256
                        p.move_state = I.bor(p.move_state, MOVESTATE_40)
                    end
                else
                    local q_dy = I.s16(I.shl(I.band(mask, 0x00FF), 8))
                    p.y_q = p.y_q + q_dy
                end
            end
        end

        if not sa3.collision.is_world_pt_active(wx, wy) then
            self:despawn(true)
            return
        end
        if self.sprite then
            self.sprite:update()
            self.sprite:display(wx, wy)
        end
        if self.crown_sprite then
            self.crown_sprite:update()
            self.crown_sprite:display(wx, wy - 24)
        end
    end,
}
