-- Test fixture for unlimited BG picture dimensions, wrap modes, native viewport scaling,
-- and sa3.stage.set_bg_layer_opts / get_bg_layer_opts.

local state = {
    verified_layer_lua = false,
    verified_runtime_opts = false,
    verified_reset = false,
}

local function assert_eq(a, b, label)
    if a ~= b then
        error("wide_bg_test: " .. label .. " expected " .. tostring(b) .. ", got " .. tostring(a))
    end
end

sa3.on("stage_load", function(level_id)
    -- Zone 1 Act 1 binds zone_1_act_1_bg0 to hardware BG slot 3
    if level_id ~= sa3.stage.level_id(0, 0) then
        return
    end

    -- 1. Verify layer.lua defaults/overrides were parsed into BgPicture
    local opts = sa3.stage.get_bg_layer_opts(3)
    assert_eq(opts.scale_mode, "native", "layer.lua scale_mode")
    assert_eq(opts.wrap_x, true, "layer.lua wrap_x")
    assert_eq(opts.wrap_y, false, "layer.lua wrap_y")
    assert_eq(opts.wrap_width, 0, "layer.lua wrap_width")
    assert_eq(opts.wrap_height, 0, "layer.lua wrap_height")
    assert_eq(opts.scroll_scale_x, 0.5, "layer.lua scroll_scale_x")
    assert_eq(opts.scroll_scale_y, 1.0, "layer.lua scroll_scale_y")
    assert_eq(opts.scroll_x, nil, "initial scroll_x")
    assert_eq(opts.scroll_y, nil, "initial scroll_y")
    state.verified_layer_lua = true

    -- 2. Verify runtime override + partial update + unmasked >512 scroll_x / negative scroll_y
    sa3.stage.set_bg_layer_opts(3, {
        scroll_x = 600,
        scroll_y = -12,
        wrap_width = 640,
        wrap_height = 300,
    })
    local rt = sa3.stage.get_bg_layer_opts(3)
    assert_eq(rt.scale_mode, "native", "runtime preserves layer.lua scale_mode")
    assert_eq(rt.wrap_x, true, "runtime preserves layer.lua wrap_x")
    assert_eq(rt.wrap_y, false, "runtime preserves layer.lua wrap_y")
    assert_eq(rt.wrap_width, 640, "runtime wrap_width")
    assert_eq(rt.wrap_height, 300, "runtime wrap_height")
    assert_eq(rt.scroll_x, 600, "runtime unmasked scroll_x > 512")
    assert_eq(rt.scroll_y, -12, "runtime negative scroll_y")
    state.verified_runtime_opts = true

    -- 3. Verify nil clears runtime overrides back to layer.lua values
    sa3.stage.set_bg_layer_opts(3, nil)
    local cleared = sa3.stage.get_bg_layer_opts(3)
    assert_eq(cleared.wrap_width, 0, "cleared wrap_width")
    assert_eq(cleared.scroll_x, nil, "cleared scroll_x")
    state.verified_reset = true

    -- Keep unmasked scroll_x > 512 active for visual/render verification
    sa3.stage.set_bg_layer_opts(3, {
        scale_mode = "native",
        wrap_x = true,
        wrap_y = false,
        scroll_x = 580,
        scroll_y = 0,
    })
end)

sa3.on("frame_update", function()
    if not sa3.stage.in_stage then
        return
    end
    if sa3.stage.level == sa3.stage.level_id(0, 0) and state.verified_runtime_opts then
        local scroll = math.floor(sa3.camera.x * 0.5)
        sa3.stage.set_bg_layer_opts(3, { scroll_x = 580 + scroll })
    end
end)
