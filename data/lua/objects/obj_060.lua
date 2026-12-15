-- Interactable 060 (zone decorative / ambient prop).
return {
    persist = false,
    auto_cull = true,
    cull_margin = 128,

    on_spawn = function(self, props)
        self.frame = 0
        self.anim = (props and props.anim) or nil
        if self.anim then
            self:add_sprite(self.anim)
        end
    end,

    on_update = function(self)
        self.frame = self.frame + 1
    end,
}
