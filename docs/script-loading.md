# Script loading and checksums

> [!IMPORTANT]
> The section [Original write-up by iMCSx](#original-write-up-by-imcsx) was written by
> **[iMCSx](https://github.com/iMCSx)**, not by the Silinium authors. It comes from the
> [README](https://github.com/iMCSx/T5GSCLoader/blob/750ecd0a6b9ca1ad58902ba0404cb83443c6d7a2/README.md)
> of [T5GSCLoader](https://github.com/iMCSx/T5GSCLoader), which Silinium is a fork of, and is kept
> word for word (only the heading levels differ). "I" is iMCSx, and the text describes
> T5GSCLoader, not the current Silinium code.

## What Silinium does differently

*Written for Silinium.*

T5GSCLoader adds new scripts and patches the checksum with the second way described in [Patching Checksum](#patching-checksum). Silinium replaces stock scripts instead. Replaced scripts are compiled before the map script, so the checksum saved after the map script would already be modified. Silinium therefore uses the first way, with the precomputed tables from InfinityOps ([src/checksums.c](../src/checksums.c), 11 ZM and 312 MP entries, keyed by `jenkins_hash(mapname)` and `jenkins_hash(g_gametype)`).

- A map/gametype combination that is not in the tables keeps the real checksum, so other players can't join it.
- The tables only hold `checksum` and `programLen`. `substract` still matters: with the value from the modded compile, clients lose the connection while loading the map ("connection to host interrupted"). Silinium therefore sends `substract = 0`, the same value InfinityOps sends (it leaves the zeroed buffer of the caller untouched).

The built-in GSC functions are listed in [FEATURES.md](../FEATURES.md#gsc-functions).

## Original write-up by iMCSx

*Written by iMCSx for [T5GSCLoader](https://github.com/iMCSx/T5GSCLoader), unchanged.*

### Reversing
Everything is identical on `XBOX` and `PC`, you can easily adapt for these platforms.

#### Opcodes Checksum

The game load and compile scripts each time that a game is started or joined (host or client). Each game scripts will be compiled and will become opcodes, Each opcodes will pass in order through few instructions that will compute a checksum:

```
00596FC4    lwz   r10, 8(r4)    # Load the checksum from struct
00596FCC    slwi  r12, r10, 5   # Shift left by 5 bits (r10 << 5)   
00596FD0    subf  r6, r10, r12  # Substract checksum from the shifted checksum 
00596FD4    add   r5, r6, r21   # Add opcode value to checksum
00596FD8    stw   r5, 8(r4)     # Write checksum to struct
```

The lastest game script loaded is always the map one, right away this one loaded the checksum get copied from the function `Scr_GetChecksum`. On host side the checksum buffer is writed in the GameState that will be sent to clients. On client side, the checksum is read from GameState and compared with the client local value. This is the reason that if you change only a simple character in a GSC you'll not able to join/host with people.

The function signature of `Scr_GetChecksum` on PC is `8B C1 69 C9 38 10 02 00`.

**Note:** The checksum on client scripts (CSC) is computed but never checked on clients.

#### Patching Checksum

There is 3 values required for the client check: `checksum`, `programLen`, `substract`.

A struct pointer is passed in `Scr_GetChecksum` and the three values will be copied into it.
I thought about two ways to patch the checksum:

* The first one is to dump the right checksum and just hook `Scr_GetCheckum` to pass the right one after you edited a script, simple and works well. But you'll need to dump each checksum for each map and gamemodes, since the checksum is based on opcodes, a gamemode or a map will also load his own script, so **you'll have to dump ~900 different value** to be able to play on each map/modes in multiplayer.

* The second way is to load custom game scripts, **after the load of the main map script** which is the latest before the copy of the checksum, by this way we can **save the valid checksum** just-in time and replace it in `Scr_GetChecksum_Hook` when our custom game scripts have been loaded.

I used the second one to don't need to worry about dumping checksums per map/gamemodes, **we can auto patch it** like this. Of course this way require additionnal hooks and code.

#### Calling C functions

I made a quick exemple to show how to call C functions from game script.
You just have to make your function, and return his opd pointer from `Scr_GetFunction`, like i did for `setMemory` with hex strings. If you want to make your own function working with an entity like `self` ahead the function you need to hook `Scr_GetMethod` and use the second argument of this function (type) to return the according opd.

#### Why I made this now?

I made it for some people few months ago, to help and having some memories times by doing C and PPC. Then someone release his own with closed source when he heard that i made it.

Recently, by cleaning my desktop i came across that folder, I said to myself it would be a cool to share this, maybe some people are curious about how game scripts check is made.

Maybe this code will be useful to someone, who knows?
