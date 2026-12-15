-- Step 3E CHARSEL fixture: 7-character wheel (5 vanilla + 2 custom), custom select art, locked char, voices.

local function copy_table(t)
    if type(t) ~= "table" then return t end
    local out = {}
    for k, v in pairs(t) do
        out[k] = copy_table(v)
    end
    return out
end

-- 1. Replace Sonic's select_portrait art without rebuilding.
local sonic = copy_table(sa3.characters.get("sonic"))
if sonic and sonic.ui then
    sonic.ui.select_portrait = "sonic.stage_clear_gold"
    sa3.characters.overwrite("sonic", { ui = sonic.ui })
end

-- 2. Add unlocked custom character #6: charsel.blaze
local blaze = copy_table(sa3.characters.get("sonic"))
blaze.number = nil
blaze.name = "BLAZE"
blaze.unlocked = true
blaze.select_order = 5
blaze.sounds["voice.select"] = "voice.amy.woohoo"
blaze.sounds["voice.announcer_1"] = "voice.announcer.amy_low"
blaze.sounds["voice.announcer_2"] = "voice.announcer.amy_high"
blaze.interactions.anyone = blaze.interactions.anyone or {}
blaze.interactions.anyone.as_leader = {
    team_type = "speed",
    team_name = "SOL GUARD",
    team_description = "Blaze leads with fiery speed.",
}
blaze.interactions.sonic = {
    as_leader = {
        team_type = "speed",
        team_name = "RUSH DUO",
        team_description = "Blaze and Sonic tear through the stage.",
    },
}
sa3.characters.add("charsel.blaze", blaze)

-- 3. Add locked custom character #7: charsel.shadow (tests locked rejection on wheel)
local shadow = copy_table(sa3.characters.get("sonic"))
shadow.number = nil
shadow.name = "SHADOW"
shadow.unlocked = false
shadow.select_order = 6
shadow.sounds["voice.select"] = "voice.knuckles.lets_go"
shadow.sounds["voice.announcer_1"] = "voice.announcer.knuckles_low"
shadow.sounds["voice.announcer_2"] = "voice.announcer.knuckles_high"
shadow.interactions.anyone = shadow.interactions.anyone or {}
shadow.interactions.anyone.as_leader = {
    team_type = "power",
    team_name = "TEAM DARK",
    team_description = "Shadow leads with Chaos power.",
}
sa3.characters.add("charsel.shadow", shadow)
