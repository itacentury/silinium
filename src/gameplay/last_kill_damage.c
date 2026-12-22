#include "last_kill_damage.h"

#include <stdbool.h>
#include <string.h>

#include "cshook.h"
#include "host_menu/host_menu.h"
#include "host_menu/host_menu_ui.h"
#include "offsets.h"
#include "protection/anti_freeze.h"
#include "t5.h"

#define PARAM_ATTACKER 1
#define PARAM_DAMAGE 2
#define PARAM_MEANS_OF_DEATH 4
#define PARAM_WEAPON 5

/** As in CenturyPackage; the kill path copes with the very negative health. */
#define LAST_KILL_DAMAGE 10000000
// Score of one kill: _rank.gsc registers "kill" and "headshot" with 100 in team
// gametypes and 50 otherwise (dm.gsc again with 50). In FFA checkScoreLimit compares
// self.score, the gclient score; assists add 1 point each in dm.gsc, but score + kill >=
// limit stays exact.
#define TEAM_KILL_SCORE 100
#define FFA_KILL_SCORE 50

#define LEVEL_CLIENTS (*(int*)T5_LevelClients)
#define GCLIENT(clientNum) (LEVEL_CLIENTS + (clientNum) * T5_GClientSize)
#define GCLIENT_SCORE(gclient) (*(int*)((gclient) + T5_GClientScoreOffset))
#define GCLIENT_SESSION_STATE(gclient) (*(int*)((gclient) + T5_GClientSessionStateOffset))
#define GCLIENT_TEAM(gclient) (*(int*)((gclient) + T5_GClientTeamOffset))
#define GCLIENT_LAST_STAND(gclient) (*(int*)((gclient) + T5_GClientLastStandOffset))
#define ENT_CLIENT(ent) (*(int*)((char*)(ent) + T5_GEntityClientOffset))
#define ENT_HEALTH(ent) (*(int*)((char*)(ent) + T5_GEntityHealthOffset))
#define TEAM_SCORE(team) (((int*)T5_LevelTeamScores)[team])

#define SCRIPT_PARAM_COUNT (*(unsigned int*)T5_ScrVmPubOutparamcount)
#define SCRIPT_PARAM(i) (*(int*)T5_ScrVmPubTop - (int)(i) * T5_VariableValueStackSize)
#define SCRIPT_PARAM_VALUE(i) (*(int*)SCRIPT_PARAM(i))
#define SCRIPT_PARAM_TYPE(i) (*(int*)(SCRIPT_PARAM(i) + 4))

#define ENTREF_ENTNUM(entref) ((uint16_t)((entref) >> 32))
#define ENTREF_CLASSNUM(entref) ((uint16_t)((entref) >> 16))

static bool starts_with(const char* text, const char* prefix) {
    return strncmp(text, prefix, strlen(prefix)) == 0;
}

static bool is_sniper(const char* weapon) {
    static const char* const snipers[] = {"l96a1_", "wa2000_", "psg1_", "dragunov_"};
    for (unsigned int i = 0; i < sizeof(snipers) / sizeof(*snipers); i++) {
        if (starts_with(weapon, snipers[i])) {
            return true;
        }
    }
    return false;
}

static bool is_bullet(const char* meansOfDeath) {
    return !strcmp(meansOfDeath, "MOD_RIFLE_BULLET") ||
           !strcmp(meansOfDeath, "MOD_HEAD_SHOT");
}

static const char* gametype() {
    dvar_s* dvar = Dvar_FindVar("g_gametype");
    return dvar && dvar->current.string ? dvar->current.string : "";
}

/**
 * ui_scorelimit is level.scoreLimit (_globallogic.gsc sets it from the gametype's
 * scorelimit dvar), created by script and so a string dvar. 0 means no limit.
 */
static int score_limit() {
    dvar_s* dvar = Dvar_FindVar("ui_scorelimit");
    if (!dvar) {
        return 0;
    }
    if (dvar->type == DVAR_TYPE_INT) {
        return dvar->current.integer;
    }
    if (dvar->type != DVAR_TYPE_STRING || !dvar->current.string) {
        return 0;
    }
    return (int)game_strtol(dvar->current.string, NULL, 10);
}

static bool is_one_kill_from_limit(int score, int killScore) {
    int limit = score_limit();
    return limit > 0 && score + killScore >= limit;
}

/** The host's server gclient, 0 if the local client isn't known. */
static int host_gclient() {
    if (!CG_CLIENTINFO_BASE || !LEVEL_CLIENTS) {
        return 0;
    }
    return GCLIENT(CG_CLIENTNUM);
}

