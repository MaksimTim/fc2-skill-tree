# Skill Tree for Far Cry 2

**[⬇ Download the mod from the Releases page](https://github.com/MaksimTim/fc2-skill-tree/releases)**

An [FCSE](https://www.nexusmods.com/farcry2/mods/368) plugin that adds experience, levels and a skill tree on its own screen:
23 skills with 47 ranks in four branches.

![The skill screen in the Notebook look](design/preview_notebook_english.png)

## Requirements

FCSE 1.5.0 or later (which needs Far Cry 2 patch 1.03).

The mod was tested on the GOG version. It is built to support the Steam and Ubisoft Connect version too, but has not been tested there.

## Installing

1. Install FCSE.
2. Download `SkillTree-<version>.zip` from the [Releases page](https://github.com/MaksimTim/fc2-skill-tree/releases).
3. In JackAll, open the Mods tab, click **Import mod**, choose the zip and click **Deploy mods**.
4. Start the game with **FCSE.exe**.

To install by hand instead, unpack the zip into `Far Cry 2\bin`. Use only one of the two ways, or the mod may load twice.

## The skill screen

Press K to open it (change the key in the Mod Configuration Menu: "Skill screen key"). The game pauses while it is open.
Click a skill or use the arrow keys to choose it, press Enter or the button to learn it, and Esc to close the screen. Every level after the first
gives one point, and every rank costs one. Second ranks open at level 5, third ranks at level 10. What you have learned is stored in the savegame.
Points cannot be taken back yet.

### Look

The "Skill screen look" setting: Notebook (the pause menu notebook, the default) or Classic (the older dark panel). It also changes
the look of the pop-up messages. The mod does not contain the notebook textures: at startup it reads them from the player's own
`Data_Win32\patch.dat` and `common.dat` (`src/gamefiles.cpp`, listed in `src/art.cpp`). If that fails, the mod uses Classic and says so in `fcse.log`.

Behind the notebook is the pause menu's own background: slow smoke, darkening and an old film frame, without blur (`PauseBackdrop` in `src/overlay.cpp`,
with numbers taken from the game's `common.mgb`). This is why the notebook is 7% smaller than would fit in the window. Classic keeps its blurred background.

### Sounds

The screen uses the game's own menu sounds (`src/sound.h`): a notebook page when it opens and closes, a click when you choose a skill, and a confirmation
when you learn one. The "Skill screen sounds" setting turns them off.

## Language

The "Language" setting in the Mod Configuration Menu: Auto (follows the game's language in `bin\FC2Init.ini`: Russian for Russian, English for all others), English or Russian.
All texts are in `src/words.cpp`. The top of `src/words.h` explains how to add a language.

## Experience

| Action | Experience | Where it comes from |
|---|---|---|
| Kill (also by running over) / headshot or machete kill | 10 / 15 | `CFCXCountersComponentAI::DamageHealth` |
| Vehicle with enemies in it | 40 + the kills | the vehicle's health fell to 0 after the player's hits, and a soldier died in it |
| Diamond case | 50 | `PushDiamondPicked`; diamonds paid for missions do not count |
| Guard post scouted | 75 | `PushPGPUnlocked`; only if the game's "N/57" counter went up. Scouting means marking the supplies with the monocular or using them; killing the guards gives nothing |
| Safe house opened | 60 | `UnlockSafeHouse`, while the safe house is locked |
| Story / faction / buddy mission | 400 / 300 / 200 | `MissionCompleted`, mission type by its id |
| Assassination, convoy, Underground mission | 150 | same |
| Subverted plan / other | 100 / 50 | same |
| Buddy's favor (from the bar) | 100 | `SetSidequestMissionState`, the success branch |

Going from level n to the next takes 400 + 60·n experience. The top level is 40 (39 points for 47 ranks; 62,400 experience in all).
The numbers are in `src/progress.h` and `.cpp`.

Only mercenaries of the two factions and assassination targets give experience for kills. Buddies, the Underground, civilians and dealers do not.

Each gain is shown in a line at the right edge of the screen, which fades after 4 seconds; repeats in a row are added up.
The "Pop-up messages" setting turns off all of the mod's messages (experience, new level, Luck, Second Wind).
Experience and points are still earned, and the skill screen still opens.

## Skills

A skill opens after the first rank of the one before it. The skills do not repeat the upgrades that the game sells for diamonds.

| Skill | What it does | Comes after |
|---|---|---|
| **Survival** | | |
| Toughness | all damage −8 / −16% | |
| Quick Recovery | a partly lost health bar starts refilling after 3 s instead of 5 | Toughness |
| Field Surgeon | pulling out a bullet leaves 3 / 4 health bars instead of 2 | Quick Recovery |
| Second Wind | a deadly hit leaves one health bar, once in 10 minutes; needs level 10 | Field Surgeon |
| Fire Resistance | fire damage −20 / −40 / −60% | Toughness |
| Blast Resistance | explosion damage −15 / −30% | Fire Resistance |
| Immunity | malaria attacks are 25 / 50% rarer | Blast Resistance |
| **Movement** | | |
| Endurance | stamina use −15 / −30 / −45% | |
| Quick Rest | stamina comes back 25 / 50% faster | Endurance |
| Moving Target | damage while sprinting or sliding −20 / −35% | Quick Rest |
| High Jump | jumps are 20 / 40% higher | Endurance |
| Soft Landing | fall damage −30 / −60% | High Jump |
| Swimmer | swimming is 15 / 30% faster (not up and down) | Soft Landing |
| **Combat** | | |
| Adrenaline | a kill gives back 15 / 30 / 45% of stamina | |
| Cold Blood | a headshot kill refills half / all of the current partly lost health bar | Adrenaline |
| Gunsmith | weapon wear per shot −20 / −40% (adds to the repair manuals from the shop) | Cold Blood |
| Fury | damage −20 / −40% for 2 seconds after a machete kill, except from falls | Adrenaline |
| Butcher | a machete kill gives back 1 / 2 health bars | Fury |
| **Scouting** | | |
| Pathfinder | experience for guard posts, safe houses and diamond cases +25 / +50% | |
| Stealth | outside a fight, visibility −10 / −20 / −30%; no effect closer than 3 m, full effect from 15 m. Steps are heard from 5 / 3 / 1 m instead of 7 | Pathfinder |
| Shadow | while crouched: speed +20 / +40% (2.5 → 3 / 3.5 m/s), visibility another −15 / −30%, steps half as loud / silent; a calm enemy who looks straight at you takes 1 / 2 s longer to recognise you | Stealth |
| Silent Kill | a stealth kill with any weapon does not rouse the whole squad: the squad's order only alerts the others until they notice the player themselves, hear a shot or get hurt. The machete kills an enemy who is not fighting yet with one blow and leaves nobody wounded; needs level 10 | Shadow |
| Luck | a diamond case has a 30 / 60% chance to hold 1–2 more diamonds; reloading a save does not change the result | Pathfinder |

The maximum health is left alone on purpose: the syringe heals to the maximum rather than by a fixed amount (`ProcessHeal`, checked in the code of the GOG version),
and the health bar is always split into 5 parts.

The game's values are changed only while its own function runs, so a save behaves as usual without the plugin.

### New skills and old saves

Skills are stored in the save by name (`SkillTree.Vitality`), not by their place in the tree. A new skill can therefore go anywhere:
what was learned stays and works. If the new skill lands before a learned one, further ranks of the learned one open after the first rank of the new one.
The keys must not be renamed. Ranks of a removed skill come back as points.

## Building

`build.cmd` builds `build\skilltree.dll` and runs the tests. It needs Visual Studio Build Tools (C++, CMake).
The `skilltree_preview` test draws the screen on a real Direct3D 9 device and saves `build\preview_*.png`.
It checks the notebook look if the game is installed: the CMake variable `FARCRY2_DATA` sets the path.

## Testing in the game

Copy `build\skilltree.dll` over the installed one in `bin\plugins\skilltree\`, start `FCSE.exe`, then watch the
`[skilltree]` lines in `bin\fcse.log`:

1. kills: ordinary, headshot, explosion, fire, machete; finishing off a wounded enemy;
2. a vehicle with enemies: shoot it up and blow it up;
3. a diamond case, a guard post, a safe house, any mission;
4. save, quit and load: the experience in the `player entity` line must match;
5. load an older save: the experience must go back to what it was;
6. travel to the second map: is the experience kept;
7. the screen: open it while moving with W held, close it with Esc (the pause menu must not open and W must not stick),
   minimise the game with the screen open and come back;
8. open the screen while wounded, with a partly lost bar: health must be the same after closing;
9. learn a skill, save and load: the `player entity` line must show the same ranks.

The log also shows the side of the person killed (`army`: 0 and 1 are the factions, 2 buddies and the Underground, 3 civilians).

## Credits

Contains code from Far Cry 2 Modding by Bálint Juhász — https://github.com/jbebe/farcry-sdk

`third_party/fcse` comes from that project (its license is in the same folder). The engine's addresses and offsets are taken from its documentation.

Heading font: Rubik Distressed by The Rubik Filtered Project Authors, SIL Open Font License, in `third_party/rubik-distressed`
(only Latin and Cyrillic are kept).
