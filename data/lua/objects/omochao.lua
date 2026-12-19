-- Omochao (SP 066).
-- 1:1 GBA parity port of src/game/sa3/interactables/omochao.c.

local PICKUP_ANIMS = {
    [0] = "omochao1",
    [1] = "omochao2",
    [2] = "omochao3",
    [3] = "omochao4",
    [4] = "omochao5",
}

local DPAD_UP                     = 0x0040
local A_OR_B                      = 0x0003
local MOVE_FLAG_OBJECT_CONTROLLED = 0x10000000
local DISPCNT_WIN0_ON             = 0x2000
local DISPCNT_WIN1_ON             = 0x4000
local BLDCNT_WIN1_LIGHTEN         = 0x3FAF
local WININ_OMO_BOX               = 0x3F1F
local WINOUT_OMO_BOX              = 0x001F

return {
    anim = "omochao0",
    sound_pickup_1 = "se.pickup_omochao_1",
    sound_pickup_2 = "se.pickup_omochao_2",
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        self.state = 0 -- 0=idle, 1=open_anim, 2=showing, 3=close_anim
        self.timer = 16
        self.picker_bits = 0
        self.carrier = nil
        self.notif = nil
        self.owns_win_blend = false

        local cfg = self.config or {}
        local mode = sa3.stage and sa3.stage.game_mode or 0
        local text_id = (props and props.u4) or (props and props.hint_id) or 0
        local unlocked_zones = (sa3.save and sa3.save.unlocked_zones) or 0

        -- OMOCHAO_CAN_SPAWN(textId)
        if mode ~= 0 or (text_id == 44 and unlocked_zones <= 7) then
            self:despawn(false)
            return
        end

        self.text_id = text_id
        self.hint_text = (props and props.text) or ""

        self.sprite = self:add_sprite({
            anim = cfg.anim or "omochao0",
            variant = 1,
            priority = 1,
            oam_order = 24,
            speed = 1.0,
            auto_update = false,
            update_on_spawn = true,
        })
        self.s2 = self:add_sprite({
            anim = "ui_prompt_button",
            variant = 0,
            priority = 0,
            oam_order = 0,
            world_space = false,
            auto_update = false,
            update_on_spawn = true,
        })
    end,

    on_despawn = function(self)
        if self.notif then
            self.notif:destroy()
            self.notif = nil
        end
        if self.owns_win_blend then
            self.owns_win_blend = false
            sa3.stage_fx.clear_win(DISPCNT_WIN1_ON)
            sa3.stage_fx.clear_blend()
        end
    end,

    on_update = function(self)
        local cfg = self.config or {}
        local spr = self.sprite
        local wx = math.floor(self.x + 0.5)
        local wy = math.floor(self.y + 0.5)
        local p0 = sa3.players.get(sa3.stage.player_index)
        local p1 = p0 and p0.partner
        local vw = sa3.camera.view_width or 240
        local vh = sa3.camera.view_height or 160
        local off_x = (vw - 240) // 2
        if vw < 240 and off_x < -36 then off_x = -36 end
        local off_y = (vh < 96) and math.max(-32, vh - 96) or 0
        local win_x0 = (vw == 240) and 32 or math.max(4, 32 + off_x)
        local win_x1 = (vw == 240) and 208 or math.min(vw - 4, math.max(win_x0 + 16, 208 + off_x))

        if self.state == 0 then
            -- Omochao_TryPickUp
            local sb = 0
            for i = 0, 1 do
                local p = (i == 0) and p0 or p1
                if p and p.input_source ~= 2 and p.input_source ~= 5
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
                self.notif = sa3.objects.notif_new(self.s2, self.text_id)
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
                            p.move_state = p.move_state | MOVE_FLAG_OBJECT_CONTROLLED
                        end
                    end
                end

                self.state = 1
                self.owns_win_blend = true
                self.timer = 16
                sa3.objects.set_stage_field("stage_state", 4)
                sa3.objects.set_stage_field("pause_owner_mask", 1 << sa3.stage.player_index)
                sa3.objects.set_stage_field("hud_hidden", 1)
                sa3.objects.play_se(cfg.sound_pickup_1 or "se.pickup_omochao_1")
                if self.carrier and self.carrier.drown_timer < 6 then
                    sa3.objects.pause_drowning_bgm()
                end
                if self.hint_text ~= "" and sa3.notifications and sa3.notifications.show then
                    sa3.notifications.show(self.hint_text)
                end
            end
        elseif self.state == 1 then
            sa3.objects.set_stage_field("stage_state", 4)
            sa3.objects.set_stage_field("pause_owner_mask", 1 << sa3.stage.player_index)
            sa3.objects.set_stage_field("hud_hidden", 1)
            if p0 then
                p0.cam_offset_y_q = p0.cam_offset_y_q - 64 -- Q(0.25)
            end
            self.timer = self.timer - 1
            if self.timer == 0 then
                self.state = 2
            end
            self.owns_win_blend = true
            sa3.stage_fx.set_dispcnt_bits(DISPCNT_WIN1_ON, DISPCNT_WIN0_ON)
            local y0 = math.max(0, self.timer * 2 + 24 + off_y)
            local y1 = math.min(vh, math.max(y0, 88 - self.timer * 2 + off_y))
            sa3.stage_fx.set_win(1, win_x0, win_x1, y0, y1, WININ_OMO_BOX, WINOUT_OMO_BOX)
            sa3.stage_fx.set_blend(BLDCNT_WIN1_LIGHTEN, 0, 8 - (self.timer // 2))
        elseif self.state == 2 then
            sa3.objects.set_stage_field("stage_state", 4)
            sa3.objects.set_stage_field("pause_owner_mask", 1 << sa3.stage.player_index)
            sa3.objects.set_stage_field("hud_hidden", 1)
            sa3.stage_fx.set_win(1, win_x0, win_x1, math.max(0, 24 + off_y), math.min(vh, 88 + off_y))
            sa3.stage_fx.set_blend(BLDCNT_WIN1_LIGHTEN, 0, 8)
            if p0 then
                p0.cam_offset_y_q = -4 * 256
            end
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
            local dismissed
            if self.notif then
                dismissed = self.notif:step()
                self.notif:draw()
            else
                dismissed = p0 and ((p0.keys_pressed & A_OR_B) ~= 0)
            end
            if dismissed then
                self.timer = 16
                self.state = 3
            end
            return
        elseif self.state == 3 then
            sa3.objects.set_stage_field("stage_state", 4)
            sa3.objects.set_stage_field("pause_owner_mask", 1 << sa3.stage.player_index)
            sa3.objects.set_stage_field("hud_hidden", 1)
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
                self.owns_win_blend = false
                sa3.stage_fx.clear_win(DISPCNT_WIN1_ON)
                sa3.stage_fx.clear_blend()
                if self.notif then
                    self.notif:destroy()
                    self.notif = nil
                end
                for i = 0, 1 do
                    local p = (i == 0) and p0 or p1
                    if p then
                        p.move_state = p.move_state & (~MOVE_FLAG_OBJECT_CONTROLLED)
                        if (self.picker_bits & (1 << i)) ~= 0 then
                            p:set_state("shared.ground")
                        end
                    end
                end
                if self.carrier and self.carrier.drown_timer < 6 then
                    sa3.objects.resume_drowning_bgm()
                end
                self.state = 0
                self.carrier = nil
                spr.anim = cfg.anim or "omochao0"
                spr.variant = 1
                spr.flip_h = false
                spr.priority = 1
                spr.oam_order = 24
                sa3.objects.set_stage_field("stage_state", 3)
                sa3.objects.set_stage_field("pause_owner_mask", 0)
                sa3.objects.set_stage_field("hud_hidden", 0)
            else
                local dy = (16 - self.timer) * 2
                local y0 = math.max(0, 24 + dy + off_y)
                local y1 = math.min(vh, math.max(y0, 88 - dy + off_y))
                sa3.stage_fx.set_win(1, win_x0, win_x1, y0, y1)
                sa3.stage_fx.set_blend(BLDCNT_WIN1_LIGHTEN, 0, self.timer // 2)
            end
        end

        -- Omochao_UpdateDisplay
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