static int alive_players(int team) {
    if (!SV_CLIENTS) {
        return 0;
    }
    int count = 0;
    int maxClients = host_menu_max_clients();
    for (int i = 0; i < maxClients; i++) {
        // A player who left may still have a gentity that looks alive (unverified).
        if (!SV_CLIENT_IN_USE(i)) {
            continue;
        }
        void* ent = G_ENTITY(i);
        int gclient = ENT_CLIENT(ent);
        if (gclient && GCLIENT_TEAM(gclient) == team &&
            GCLIENT_SESSION_STATE(gclient) == T5_SessionStatePlaying &&
            ENT_HEALTH(ent) > 0) {
            count++;
        }
    }
    return count;
}

static bool is_last_kill(int attacker, int victim) {
    const char* type = gametype();
    if (!strcmp(type, "dm")) {
        return is_one_kill_from_limit(GCLIENT_SCORE(attacker), FFA_KILL_SCORE);
    }

    int host = host_gclient();
    if (!host) {
        return false;
    }
    int team = GCLIENT_TEAM(attacker);
    if (team != GCLIENT_TEAM(host) || (team != T5_TeamAxis && team != T5_TeamAllies)) {
        return false;
    }
    // With friendly fire on, Callback_PlayerDamage passes team damage on, to the teammate
    // or reflected to the attacker.
    if (GCLIENT_TEAM(victim) == team) {
        return false;
    }
    if (!strcmp(type, "tdm")) {
        return is_one_kill_from_limit(TEAM_SCORE(team), TEAM_KILL_SCORE);
    }
    if (!strcmp(type, "sd")) {
        return alive_players(team == T5_TeamAxis ? T5_TeamAllies : T5_TeamAxis) == 1;
    }
    return false;
}

/** The attacker's gclient, 0 if the attacker is undefined or not a player. */
static int attacker_gclient() {
    if (SCRIPT_PARAM_TYPE(PARAM_ATTACKER) != T5_VarPointer ||
        Scr_GetPointerType(PARAM_ATTACKER, SCRIPTINSTANCE_SERVER) != T5_VarEntity) {
        return 0;
    }
    return ENT_CLIENT(Scr_GetEntity(PARAM_ATTACKER));
}

static bool should_boost(int victim) {
    if (!hostMenu.lastKillDamage || SCRIPT_PARAM_COUNT <= PARAM_WEAPON ||
        SCRIPT_PARAM_TYPE(PARAM_DAMAGE) != T5_VarInteger) {
        return false;
    }
    if (!is_bullet(Scr_GetString(PARAM_MEANS_OF_DEATH, SCRIPTINSTANCE_SERVER)) ||
        !is_sniper(Scr_GetString(PARAM_WEAPON, SCRIPTINSTANCE_SERVER))) {
        return false;
    }
    int attacker = attacker_gclient();
    if (!attacker || attacker == victim) {
        return false;
    }
    return is_last_kill(attacker, victim);
}

/** The victim's gclient, 0 for anything but a player, which the game rejects itself. */
static int victim_gclient(uint64_t entref) {
    int entnum = ENTREF_ENTNUM(entref);
    if (ENTREF_CLASSNUM(entref) != CLASS_NUM_ENTITY || entnum >= HOST_MENU_MAX_CLIENTS) {
        return 0;
    }
    return ENT_CLIENT(G_ENTITY(entnum));
}

void PlayerCmd_finishPlayerDamage_Hook(uint64_t entref) {
    int victim = victim_gclient(entref);
    if (!victim || !should_boost(victim)) {
        PlayerCmd_finishPlayerDamage_Trampoline(entref);
        return;
    }

    SCRIPT_PARAM_VALUE(PARAM_DAMAGE) = LAST_KILL_DAMAGE;
    // Marks Second Chance as used for this one hit, so the victim dies right away.
    int lastStand = GCLIENT_LAST_STAND(victim);
    GCLIENT_LAST_STAND(victim) = 1;
    // A GSC runtime error in the builtin (a mod passing bad later parameters) longjmps
    // out of the trampoline and skips the restore, so the flag stays set for that life.
    // The stock Callback_PlayerDamage never does this; accepted as a known edge case.
    PlayerCmd_finishPlayerDamage_Trampoline(entref);
    // Keeps a value the game wrote during the kill.
    if (GCLIENT_LAST_STAND(victim) == 1) {
        GCLIENT_LAST_STAND(victim) = lastStand;
    }
}

static bool installed;

bool last_kill_damage_available() { return installed; }

int last_kill_damage_init() {
    // Also set by anti_freeze_init(), set here so the init order doesn't matter.
    t5nmi(game_strtol);
    t5nmi(Scr_GetPointerType);
    t5nmi(Scr_GetEntity);
    t5nmhi(PlayerCmd_finishPlayerDamage);
    int res = cs_hook_install(PlayerCmd_finishPlayerDamage, CS_HOOK_TYPE_CTR);
    installed = res >= 0;
    return res;
}
