-- Omochao (SP 066).
-- 1:1 GBA parity port of src/game/sa3/interactables/omochao.c.

local PICKUP_ANIMS = {
    [0] = "omochao1",
    [1] = "omochao2",
    [2] = "omochao3",
    [3] = "omochao4",
    [4] = "omochao5",
}

local DPAD_UP = 0x0040
local A_OR_B = 0x0003

return {
    anim = "omochao0",
    sound_pickup_1 = "se.pickup_omochao_1",
    sound_pickup_2 = "se.pickup_omochao_2",
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local cfg = self.config or {}
        local mode = sa3.stage and sa3.stage.game_mode or 0
        local text_id = (props and props.u4) or (props and props.hint_id) or 0
        local unlocked_zones = (sa3.save and sa3.save.unlocked_zones) or 0

        -- SHOULD_SPAWN(textId)
        if mode ~= 0 or (text_id == 44 and unlocked_zones <= 7) then
            self:despawn(false)
            return
        end

        self.text_id = text_id
        self.hint_text = (props and props.text) or ""
        self.state = 0 -- 0=idle, 1=open_anim, 2=showing, 3=close_anim
        self.timer = 16
        self.picker_bits = 0
        self.carrier = nil

        self.sprite = self:add_sprite({
            anim = cfg.anim or "omochao0",
            variant = 1,
            priority = 1,
            oam_order = 24,
            speed = 1.0,
            auto_update = false,
            update_on_spawn = true,
        })
    end,

    on_update = function(self)
        local cfg = self.config or {}
        local spr = self.sprite
        local wx = math.floor(self.x + 0.5)
        local wy = math.floor(self.y + 0.5)
        local p0 = sa3.players.get(sa3.stage.player_index)
        local p1 = p0 and p0.partner

        if self.state == 0 then
            -- OmochaoPickUp
            local sb = 0
            for i = 0, 1 do
                local p = (i == 0) and p0 or p1
                if p and p.some_index ~= 2 and p.some_index ~= 5
                    and not p.in_air
                    and p.anim_state == 0
                    and not p.standing_on_object
                    and p.interactive
                    and spr:collide_player(p, 0, 0, wx, wy)
                    and (p.keys_pressed & DPAD_UP) ~= 0
                then
                    sb = 1 << i
                end
            end

            if sb ~= 0 then
                self.picker_bits = sb
                for i = 0, 1 do
                    local p = (i == 0) and p0 or p1
                    if p then
                        if (sb & (1 << i)) ~= 0 then
                            sa3.objects.player_reset_move_fx(p)
                            p:set_anim("omochao_pick_up")
                            p:set_state("omochao_pick_pose")
                            self.carrier = p
                            spr.anim = PICKUP_ANIMS[p.character] or "omochao1"
                            spr.variant = 0
                            spr.flip_h = not p.facing_left
                            spr.oam_order = 17
                            sa3.objects.player_play_song(p, cfg.sound_pickup_2 or "se.pickup_omochao_2")
                        else
                            p.visible = false
                        end
                    end
                end

                self.state = 1
                self.timer = 16
                sa3.objects.set_stage_field("unk4", 4)
                sa3.objects.set_stage_field("unkb9", 1 << sa3.stage.player_index)
                sa3.objects.set_stage_field("unk85", 1)
                sa3.objects.play_se(cfg.sound_pickup_1 or "se.pickup_omochao_1")
                if sa3.notifications and sa3.notifications.show then
                    sa3.notifications.show(self.hint_text ~= "" and self.hint_text or tostring(self.text_id))
                end
            end
        elseif self.state == 1 then
            sa3.objects.set_stage_field("unk4", 4)
            sa3.objects.set_stage_field("unkb9", 1 << sa3.stage.player_index)
            sa3.objects.set_stage_field("unk85", 1)
            if p0 then
                p0.cam_offset_y_q = p0.cam_offset_y_q - 64 -- Q(0.25)
            end
            self.timer = self.timer - 1
            if self.timer == 0 then
                self.state = 2
            end
        elseif self.state == 2 then
            sa3.objects.set_stage_field("unk4", 4)
            sa3.objects.set_stage_field("unkb9", 1 << sa3.stage.player_index)
            sa3.objects.set_stage_field("unk85", 1)
            if p0 then
                p0.cam_offset_y_q = -4 * 256
            end
            local dismissed = p0 and ((p0.keys_pressed & A_OR_B) ~= 0)
            if dismissed then
                self.timer = 16
                self.state = 3
            end
        elseif self.state == 3 then
            sa3.objects.set_stage_field("unk4", 4)
            sa3.objects.set_stage_field("unkb9", 1 << sa3.stage.player_index)
            sa3.objects.set_stage_field("unk85", 1)
            if p0 then
                p0.cam_offset_y_q = p0.cam_offset_y_q + 64
            end
            if self.timer == 16 then
                for i = 0, 1 do
                    local p = (i == 0) and p0 or p1
                    if p and (self.picker_bits & (1 << i)) ~= 0 then
                        p:set_anim("omochao_pick_sit_down")
                        p:set_state("omochao_pick_pose")
                    end
                end
            end
            self.timer = self.timer - 1
            if self.timer == 0 then
                for i = 0, 1 do
                    local p = (i == 0) and p0 or p1
                    if p then
                        p.visible = true
                        if (self.picker_bits & (1 << i)) ~= 0 then
                            p:set_state("shared.ground")
                        end
                    end
                end
                self.state = 0
                self.carrier = nil
                spr.anim = cfg.anim or "omochao0"
                spr.variant = 1
                spr.flip_h = false
                spr.priority = 1
                spr.oam_order = 24
                sa3.objects.set_stage_field("unk4", 3)
                sa3.objects.set_stage_field("unkb9", 0)
                sa3.objects.set_stage_field("unk85", 0)
            end
        end

        -- sub_8038548
        if not sa3.collision.is_world_pt_active(wx, wy) then
            self:despawn(true)
            return
        end

        spr:update()
        if self.carrier then
            spr:display(sa3.int.i(self.carrier.x_q), sa3.int.i(self.carrier.y_q))
        else
            spr:display(wx, wy)
        end
    end,
}
