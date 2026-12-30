# Features

Everything Silinium does, by area. Installing and writing a mod are described in the [README](README.md), building in [docs/building.md](docs/building.md).

> [!NOTE]
> This list matches the branch or tag you are viewing; `main` can be ahead of the latest release. The notes of each [release](https://github.com/itacentury/silinium/releases) link to the list of that version.

- [Mod loader](#mod-loader)
- [No voice chat](#no-voice-chat)
- [No video recording module](#no-video-recording-module)
- [German region lock](#german-region-lock)
- [GSC functions](#gsc-functions)
- [Host menu](#host-menu)
- [Host menu in zombies](#host-menu-in-zombies)
- [Always on in multiplayer](#always-on-in-multiplayer)
- [Anti-Freeze](#anti-freeze)

## Mod loader
Multiplayer and zombies.

- Replaces the game scripts (GSC/CSC) with the files of the enabled mod in `/dev_hdd0/tmp/Silinium/{mp,zm}/<mod>`. Setup and rules are in the README's [Mods](README.md#mods).
- Patches the script checksums, so a host with a mod can still play with others ([how it works](docs/script-loading.md#what-silinium-does-differently)).
- Removes the dvar protections (read only, write protected, cheat) and the out-of-memory error in `Hunk_AllocateTempMemoryHigh`, which is used for the replaced files.

Silinium shows a "Silinium loaded" notification through [webMAN MOD](https://github.com/aldostools/webMAN-MOD) once it is ready. While the network isn't up yet it retries for up to 15 seconds; without webMAN only a warning is logged.

## No voice chat
Multiplayer and zombies, always on.

- In-game voice chat is removed on your own console: you hear no one and no one hears you, in the lobby and in matches. Others still hear each other. The game does not show its "chat is restricted" message for it. PS3 system party chat is not affected.
- The game no longer loads its voice library at boot. Its memory stays free for Silinium, whose size otherwise made that load fail and the game crash in its voice code.
- Only takes effect if Silinium loads before the game sets up voice at boot; otherwise the log says that voice chat stays loaded.

## No video recording module
Multiplayer only, always on.

- The game no longer loads its video recording library at boot (the `recordvid` console command), which takes as much memory as the voice library. Recording does not seem to be reachable in the game anyway.
- Like the voice library, only takes effect if Silinium loads before the game loads it; otherwise the log says that video recording stays loaded.

## German region lock
Zombies only.

- The game gives the German version (BLES01033) its own protocol version in zombies, so it only finds other German consoles. In multiplayer the versions are not separated.
- **German Region Lock** in the PATCHES tab of the [host menu](#host-menu-in-zombies) switches this lock. After every start it is as in the game without Silinium: on in the German version, off in all others. The setting is not saved.
- Turn it off in the German version to find, join and host games with all other versions, which don't need Silinium for that. Confirmed on a console: other versions can join the German version and play with it. While it is off, you no longer find German consoles that have the lock on, which includes all without Silinium.
- Turn it on in another version to play with those German consoles; you then no longer find anyone else.
- The option is only shown in the main menu, not in a lobby or a match: the game checks the version again when players join and when the match starts, so switching in an open lobby would lock its players out.

## GSC functions
Functions the scripts of a mod can call. How to add your own is described by iMCSx in [Calling C functions](docs/script-loading.md#calling-c-functions).

| Function | Modes | Effect |
|---|---|---|
| `setmemory(address, data)` | MP, ZM | Writes the hex string `data` to the hex `address`. |
| `callkeyboard(title, clientNum)` | MP | Opens the game keyboard on the host console and returns 1, or 0 while another request is still running. The entered text is sent to the player with that client number: `self waittill("keyboard_input", text);`. Characters outside ASCII become `?`, at most 64 characters. A cancelled keyboard, or one that could not open, sends an empty string. |

```
if (callkeyboard("Say something", self getEntityNumber()))
{
    self waittill("keyboard_input", text);
    self iPrintln(text);
}
```

## Host menu
The loader also contains a host menu, a port of "The Shake Package" mod menu from a reconstruction of `TheShakeBO1.sprx` ([src/host_menu/](src/host_menu/)). This section describes it in multiplayer; zombies has [fewer options](#host-menu-in-zombies).

Open it with **L1 + D-pad left + Triangle** (all three, no other button). Opened while alive in a match, the game may still switch to the attachment under the barrel. The options are grouped in the tabs MAIN, PATCHES, ACCOUNT, SETTINGS and PLAYERS; **L1 / R1** switch to the previous / next tab, and the menu opens on the tab that was open last. Up/Down scroll, Left/Right change values, ✕ selects and ○ goes back, or closes the menu on a tab. While the menu is open, the game only gets the sticks, Select and, in a match, the sprint button of your button layout (L3, or R3 in Lefty), so you can still walk, look around and sprint. The panel shows the mod (in the lobby the `.mod` file that is in the folder when the menu is opened or the mod is changed with Change Mod, in game the mod loaded for the match; `None` if no mod was found, e.g. no `.mod` file or the scripts folder couldn't be opened) below the title, and the controls and the position in the list in its footer. Lists longer than 9 rows (13 in PLAYERS) scroll, keeping the cursor on the middle row; the menus that open over a list show the position in their footer too. If you are not the host, the mod reads `Local mod`, because it shows your console's mod, not the server's. In split screen the menu and the bar appear once, over the whole screen, and both controllers can use the menu; the options apply to both players.

Screenshots of the MAIN, PATCHES, ACCOUNT and PLAYERS tabs are at the top of the [README](README.md).

**MAIN**

| Option | Effect |
|---|---|
| Force Host | Sets the party dvars so the lobby starts with you as host (kept applied in the pregame lobby) and patches the host check. Also keeps you host: the game normally looks for the player with the best connection before the countdown and hands the lobby over, this is skipped, and if another player starts such a vote your console wins it (also against Force Host Migration on another Silinium console; in public lobbies your console announces Force Host to the other players' consoles, so theirs doesn't even start the vote, which also makes it recognizable as Silinium), even if the game rates your NAT type or bandwidth as too bad to host or your console lagged as host before. A public match also stays on your console when most players lag out; the game would otherwise move it to another player. While Force Host is on, the game also ignores the NAT type, the bandwidth and an earlier lag when it decides elsewhere whether your console can host, such as in the party search. Not verified on the console yet. You still lose the host if your console freezes or is offline for about 24 seconds, and when you leave. Another player also takes the lobby over in a vote if your console has no connection to the game's servers, or if your stats show that you often left matches you hosted. |
| Force Host Migration | As a member of a public online lobby (not the host), starts a host-migration vote and votes for you with the preferred flag, so the migration hands the host to you. The menu stays open. Lobby only, and does nothing in other lobbies (private match, LAN, Combat Training, Theater; the menu shows "Only as a member of a public lobby"), where a migration would end the party, or when you are already host, which includes being alone in the lobby (the menu shows "You are already the host"). The attempt ends with the vote, after 10 seconds at the latest; pressing it again before that, or while a vote someone else started is running, does nothing (the menu shows "A host vote is already running"). It does not vote for you if the game rates your console as a bad host, such as for NAT type 3; turning on Force Host first skips the NAT type, bandwidth and lag checks, which leaves your host ratio and the connection to the game's servers. It does nothing (the menu shows "Host uses Force Host") if the host has Force Host of Silinium on. That needs a version with this check on both consoles and takes about 2 seconds after joining. Without it the vote starts, and the host keeps the lobby only if its Force Host also keeps the host in a vote (not in Silinium v1.0.0 or older) and the game doesn't rate its console as a bad host; otherwise the vote can hand the host to you. It only takes the host: turn on Force Host as well to keep it, otherwise the game may look for a better host again. Highly experimental, not verified on the console: it may do nothing, hand the host to another player, or freeze or end the lobby. A migration shows the host-migration screen for everyone. |
| Players to Start | `party_minplayers` used by Force Host. |
| Max Players | Appends `party_maxplayers N` to every playlist rule (up to 18 players), already while counting up or down, without pressing X. In the lobby it also sets `party_maxplayers` right away, so the lobby shows the new maximum without waiting for the next map; it is also sent to the lobby's members, so their lobby shows it too (in the match they show their playlist's maximum again, the limit is still the host's). In game (as host) it limits joins right away; raising it above the match's player count applies when the lobby returns. Once applied, any player's spawn in team deathmatch also sets `scr_tdm_scorelimit` (3000 below 5 players, 5000 below 7, 7500 below 13, else 10000). |
| Select Map | Opens the map selection in the lobby. The row shows the selected map. In a public lobby the other players only get maps from a playlist rotation. If the rotation of the current playlist has the map, the gametype becomes the one that playlist pairs with the map. Otherwise the host switches to another playlist whose rotation has the map with the selected gametype (the one with the largest share of that gametype; wager playlists that cost COD Points are skipped) and the menu shows "Switched to a playlist with this map and mode". The lobby is still offered in the original playlist, so players searching it keep finding it; the rules and the rotation of the following matches come from the new playlist. A map that is in no playlist rotation stays on the host and the menu shows a hint. |
| Select Gametype | Opens the game mode selection in the lobby. The row shows the selected game mode as its short name (`TDM`, `HQ` for Headquarters, `S&S` for Sticks and Stones). The list also holds the wager gametypes (Sticks and Stones, One in the Chamber, Gun Game, Sharpshooter) that the game's own list leaves out, with their own descriptions and icons (the game's data has wrong ones). In Combat Training it holds all of these game modes after Combat Training's own ones (only Gun Game, One in the Chamber and Search and Destroy tested on console so far). Once extended there, the list keeps the added modes until the game loads it again, so the game's own mode selection for Combat Training shows them too. In a Combat Training lobby an added mode may show by its internal name (such as `gun` for Gun Game) for the other players. After a match it may do so for you as well, until you open Select Gametype and pick another mode. Matches in the added modes give XP (seen with all three) and may count towards your other Combat Training stats, which Save Stats does not include. In a public lobby the gametype reaches the other players if the rotation of the current playlist has the current map with it, otherwise through a playlist switch like with Select Map. A wager gametype that only wager playlists costing COD Points have is not sent: the other players see the old mode in the lobby and the menu shows a hint. |
| End Game | Ends the match with the same `mr … endround` command as End Game in the pause menu (in game only). Works as host, and as client on hosts that don't block the command. |

**PATCHES**

| Option | Effect |
|---|---|
| Depatch Bounces | Restores the bounce exploit and disables fall damage. |
| UAV Shows Ghost | Off by default, multiplayer only. Enemies with Ghost appear on your minimap during a Spy Plane like every other enemy. The Blackbird already shows them. Only your own console sees them, and it also works in matches you don't host. The other effects of Ghost stay. |
| Disable DLC | Hides the DLC maps by clearing `ui_showDLCMaps` and `dlc2`–`dlc5`, and keeps them cleared if the game sets them again. Turning it off restores them. |
| Anti Godmode Classes | On by default. When you host a match, checks the classes of every client once their stats arrive. A godmode or invisible class (an invalid body, as Sakura Class Editor's "God Mode" writes) is set back to the default body before the game reads it, and once you have spawned you see "<name> had a godmode class (fixed)" in the kill feed. Turning it on during a match checks the players already in it: a fixed player's class cache is reset and a living player who plays such a class is killed ("<name> was killed for using a godmode class" in the kill feed), so they respawn with the fixed class (in rare cases the player keeps it until the next spawn). |
| One-Shot Sniper Last Kill | Off by default, multiplayer only, works when you host. A sniper bullet (L96A1, WA2000, PSG1, Dragunov; no melee or explosives) that would score the last kill kills with one hit, so the trickshot can't end in a hitmarker, and the victim skips Second Chance. Never for damage to a teammate or to yourself (friendly fire). Last kill means: Search and Destroy, a player of your team shoots and only one enemy is alive; Team Deathmatch, your team is one kill (100 points) from the scorelimit and one of your team shoots; Free-for-All, the shooter is one kill (50 points) from the scorelimit. No effect in other modes or without a scorelimit. |
| Disable Bomb | Off by default, multiplayer only, works when you host. Nobody can plant the bomb in Search and Destroy, your own team included, and the "hold to plant" hint is gone. It applies right away and stays on across rounds and matches until you turn it off. The bomb can still be picked up, a planted bomb can still be defused, and the objective icons stay. A plant that is already in progress when you turn it on can still finish. No effect in other modes. |
| Snipers Wallbang Any Wall | Off by default, multiplayer only, works when you host. Sniper bullets (L96A1, WA2000, PSG1, Dragunov) go through every wall, however thick, without losing damage to it, and through up to 100 surfaces instead of 5. That includes surfaces the game marks as impenetrable, and players: one shot can hit several enemies in a line with full damage. In team modes only for your team, in Free-for-All and other modes without teams for every player. Other weapons and enemy teams keep the normal walls. The damage falloff over distance stays. The shooter's console still draws the shot with the normal walls, so impacts behind a thick wall may not be visible even though the shot hits. |
| Friends As Party | On by default, multiplayer only. Shows your PSN friends on your team (not in free-for-all) in the party color like party members: blue compass arrow, overhead name and crosshair name, as the PC version does with Steam friends. Only your own console sees it. Friends are matched by their account (xuid) against the friends list the game keeps, so a changed in-game name doesn't matter. |
| Precam Animations | Off by default, multiplayer only. Shows your weapon animations live the way the killcam shows them (e.g. "glide" and "over the shoulder"). `cg_nopredict 1` does the same but makes the game feel delayed; with this option leave it at 0, then moving, aiming and shooting respond as usual. Only the animation and the model of your weapon follow the server, so they appear later by your ping plus up to one server frame. Only your own console sees it, and it also works in matches you don't host. |

**ACCOUNT**

| Option | Effect |
|---|---|
| Quick Recovery | Sets level 50 and 100,000,000 COD points and unlocks the pro perks (lobby only). |
| Prestige Unlocks | Removes the prestige requirement from create-a-class slots 6–10, weapon options such as the gold camo, face paints, clan tag features and calling cards (emblem backgrounds and icons), so they can be bought and used at any prestige. Items that only unlock after buying more items of the same group (classified, such as "Purchase 3 more face paints") are unlocked too. Rank requirements and COD point costs stay. It only works while the plugin is running, but what you buy or pick meanwhile is saved in your stats. When joining a lobby the game sets a prestige camo and the clan tag color back to none; while the option is on this is prevented. The server side check (`isItemLocked`) is only patched in matches you host. |
| Prestige | Sets the prestige (0–16, lobby only). |
| Save Stats | Asks for a name with the keyboard and saves your stats to `/dev_hdd0/tmp/Silinium/stats/<name>.bin` (lobby only): all classes, killstreaks, level, prestige, COD points, unlocks and purchases, the clan tag and its color, the names of the custom and prestige classes, and whether Prestige Unlocks is on. The name is lowercased, characters other than `a-z`, `0-9`, `_` and `-` become `_` (at most 24). A file with the same name is overwritten. If a save is interrupted after its file was written, it is completed the next time the list is opened; otherwise the previous file is kept. Emblem and calling card are not saved yet: they are not part of the stats buffer. |
| Load Stats | Lists the saved stats (at most 20, sorted by name). ✕ on a file opens a menu with **Load** and **Delete** (lobby only). Load replaces your stats with the file's, except the fields of your account and console (XUID, console info, tokens, bans and the cheater flag), sets the clan tag and the class names (a class name saved empty keeps the current name) and turns Prestige Unlocks on or off as it was saved. Clan tag and class names are written to your profile like when you change them in the game's menus. The profile keeps only 4 bytes of the clan tag (a color code counts as 2), so a longer saved tag is cut. Files saved by an earlier test build (without class names) can't be loaded. Stats saved with the Inphect Package can be loaded too: its own `/dev_hdd0/tmp/inphect/assets/BO1/stats.bin` is listed as **Inphect** (it can't be deleted from this menu), and copies of it put into `/dev_hdd0/tmp/Silinium/stats/` are listed by their name. Inphect saves only part of the stats (from the attachment stats to the weapon stats, without contracts and the after action report) and no clan tag, class names or Prestige Unlocks, so these stay as they are. |
| Change Name / Reset Name | Changes the local name with the keyboard / restores it, in the lobby and in game. In split screen both players are renamed, the second one gets the suffix the game uses (`Name(2)`, with at most 13 characters of the name before it); a player who joins later gets the changed name from the game, and Reset Name restores theirs too. In a lobby whose party you host the name in the party is changed too: in a private match the other members see it right away, in other lobbies with the next party update. In game the name is sent to the server again, which changes it for everyone. If you host, `HOST` in the bar (Show Performance) changes with it; other players' bars follow once their game gets the next party update after the match. While a `callkeyboard` keyboard is open in game, Change Name doesn't open. |

**SETTINGS**

| Option | Effect |
|---|---|
| Show Controls | Shows the open hint in the bar at the top left while the menu is closed. The controls in the footer are always shown. |
| Show Performance | While the menu is open, the bar at the top left shows performance values, updated twice per second; this option, off by default, keeps them on screen while the menu is closed, left of the open hint. It shows the host's name (`HOST`, while you are in a lobby or match), frames per second, the average and longest frame, and the CPU and RSX temperature in °C. While you host, it adds the average and longest time the game waited for the server frame: a long server wait means the server frame is the bottleneck, a long frame without it means drawing or the game itself is. In a match you don't host, it adds your own ping to the host instead. |
| Change Mod | Lobby only. ✕ opens a list with **None** and the mod folders in `/dev_hdd0/tmp/Silinium/mp` (sorted by name, at most 29, names of up to 24 characters). The cursor starts on the enabled mod. Picking a mod makes its `<mod>.mod` the only enabled one: an existing `<mod>.mod.off` is renamed back to `<mod>.mod`, otherwise an empty `<mod>.mod` is created, and every other `.mod` file is renamed to `.mod.off` (nothing is deleted, except an older `.mod.off` of the same name). None renames every `.mod` file to `.mod.off`. If a file can't be renamed, the popup reports the failure and the info line shows the mod that stays enabled. The info line shows the new mod right away, the next match loads it. |

**PLAYERS**

| Tab | Effect |
|---|---|
| Players | The tab lists the clients (in game) or party members (lobby). Each row shows the rank icon and level, then the clan tag in front of the name (in the lobby colored like in the lobby list, in game without color). Only the host can act on players: ✕ on a player opens a menu with **Kick** and **Ban** (in game when hosting the match, in the lobby when hosting its party). Players on your own console (split-screen guests) can't be kicked or banned in the lobby, because the kick would remove every player on that console, you included. Clients can scroll the list but not select anyone. In a lobby with two parties (a private party taken into a public lobby) the lobby list is shown first ("Lobby" in the footer), and △ switches to the private party ("Party"). Kick and Ban act on the list shown when you host its party, so you can still kick your own party members in a lobby you don't host. A player banned from the private party is removed again when they rejoin it; if they rejoin during a match, they are removed once you are back in the lobby. Bans from the menu last until the game is restarted (at most 16 names, the oldest is dropped) or until □ (**Unban All**) is pressed in the player list. Unban All clears the whole ban list, `banClient` bans included; the hint shows how many names are banned and is only shown while there are any. The game uses one ban list for all parties, so players banned with `banClient` in a match you host, or in a public lobby you host, are also kept out of your private party. The list holds 16 names; when it is full, a new ban replaces the oldest one, so `banClient` bans can be pushed out by bans from the menu and the other way around. Bans from the menu that were pushed out, or lost when the game resets a party, come back once there is room in the list; `banClient` bans don't. If the game does not take a name back, Silinium logs a warning and stops restoring bans from the menu until Unban All is pressed. Outside a lobby it shows "Not in a lobby". |

Quick Recovery and Prestige write to your online stats, only in the lobby. In split screen Quick Recovery, Prestige, Prestige Unlocks and Load Stats apply to both players; Save Stats saves the first player's stats, and Load Stats sets the clan tag and the class names only for the first player. The game gives the second player a copy of the first player's stats when they join. Quick Recovery also sets the `rank` stat, which the menus show the level from.

Save, Load and Delete Stats and Change Mod show their result as a PS3 notification when [webMAN MOD](https://github.com/aldostools/webMAN-MOD) is installed (sent to webMAN's `/popup.ps3` on `127.0.0.1`; a plugin in the game can't show XMB notifications itself). Without webMAN the result is shown for a few seconds in the top left corner instead.

## Host menu in zombies
> [!WARNING]
> Only partly tested on a console. Confirmed: the menu opens and is drawn correctly, also in split screen, you can sprint while it is open, and with Force Host a public match starts and runs alone. Not every other option was tried. The addresses were found by comparing the zombies EBOOT with the multiplayer one.

Needs the [zombies EBOOT](README.md#install). The menu opens, looks and is controlled as in multiplayer, in the main menu, the lobby and in a match (Dead Ops Arcade included). In campaign levels, which run on the same EBOOT, it stays closed. The options work as described [above](#host-menu), except for these differences:

| Tab | Options | Different in zombies |
|---|---|---|
| MAIN | Force Host | Starts a public lobby alone with Players to Start on 1, and players in split screen count too; without it the game always waits for a player on another console. A private or system link lobby still needs a player on another console; to play alone, start a solo game. An online, private or system link match goes on with a single player, also when the others leave; without it the game ends such a match. Keeps you host in a vote for a better host as in multiplayer, and the game doesn't rate the host ratio here. Zombies has no way to hand a running match to another player, so nothing is blocked there. |
| MAIN | Force Host Migration | Works as in multiplayer (as a member of a public online lobby) and is just as experimental: it was only traced statically and not tried on a console. |
| MAIN | Players to Start | Goes from 1 to 4. It is only the minimum number of players: a public lobby also waits until enough of them are ready. |
| MAIN | Ready All Players | Zombies only. Sets everyone in a lobby you host to ready and keeps them ready while it is on, also players who join later and without Force Host; the other players see it too. After turning it off, the other players' own state counts again, you stay ready. |
| MAIN | Max Players | Goes from 1 to 4. Sets `party_maxplayers` directly instead of changing the playlist rules, and sets it again if your lobby changes it. |
| MAIN | Restart Game | Zombies only, in game and only shown to the host. Restarts the map from round 1 at once, without asking, with the same command as Restart Level in the pause menu. The game itself only offers that in solo and local split screen games; in online, private and system link matches it is untested. |
| MAIN | End Game | As the host of an online, private or system link match, ends it for everyone with the normal GAME OVER screen. A solo game quits straight to the main menu like Quit in the pause menu, and a local split screen game ends after a few seconds, both without GAME OVER. As a client it should end the match on a host without Silinium, a host with Silinium blocks it. Except for the GAME OVER screen, this was read from the PC version's scripts and not tried on a console. |
| PATCHES | German Region Lock | Zombies only, and only shown in the main menu, not in a lobby or a match. On after every start in the German version, off in all others. Turn it off in the German version to play with all other versions, see [German region lock](#german-region-lock). The multiplayer patches are not available. |
| ACCOUNT | Change Name, Reset Name | Change Name opens the console's own on-screen keyboard. If it can't be opened, the menu says so and the name stays. |
| SETTINGS | Show Controls, Show Performance, Change Mod | Change Mod lists and switches the mods in `/dev_hdd0/tmp/Silinium/zm`. |
| PLAYERS | Kick, Ban | The rows only show names, without level and clan tag. |

Select Map and Select Gametype are not available in zombies.

## Always on in multiplayer
When you host with Silinium, only you can end the game with `mr … endround`: the command is dropped for other clients and you see "<name> tried to end the game" in the kill feed.

In a private or offline match with a wager gametype, every console with Silinium sets `xblive_wagermatch 1` for the match, also as a member of someone else's match, and restores the previous value afterwards (also when the load is aborted). Without it the HUD shows the wager kill feed next to the normal one and the scripts show score popups; consoles without Silinium only get the scripts' part from the host. Public matches are left alone, because it is unknown whether the dvar triggers wager bets or payouts there. Combat Training is left alone as well, because it saves its own stats; wager gametypes show both kill feeds there (seen with Gun Game).

The loader always lifts the restrictions on class names and the clan tag: their keyboards skip the character, profanity and "3arc"/"COD" checks, and the clan tag keeps color codes (`^1`…). The only character dropped from the clan tag is `%`, because other consoles may print the tag as a format string.

When you host a ranked or wager match, it no longer ends because all opponents have left: the forfeit countdown is stopped before it is shown, so you can stay in the match alone. The time limit, the score limit and End Game still end the match. This also means that nobody wins by forfeit anymore: the players who stay, your teammates in public matches included, play on until the time or score limit and win or lose on score. There is no option to turn this off. In One in the Chamber you also keep respawning without lives left while you are alone; if you were already eliminated when the others left, you stay a spectator. In team modes with limited lives such as Search and Destroy, a round still ends when the last opponent leaves, and the match goes on with the next round unless that round decided it.

When you host a match, every player's variable zoom level (the adjustable zoom of scopes) is kept per weapon across respawns for the whole match. A weapon given on spawn or picked up gets the zoom level its new owner last used with it. A new map clears the levels.

The killcam shows you your own playercard when you are the killer, for example in the final killcam. The game hides it on the killer's own console, all other players see it anyway. Silinium sets the dvar `killcam_final` to 1 for this, which was found by [itacentury](https://github.com/itacentury). It also works in matches you don't host. When you host, Silinium sends the dvar to every player who enters the match, so players without Silinium see their own card too; it stays set on their console, usually until they restart the game.

The friends menu asks PSN for the presence of every friend in every frame, which stalled the server of a host who had the menu open. Silinium caches each friend's answer for one second (up to 100 friends).

## Anti-Freeze
In multiplayer and zombies the loader blocks what the "Freeze PS3" options of RTM tools send to other consoles ([src/protection/anti_freeze.c](src/protection/anti_freeze.c)). It is always on. The zombies version has the same gaps and gets the same protection; it was only traced statically and not tried on a console.

| Attack | Protection |
|---|---|
| A host sends `C <n>` or `a <n>` with an invalid weapon (e.g. `C 2026`, `C 44444444444`, `a -1`). The game looks the weapon up without a bounds check. | Server commands with a weapon outside the weapon table are dropped. |
| A host sends `j <id> <type> …` with a dynamic entity (a movable or destructible object of the map) that doesn't exist, or with a position or direction that is not a number or far outside any map. The game uses these values without a check. | Dropped. |
| A host sends `d <index> …` with a configstring index outside the 2754 configstrings (3149 in zombies), or in zombies with a text length that goes past the end of the command. The game stops the match with an error or reads far too much memory. | Dropped, also when a long `d` arrives in pieces (`x`, `y`, `z`) or the pieces get too long. The match goes on. |
| A host sends `N …`, which writes to your stats, with a position outside the stats or an invalid length. | Dropped. |
| In zombies, a host sends `3` (clears configstrings), `?`, `^` (client number), `=` (entity) or `7` (leaderboard) with a number outside the valid range, or `7` with more than 10 values. | Dropped. |
| A host turns on the 3D mode of the clients (`v r_stereo3DMode 1`, or the same dvar in a configstring or the data sent on joining). The game then draws outside of its frame buffer, which is only set up for 3D when the game starts, and the graphics chip stops. | While the game runs, the 3D mode can't be turned on or off anymore, whoever sets it: it stays as it was when the game started. The game's own 3D option (`r_stereo3DOn`), which likely restarts the game, can't be changed while you are connected to a match (in zombies: to someone else's match), not by you either; change it in the main menu or the lobby. All other dvars a host sets still work, mods use this. |
| Any party member sends the out-of-band packet `relay <n>` to another console with a party member index outside the 18 members (4 in zombies, e.g. `relay -1234567`). The game uses the index without a bounds check. | Dropped. |
| A player in the match sends the host a packet fragment with a negative or too large length, an invalid index or more data than the message can hold (the host can do the same to every client). The game copies the fragment without a check, the console crashes. | Dropped. As host you see who sent it in the kill feed. |
| Chat or a player name with a text icon (`^` followed by the byte 1 or 2). The game reads the next bytes as a pointer to the icon's material, so text from another console points to garbage and every console that draws it freezes. | Text icons with a pointer that isn't a loaded material are removed before the text is drawn (chat, kill feed and the other message windows, names, lobby list, scoreboard…). Text icons are removed from server commands (in zombies their `^` becomes a `.`), the rest of the command still runs. As host, chat with a text icon isn't sent on to the other players, and text icons are removed from player names and clan tags before they're sent to them, in game and in the lobby, so it also protects players without the loader. |

The protection targets what the known freeze options send (`C`, `a`, `d`, `relay`, packet fragments and text icons), the server command `j`, the 3D mode, and the crash when a string dvar's value is formatted. The remaining server commands of both games were checked in the game's code, and the ones that use a number from the host as an index or length without a check are covered too. There is no known attack with them. Not covered are unusual contents of a valid configstring and other packets.

A host froze once while a player spammed chat with text icons (Anti-Freeze had dropped them, so they are not the cause): a string dvar's value pointed to invalid memory, and the game crashed when a menu formatted it. How the dvar got there is unknown, there is no known attack. When the game formats such a value, or a string dvar without a value (NULL, which may crash too), it is now read as empty and the log names the dvar. Code that reads the value directly can still crash.

Each block is logged as `Anti-Freeze: dropped …` in the console output (for the 3D mode `a change to the 3D mode`, which doesn't show who set it), an invalid string dvar once per dvar (at most 32 lines) as `Anti-Freeze: dvar … was formatted with an invalid string …`. If its value can't be read for another reason, it is still passed to the game and logged first as `Anti-Freeze: dvar … passed to the game.`; the start of the game logs the code of a bad address as `Anti-Freeze: a bad address reads as …`. Packet fragments of an older message, which a late resend also produces, are dropped without a report and only logged in debug builds.
