-- Item Box (EntityPlacementIndexed: 1-Up, 5/10/Random Rings, Speed Shoes, Invincibility, Shield, Magnet Shield, MP items).
-- 1:1 GBA parity port of src/game/sa3/itembox.c.

local ICON_VARIANTS = {
    [0]  = 0,
    [1]  = 10,
    [2]  = 11,
    [3]  = 9,
    [4]  = 8,
    [5]  = 7,
    [6]  = 5,
    [7]  = 6,
    [8]  = 17,
    [9]  = 18,
    [10] = 21,
    [11] = 12,
    [12] = 19,
    [13] = 13,
    [14] = 20,
    [15] = 14,
}

local MP_CYCLE_ITEMS = {
    [0] = { 3, 9 },
    [1] = { 13, 14 },
    [2] = { 4, 10 },
    [3] = { 11, 12 },
    [4] = { 1, 8 },
    [5] = { 15, 15 },
}

local NAMED_INDEX = {
    one_up        = 0,
    five_rings    = 1,
    ten_rings     = 2,
    random_rings  = 3,
    speed_shoes   = 4,
    invincibility = 5,
    shield        = 6,
    magnet_shield = 7,
}

local SKIP_TOP_BREAK_ANIMS = {
    [10]   = true,
    [11]   = true,
    [0xE2] = true,
    [0xE3] = true,
    [0xF7] = true,
}

local function q8_low(res)
    return sa3.int.s8(res & 0xFF) * 256
end

local function q8_high(res)
    return sa3.int.s16(res & 0xFF00)
end

