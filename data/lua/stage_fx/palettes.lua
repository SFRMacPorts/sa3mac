-- Vanilla background palette cycling engine (`some_stage_manager.c` -> Lua, Step 4A-2).
--
-- Drives per-frame background palette animations from the extracted vanilla palette
-- animation tables (loaded into RAM from `vanilla/tables/`) or custom Lua sequences.
-- Mods can overwrite/replace `"palettes"` on `sa3.stage_fx` or provide their own
-- `on_palette_init` / `on_palette_update` inside a stage's `stage.lua`.

local fx = sa3.stage_fx

local function init_palettes(slot, state)
    local entries = fx.get_pal_anim_data(slot)
    local now = sa3.stage.timer or 0
    local tracks = {}
    for i = 1, #entries do
        tracks[i] = {
            offset = entries[i].offset,
            frames = entries[i].frames,
            frame_idx = 1,
            last_timer = now,
        }
    end
    state.pal_slot = slot
    state.pal_tracks = tracks
end

local function update_palettes(slot, state)
    local tracks = state.pal_tracks
    if not tracks or state.pal_slot ~= slot then
        init_palettes(slot, state)
        tracks = state.pal_tracks
    end
    local now = sa3.stage.timer or 0
    for i = 1, #tracks do
        local tr = tracks[i]
        local frames = tr.frames
        local nframes = #frames
        if nframes > 0 then
            local cur = frames[tr.frame_idx]
            local elapsed = (now - tr.last_timer) & 0xFFFFFFFF
            if elapsed > (cur.delay + 1) then
                local next_idx = tr.frame_idx + 1
                if next_idx > nframes then
                    next_idx = 1
                end
                fx.copy_bg_palette(tr.offset, frames[next_idx].colors)
                tr.last_timer = now
                tr.frame_idx = next_idx
            end
        end
    end
end

local def = {
    on_palette_init = init_palettes,
    on_palette_update = update_palettes,
}

if fx and fx.add then
    fx.add("palettes", def)
end

return def
