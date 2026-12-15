-- Check CHARLOOKS, case e: this folder disables every playable character and adds none, which is
-- a load error with the documented message (the check reads it in the mod console).
for _, id in ipairs({ "sonic", "cream", "tails", "knuckles", "amy" }) do
    sa3.characters.disable(id)
end
