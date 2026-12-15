-- Step 3E CHARSEL fixture: disable all 5 vanilla characters, offer only 2 custom characters.

local function copy_table(t)
    if type(t) ~= "table" then return t end
    local out = {}
    for k, v in pairs(t) do
        out[k] = copy_table(v)
    end
    return out
end

local base = copy_table(sa3.characters.get("sonic"))

local alpha = copy_table(base)
alpha.number = nil
alpha.name = "ALPHA"
alpha.unlocked = true
alpha.select_order = 0
alpha.interactions.anyone = alpha.interactions.anyone or {}
alpha.interactions.anyone.as_leader = {
    team_type = "speed",
    team_name = "ALPHA LEAD",
    team_description = "Alpha leads Beta.",
}
sa3.characters.add("charsel.alpha", alpha)

local beta = copy_table(base)
beta.number = nil
beta.name = "BETA"
beta.unlocked = true
beta.select_order = 1
beta.interactions.anyone = beta.interactions.anyone or {}
beta.interactions.anyone.as_leader = {
    team_type = "power",
    team_name = "BETA LEAD",
    team_description = "Beta leads Alpha.",
}
sa3.characters.add("charsel.beta", beta)

for _, id in ipairs({ "sonic", "cream", "tails", "knuckles", "amy" }) do
    sa3.characters.disable(id)
end
