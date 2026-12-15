-- Vanilla Sonic Advance 3 True Ending (`endings/vanilla_true.lua`, id "vanilla_true").
-- Triggered after defeating Ultimate Gemerl in Nonaggression (level 72) or when the active
-- campaign's True Ending predicate (`sa3.campaigns.check_true_ending_unlock`) is satisfied.
-- Priority is 5 (above vanilla_normal=1, below mod ending priorities 10/100).

return {
    priority = 5,
    screen = "ending_sequence",
    screen_mode = 0,
    cutscene = "ending_true",
    credits = "vanilla_credits",
    next_screen = "title",

    condition = function(save, ctx)
        if ctx and ctx.campaign_id and ctx.campaign_id ~= "" and ctx.campaign_id ~= "vanilla_sa3" then
            return false
        end
        if ctx and (ctx.ending_kind == "true" or ctx.level_id == 72) then
            return true
        end
        if sa3 and sa3.campaigns and sa3.campaigns.check_true_ending_unlock then
            return sa3.campaigns.check_true_ending_unlock() == true
        end
        if sa3 and sa3.emeralds and sa3.emeralds.all then
            return sa3.emeralds.all() == true
        end
        return false
    end,
}
