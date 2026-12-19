-- Hub Portal Object: Zone Warp (IA 003).
-- 1:1 GBA port of zone_warp.c with sa3.hubs multi-world cycling support.

local I = sa3.int

local DPAD_UP           = 0x0040
local DPAD_DOWN         = 0x0080
local MS_TAG_SUMMONED        = 0x01000000
local MS_OBJECT_CONTROLLED       = 0x10000000
local MS_PULL_FLAGS     = 0x30000002 -- MOVE_FLAG_NO_PLAYER_BUMP | MOVE_FLAG_OBJECT_CONTROLLED | MOVE_FLAG_SPINNING
local ACT_SLOT_HUB_AREA = 2

local function update_and_display(self)
    local wx, wy = self.world_x, self.world_y
    if not sa3.collision.is_world_pt_active(wx, wy) then
        self:despawn(true)
        return false
    end
    if self.sprite then
        self.sprite:update()
        self.sprite:display(wx, wy)
    end
    return true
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
        self.phase = "idle"
        self.counter = 0

        local dest_zone
        local slot
        if self.from_map_entity then
            local u4 = props.u4 or 0
            slot = 6
            for bit = 0, 5 do
                if I.band(u4, I.shl(1, bit)) ~= 0 then
                    slot = bit
                    break
                end
            end
            dest_zone = slot
            if sa3.stage.zone <= dest_zone then
                dest_zone = dest_zone + 1
            end
            local unlocked_zones = (sa3.save and sa3.save.unlocked_zones) or 1
            if (unlocked_zones - 1) < dest_zone then
                -- GBA ZoneWarp_Create: does not mark initialized when locked.
                self:despawn(true)
                return
            end
        else
            slot = props.slot or 0
            self.portal_id = props.portal_id or ("zone_warp_" .. tostring(slot))
            if self.hub_id and sa3.hubs and sa3.hubs.is_portal_unlocked then
                if not sa3.hubs.is_portal_unlocked(self.hub_id, self.portal_id) then
                    self:despawn(false)
                    return
                end
            end
            if props.dest_zone ~= nil then
                dest_zone = props.dest_zone
            else
                local cur_zone = sa3.stage and sa3.stage.zone or 0
                dest_zone = (slot >= cur_zone) and (slot + 1) or slot
            end
        end

        self.dest_zone = dest_zone
        self.portal_id = self.portal_id or ("zone_warp_" .. tostring(slot))

        self.sprite = self:add_sprite({
            anim = props.icon or "zone_warp",
            variant = (props.variant ~= nil) and props.variant or (dest_zone * 2 + 1),
            priority = 0,
            oam_order = 8,
            world_space = true,
            auto_update = false,
            update_on_spawn = false,
        })
    end,

    on_update = function(self)
        local wx, wy = self.world_x, self.world_y
        local p = sa3.player(0)

        if self.phase == "exec" then
            if (not self.from_map_entity) and self.hub_id and sa3.hubs and sa3.hubs.enter_portal then
                sa3.hubs.enter_portal(self.hub_id, self.portal_id, 0)
                return
            end
            local dest_lvl = sa3.stage.level_id(self.dest_zone, ACT_SLOT_HUB_AREA)
            sa3.objects.set_stage_field("next_map_index", dest_lvl)
            sa3.objects.set_stage_field("next_warp_id", 0)
            if (sa3.stage.game_mode or 0) >= 5 then
                sa3.objects.mp_notify_stage_warp(dest_lvl, 0, 0)
            end
            sa3.objects.teardown_stage_for_warp()
            sa3.objects.show_zone_name(self.dest_zone, 0, 0, true)
            return
        end

        if self.phase == "cancel_fall" then
            if p then
                p.y_q = p.y_q + p.speed_y_q
                p.speed_y_q = p.speed_y_q + 42 -- Q(42 / 256)
            end
            if not update_and_display(self) then
                return
            end
            self.counter = self.counter - 1
            if self.counter == 0 then
                if p and (not (self.sprite and self.sprite:collide_player(p, 0, 0, wx, wy))) then
                    p.move_state = I.band(p.move_state, I.bnot(MS_OBJECT_CONTROLLED))
                    self.phase = "idle"
                end
            end
            return
        end

        if self.phase == "hold" then
            if not update_and_display(self) then
                return
            end
            if not p then
                self.phase = "idle"
                return
            end
            p.hide_limbs_once = 1
            self.counter = self.counter - 1
            if I.band(p.keys, DPAD_DOWN) ~= 0 or I.band(p.move_state, MS_TAG_SUMMONED) ~= 0 then
                p:set_state("airborne_spin_ball")
                self.phase = "cancel_fall"
                self.counter = 30
            elseif self.counter == 0 or I.band(p.keys, DPAD_UP) ~= 0 then
                self.phase = "exec"
                self.counter = 30
            end
            return
        end

        if self.phase == "pull" then
            if p then
                local qwx = I.shl(wx, 8)
                local qwy = I.shl(wy, 8)
                if qwx ~= p.x_q then
                    if qwx < p.x_q then
                        p.x_q = p.x_q - 0x200
                        if p.x_q <= qwx then p.x_q = qwx end
                    else
                        p.x_q = p.x_q + 0x200
                        if p.x_q >= qwx then p.x_q = qwx end
                    end
                end
                if qwy ~= p.y_q then
                    if qwy < p.y_q then
                        p.y_q = p.y_q - 0x200
                        if p.y_q <= qwy then p.y_q = qwy end
                    else
                        p.y_q = p.y_q + 0x200
                        if p.y_q >= qwy then p.y_q = qwy end
                    end
                end
                if p.x_q == qwx and p.y_q == qwy then
                    self.phase = "hold"
                    self.counter = 120
                end
            end
            if not update_and_display(self) then
                return
            end
            if p and I.band(p.move_state, MS_TAG_SUMMONED) ~= 0 then
                self.phase = "cancel_fall"
                self.counter = 30
            end
            return
        end

        -- Idle (ZoneWarp_TaskAwaitPlayer)
        if (not self.from_map_entity) and self.hub_id and sa3.input and sa3.input.action_pressed and sa3.hubs and sa3.hubs.cycle_portal then
            if sa3.input.action_pressed("l") then
                sa3.hubs.cycle_portal(self.hub_id, self.portal_id, -1)
            elseif sa3.input.action_pressed("r") then
                sa3.hubs.cycle_portal(self.hub_id, self.portal_id, 1)
            end
        end

        if p and sa3.collision.is_player_interactive(p) and sa3.stage.player_index == 0 then
            if self.sprite and self.sprite:collide_player(p, 0, 0, wx, wy) then
                sa3.objects.player_reset_move_fx(p)
                p.move_state = I.bor(p.move_state, MS_PULL_FLAGS)
                p:set_anim("spin_neutral")
                p.ground_speed_q = 0
                p.speed_x_q = 0
                p.speed_y_q = 0
                p:stop_sound("fly")
                sa3.objects.play_se("se.spin_attack")
                self.phase = "pull"
            end
        end

        update_and_display(self)
    end,
}