-- Exact port of ItemBox_CollidePlayer (expands player's attack box vertically by +-4px).
local function itembox_collide_player(spr, p)
    if p.dead then return false end
    local sl, st, sr, sb = spr:box(0)
    if not sl then return false end
    local pl, pt, pr, pb = p:box(1)
    if not pl then return false end
    pt = pt - 4
    pb = pb + 4
    return (sl <= pr and sr >= pl and st <= pb and sb >= pt)
end

-- Exact GBA homing / glide / Cheese target scan (Player_OfferTarget: Player_TrackHomingTargetAhead + Player_TrackHomingTargetAround + Player_TrackCheeseTarget).
local function register_homing_target(wx, wy)
    sa3.objects.register_homing_target(wx, wy)
end

local function update_mp_icon(self, force_sp)
    local mode = sa3.stage and sa3.stage.game_mode or 0
    if mode ~= 6 then -- not GAME_MODE_MP_MULTI_PACK
        if not force_sp then return end
        if self.item_kind == 0 then
            local p_lead = sa3.players.get(sa3.stage.player_index)
            local anim_name, var = sa3.objects.itembox_icon(p_lead and p_lead.character or 0)
            self.s2.anim = anim_name
            self.s2.variant = var
            self.s2.frame_flags = self.s2.frame_flags | 0x40000
            self.s2.pal_id = sa3.stage.player_index
        else
            self.s2.anim = (self.config and self.config.icon_anim) or "item_box_type"
            self.s2.variant = ICON_VARIANTS[self.item_kind] or 10
        end
        self.s2:update()
        return
    end

    local BossExtra_ConsumeValue = (sa3.stage and sa3.stage.timer or 0) >> 5
    local q = BossExtra_ConsumeValue // 6
    local slot = BossExtra_ConsumeValue - q * 6
    local alt = 0
    if slot == 0 then
        local m = q & 0xF
        if m == 2 or m == 7 or m == 12 then alt = 1 end
    elseif slot == 1 then
        local m = q & 7
        if m ~= 1 and m ~= 4 and m ~= 6 then alt = 1 end
    elseif slot == 2 then
        local m = q & 0xF
        if m == 4 or m == 9 or m == 14 then alt = 1 end
    elseif slot == 3 then
        local m = q & 7
        if m ~= 2 and m ~= 4 and m ~= 7 then alt = 1 end
    elseif slot == 4 then
        local m = q & 0xF
        if m == 3 or m == 8 or m == 13 then alt = 1 end
    end

    self.item_kind = MP_CYCLE_ITEMS[slot][alt + 1]
    self.s.variant = alt
    self.s:update()
    self.s2.anim = (self.config and self.config.icon_anim) or "item_box_type"
    self.s2.variant = ICON_VARIANTS[self.item_kind] or 10
    self.s2:update()
end

local function check_player_break(self, wx, wy)
    local spr = self.s
    local p0 = sa3.players.get(sa3.stage.player_index)
    local p1 = p0 and p0.partner

    for i = 0, 1 do
        local p = (i == 0) and p0 or p1
        if p and p.interactive then
            local some_idx = p.input_source
            local can_glide = (p.char_id == "knuckles") -- Knuckles ability bit check
            local cdef = sa3.characters and sa3.characters.get and sa3.characters.get(p.char_id)
            if cdef and cdef.abilities and cdef.abilities.can_glide ~= nil then
                can_glide = cdef.abilities.can_glide
            end
            local partner_thrown = (some_idx ~= 1) and p.partner_thrown
            local partner = p.partner

            local skip_solid = false
            local can_break = not (some_idx ~= 1 and not can_glide and not partner_thrown)
            if can_break then
                if some_idx == 2 and can_glide
                    and (p:anim_is("glide") or p:anim_is("glide_turn") or p:anim_is("glide_land"))
                    and partner and (partner:anim_is("gliding_atop") or partner:anim_is("gliding_atop_turn"))
                then
                    if itembox_collide_player(spr, p) then
                        self.recipient = partner
                        self.break_kind = 1
                        return true
                    end
                elseif some_idx == 1 or partner_thrown then
                    if itembox_collide_player(spr, p) then
                        local coll = spr:collide_solid(p, 0, wx, wy)
                        if (coll & 0x10000) ~= 0 and SKIP_TOP_BREAK_ANIMS[p.anim_state] then
                            skip_solid = true
                        else
                            if (p.move_state & 6) ~= 6 then
                                self.break_kind = 1
                                p.move_state = p.move_state | 0x4000
                                local a0 = p.anim_state
                                if a0 == 0xAA or a0 == 0xBB or a0 == 0x100 then
                                    p.move_state = p.move_state | 4
                                    p:set_state("itembox_bounce_spin_jump")
                                end
                                self.recipient = partner_thrown and partner or p
                                return true
                            elseif sa3.collision.is_player_active(p) then
                                local coll2 = spr:collide_solid(p, 0, wx, wy)
                                if (coll2 & 0x30000) ~= 0 then
                                    self.break_kind = 1
                                    p.move_state = p.move_state | 0x4000 | 4
                                    p:set_state("itembox_bounce_spin_jump")
                                    self.recipient = partner_thrown and partner or p
                                    return true
                                else
                                    if some_idx == 1 and p:anim_index_is("knucklehead") then
                                        self.break_kind = 1
                                        p.move_state = p.move_state | 0x4000 | 4
                                        p:set_state("itembox_bounce_spin_jump")
                                        self.recipient = p
                                        return true
                                    end
                                    self.break_kind = 1
                                    self.recipient = p
                                    return true
                                end
                            end
                        end
                    end
                end
            end

            if (not skip_solid) and sa3.collision.is_player_active(p) then
                local coll = spr:collide_solid(p, 0, wx, wy)
                if (coll & 0x10000) ~= 0 then
                    if not p.gravity_flipped then
                        p.y_q = p.y_q + q8_low(coll)
                    else
                        p.y_q = p.y_q - q8_low(coll)
                    end
                    p.speed_y_q = 0
                elseif (coll & 0x20000) ~= 0 then
                    if p.gravity_flipped then
                        p.y_q = p.y_q + q8_low(coll)
                    else
                        p.y_q = p.y_q - q8_low(coll)
                    end
                    p.speed_y_q = 0
                end
                if (coll & 0xC0000) ~= 0 then
                    p.x_q = p.x_q + q8_high(coll)
                    p.speed_x_q = 0
                    p.ground_speed_q = 0
                    if (coll & 0x40000) ~= 0 and (p.keys & 0x20) ~= 0 then
                        p.x_q = p.x_q - 256
                        p.move_state = p.move_state | 0x40
                    elseif (coll & 0x80000) ~= 0 and (p.keys & 0x10) ~= 0 then
                        p.x_q = p.x_q + 256
                        p.move_state = p.move_state | 0x40
                    end
                end
            end
        end
    end

    local comp = sa3.stage and sa3.stage.companion
    if comp and comp.valid and spr:collide_cheese(false, wx, wy) then
        self.break_kind = 2
        self.recipient = comp.owner
        return true
    end

    return false
end

local function begin_break(self, wx, wy)
    local cfg = self.config or {}
    local spr = self.s
    local p0 = sa3.players.get(sa3.stage.player_index)
    local p1 = p0 and p0.partner

    -- Spawn cloud puff visual
    self.cloud = self:add_sprite({
        anim = cfg.cloud_anim or "item_box_cloud_effect",
        variant = 0,
        priority = 1,
        oam_order = 12,
        auto_update = false,
        update_on_spawn = true,
    })

    -- Zero out box hitbox and detach standing players (matches CpuFill16 + Player_CollideSolidSprite)
    spr:set_hitbox(0, 0, 0, 0, 0)
    for i = 0, 1 do
        local p = (i == 0) and p0 or p1
        if p then
            spr:collide_solid(p, 0, wx, wy)
        end
    end

    local bp = self.recipient
    if bp then
        if self.break_kind ~= 1 or (bp.move_state & 4) ~= 0 then
            if self.break_kind ~= 2 and not bp.no_itembox_bounce then
                bp.speed_y_q = -3 * 256
                bp.anim_prev = -1
            end
        else
            bp:set_boost(false)
        end
        sa3.objects.player_play_song(bp, cfg.sound or "se.itembox")
        local mode = sa3.stage and sa3.stage.game_mode or 0
        if mode >= 5 and self.from_map_entity and (bp.input_source == 1 or bp.input_source == 2) then
            sa3.objects.mp_notify_itembox_break(self)
        end
    end

    self.timer = 0
    self.phase = 1 -- rising icon
end

return {
    anim = "item_box",
    icon_anim = "item_box_type",
    cloud_anim = "item_box_cloud_effect",
    sound = "se.itembox",
    auto_cull = false,
    priority = 0x2000,

    on_spawn = function(self, props)
        local cfg = self.config or {}
        local mode = sa3.stage and sa3.stage.game_mode or 0
        local me_idx = (props and props.index) or (props and props.item and NAMED_INDEX[props.item]) or 1
        self.from_map_entity = (props and props.from_map_entity) and true or false

        if mode == 3 or mode == 4 then -- TIME_ATTACK / BOSS_TIME_ATTACK
            if me_idx == 0 then
                self:despawn(false)
                return
            elseif me_idx == 3 then
                me_idx = 2
            end
        elseif mode == 6 then -- MP_MULTI_PACK
            me_idx = 17
        end

        self.item_kind = me_idx
        self.icon_y_q = 0
        self.timer = 0
        self.phase = 0 -- 0=intact, 1=rising, 2=holding
        self.break_kind = 0
        self.recipient = nil
        self.cloud = nil

        self.s = self:add_sprite({
            anim = cfg.anim or "item_box",
            variant = 0,
            priority = 1,
            oam_order = 24,
            speed = 1.0,
            auto_update = false,
            update_on_spawn = true,
        })
        self.s2 = self:add_sprite({
            anim = cfg.icon_anim or "item_box_type",
            variant = ICON_VARIANTS[me_idx] or 0,
            priority = 1,
            oam_order = 24,
            speed = 1.0,
            auto_update = false,
            update_on_spawn = false,
        })
        update_mp_icon(self, true)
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
            local mode = sa3.stage and sa3.stage.game_mode or 0
            local me_state = self.from_map_entity and self:get_map_entity_state() or nil
            if mode >= 5 and me_state == -3 then
                self.recipient = nil
                self.break_kind = 0
                begin_break(self, wx, wy)
            elseif check_player_break(self, wx, wy) then
                begin_break(self, wx, wy)
            else
                update_mp_icon(self, false)
            end

            if not sa3.collision.is_world_pt_active(wx, wy) then
                local p0 = sa3.players.get(sa3.stage.player_index)
                local p1 = p0 and p0.partner
                if p0 then self.s:detach_player(p0) end
                if p1 then self.s:detach_player(p1) end
                self:despawn(true)
                return
            end

            register_homing_target(wx, wy)
            self.s:display(wx, wy)
            self.s2:display(wx, wy + sa3.int.i(self.icon_y_q))
        elseif self.phase == 1 then
            local t = self.timer
            self.timer = t + 1
            if t >= 60 then
                if self.recipient and self.item_kind >= 0 and self.item_kind <= 15 then
                    if sa3.objects.fire_item_box_event(self.recipient, self.item_kind) then
                        self.recipient:give_item(self.item_kind)
                    end
                end
                self.timer = 0
                self.phase = 2
            else
                self.icon_y_q = self.icon_y_q - 256
            end
            self.s2:display(wx, wy + sa3.int.i(self.icon_y_q))
        else
            local t = self.timer
            self.timer = t + 1
            if t >= 30 then
                self:despawn(false)
                return
            end
            self.s2:display(wx, wy + sa3.int.i(self.icon_y_q))
        end
    end,
}
