# LumberJack demo: quarantined content

**Status: REFERENCE ONLY. Nothing here is implemented, planned, or scheduled.**
Do not build any of it without explicit approval. No demo source code is copied into this repo.

Why this file exists: the LumberJack demo (Raylib, Muck-style survival) contains content that is
not from the "Age of Endless Kingdoms" lore and could pull the game away from its goal
(hidden lore discovered through exploration, free-roam sandbox RPG). It is parked here so it
cannot leak into the voxel game by accident.

## Gating rule
An item below may be promoted only if (1) you approve it, (2) it fits the lore docs
(`world_lore.md`, mob/enchant compendiums), and (3) it does not change the phase order or
add work before the vertical slice. Otherwise it stays here.

## Quarantined items

| Demo content | What it is | Why isolated |
|---|---|---|
| 38-entry `ItemID`/`ITEM_TABLE` | Logs (Oak/Pine/Mahogany/Cactus), sticks, bark, sap, leaves, needles, fibers, seeds, stone/flint/iron fragment/sand/clay/shell, driftwood/fish/coral, mushroom caps/spores, frozen crystal/volcanic stone/rare mineral, COIN | Lumber/foraging loot, not in the mob/loot compendium. Compendium loot is the source of truth. Generic overlaps (Stone, Sand, Flint, Raw Fish) are just ordinary blocks/items and need no demo table. |
| Wood types | OAK, PINE, MAHOGANY, CACTUS_WOOD tied to biomes | Lumberjack theme; the voxel game has no wood-type system designed. |
| `BiomeID` table (29 rows) and 4-value `BiomeType` | Names, colours, fog, tree density, per-biome wood | Content (names/colours) is not lore. Only the *technique* (noise -> climate -> biome) is adopted; see LUMBERJACK_ADOPTED.md. World geography should come from lore. |
| Tree/ground/leaf/starter loot tables | Per-biome drop tables | Replaced by the mob & loot compendium. |
| Mob placeholders | Generic hostile/neutral/passive entities | Compendium defines mobs (e.g. Goblin, Skeleton, Slime, Dire Wolf). Use those, not demo stand-ins. |
| `WaveDirector` | Muck-style night waves, boss night every 6th day, count = 3 + day (cap 14) | Not in lore/design docs; conflicts with exploration-first discovery. Optional mechanic needing design sign-off. |
| Coins | Currency item (COIN) | Compendium currency is "Gold". Two currencies would contradict. |
| Permadeath / Hardcore / Story game modes | `GameMode { SURVIVAL, HARDCORE, STORY }` | Gameplay-mode decisions are yours; none exist in the design docs. |
| Title "The Noble Woods" | Window/menu title | Conflicts with "The Age of Endless Kingdoms". |
| Menus, HUD, weather, day/night visuals | Raylib UI code | Raylib-specific; reimplement for Vulkan when those phases arrive. Day/night may be adopted later as sky/fog only, with approval. |

## Lore overlap check (read from project docs)
`world_lore.md` and `mob_loot_master_list.md` were read. Overlaps worth noting:
- Compendium already has Goblin, Skeleton, Slime and Dire/Alpha Wolf with full loot tables, so the vertical-slice four need nothing from the demo.
- Compendium currency is Gold (e.g. Goblin 2-6 Gold). The demo's COIN is redundant.
- Lore has no mention of waves, permadeath or lumber economy.
