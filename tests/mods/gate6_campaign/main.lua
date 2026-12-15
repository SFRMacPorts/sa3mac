-- Gate 6 Fixture (6'): 3-chapter progressive campaign covering:
--   Ch 1: solo, arena boss, linear hub_mode
--   Ch 2: duo, autorun boss, world_map hub_mode
--   Ch 3: duo, arena boss, playable_stage hub_mode (overworld_hub = "sonic_factory")
-- Plus mid-campaign cutscene, branching normal/true endings, and per-campaign save keys.

-- Mid-campaign cutscene
sa3.cutscenes.add("gate6.mid_scene", {
    skip_allowed = true,
    run = function(cs)
        cs:fade_in(10)
        cs:say("SONIC", "Chapter 1 clear! Onward to Chapter 2.")
        cs:wait(15)
        cs:fade_out(10)
    end,
    on_complete = function()
        if sa3.save_store and sa3.save_store.set then
            sa3.save_store.set("gate6.mid_scene_seen", true)
        end
    end,
})

-- Branching endings
sa3.endings.add("gate6.ending_normal", {
    priority = 10,
    credits_id = "vanilla_credits",
    condition = function()
        return true
    end,
    run = function(cs)
        cs:fade_in(10)
        cs:say("ANNOUNCER", "Normal Ending Reached!")
        cs:wait(10)
        cs:fade_out(10)
    end,
})

sa3.endings.add("gate6.ending_true", {
    priority = 100,
    credits_id = "vanilla_credits",
    condition = function(save)
        if save and save.get then
            return (save.get("gate6.ch3_stars") or 0) >= 7
        end
        return false
    end,
    run = function(cs)
        cs:fade_in(10)
        cs:say("ANNOUNCER", "True Ending Reached!")
        cs:wait(10)
        cs:fade_out(10)
    end,
})

-- 3-chapter progressive campaign
sa3.campaigns.add("gate6.trilogy", {
    name = "Gate 6 Trilogy",
    description = "Three-chapter progressive campaign testing all team sizes, boss styles, hub modes, and endings.",

    chapters = {
        {
            id = "ch1_solo_linear",
            name = "Chapter 1: Solo Run",
            team_size = 1,
            boss_style = "arena",
            hub_mode = "linear",
            collectible_namespace = "gate6.ch1_shards",
            hud_style = "sa3",
            title_card_style = "sa3",
            worlds = { "zone_1" },
            initial_roster = { "sonic" },
            next_chapter = "ch2_duo_worldmap",
        },
        {
            id = "ch2_duo_worldmap",
            name = "Chapter 2: World Map",
            team_size = 2,
            boss_style = "autorun",
            hub_mode = "world_map",
            collectible_namespace = "gate6.ch2_emeralds",
            hud_style = "sa3",
            title_card_style = "sa3",
            worlds = { "zone_2", "zone_3" },
            initial_roster = { "sonic", "tails" },
            next_chapter = "ch3_duo_hub",
        },
        {
            id = "ch3_duo_hub",
            name = "Chapter 3: Finale Hub",
            team_size = 2,
            boss_style = "arena",
            hub_mode = "playable_stage",
            overworld_hub = "sonic_factory",
            collectible_namespace = "gate6.ch3_stars",
            hud_style = "sa3",
            title_card_style = "sa3",
            worlds = { "zone_7", "extra_zone" },
            initial_roster = { "sonic", "tails", "knuckles" },
        },
    },

    on_stage_complete = function(self, ctx)
        local ch = (ctx and ctx.chapter_id) or "ch1_solo_linear"
        local is_boss = ctx and ctx.is_boss

        if ch == "ch1_solo_linear" then
            if is_boss then
                return {
                    type = "cutscene",
                    cutscene_id = "gate6.mid_scene",
                    then_goto = { type = "advance_chapter", chapter_id = "ch2_duo_worldmap" },
                }
            end
            return { type = "next_stage", seamless = true }
        elseif ch == "ch2_duo_worldmap" then
            if is_boss and ctx.world_id == "zone_3" then
                return { type = "advance_chapter", chapter_id = "ch3_duo_hub" }
            end
            return { type = "open_world_map" }
        else
            if is_boss and ctx.world_id == "extra_zone" then
                return { type = "evaluate_ending" }
            end
            return { type = "return_to_hub", hub_id = "sonic_factory", spawn_index = 0 }
        end
    end,
})
