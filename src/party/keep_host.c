#include "keep_host.h"

#include <stdio.h>
#include <string.h>
#include <sys/sys_time.h>

#include "cshook.h"
#include "host_menu/host_menu.h"
#include "host_menu/host_menu_ui.h"
#include "offsets.h"
#include "party/party_map.h"

#define PARTY_WANTS_MIGRATION(party) \
    (*(uint8_t*)((party) + t5o(PartyWantsMigrationOffset)))
#define PARTY_SETTINGS(party) (*(int*)((party) + T5_PartySettingsOffset))
#define PARTY_SETTINGS_CONTROLLER(settings) \
    (*(int*)((settings) + t5o(PartySettingsControllerOffset)))
#define PARTY_SETTINGS_SLOTS(settings) (*(int*)((settings) + T5_PartySettingsSlotsOffset))
#define PARTY_SETTINGS_EXTRA_SLOTS(settings) \
    (*(int*)((settings) + T5_PartySettingsExtraSlotsOffset))
#define PARTY_MIGRATING(party) (*(uint8_t*)((party) + T5_PartyMigratingOffset))
#define PARTY_RUNNING(party) (*(int*)((party) + t5o(PartyRunningOffset)))

// No nominee can beat them in a tie-break, so Force Host also wins against one another
// console sends with preferred = 1. NAT type 0 is what the game's getter (0x68FDA0)
// returns without connection info; real ones are 1 to 3, lower wins.
#define KEEP_HOST_NAT_TYPE 0
#define KEEP_HOST_FLAG 1
#define KEEP_HOST_BANDWIDTH 0x7FFFFFFF

/** party_maxMigrationTime (10 s): the game ends the vote by then. */
#define FORCE_MIGRATION_TIMEOUT_US (10 * 1000 * 1000)

/**
 * Own party message, "0" is the id of the LobbyParty. A console without Silinium drops
 * it: the message tables (0x1EBC70, 0x203AD8, 0x216368, 0x1D3FC0) and
 * CL_ConnectionlessPacket (0x1CC320) don't know the name and return 0, which the packet
 * loop ignores (0x3A31B4). ZM has three party tables (0x4FD958, 0x511EC8, 0x522AD0).
 * Traced statically, not verified on a console.
 */
#define FORCE_HOST_MESSAGE "0siliniumhost"
#define FORCE_HOST_ANNOUNCE_INTERVAL_US (2 * 1000 * 1000)
/** Two announcements may get lost. */
#define FORCE_HOST_ANNOUNCE_TIMEOUT_US (3 * FORCE_HOST_ANNOUNCE_INTERVAL_US)

#define PARTY_MEMBER_ADDRESS(party, i) \
    (*(uint32_t*)(PARTY_MEMBER(party, i) + T5_PartyMemberAddressOffset))

static bool installed;  ///< both hooks a vote needs

// The vote Force Host Migration started. Main thread only.
static bool grabHost;
static system_time_t grabStartTime;
static int grabOldHost;    ///< host member index when the vote started
static bool grabVoteSeen;  ///< the game's migration flag was set during the vote

// The last announcement of Force Host by the lobby's host. Main thread only.
static bool forceHostAnnounced;
static system_time_t forceHostAnnounceTime;
static int forceHostIndex;  ///< member index of the host that sent it

static bool should_keep_host(int party) {
    return hostMenu.forceHost && host_menu_party_is_local_host(party);
}

/** The index may be -1, the game's nominee if it rates the console as a bad host. */
static bool is_local_member(int party, int index) {
    return index >= 0 && index < t5o(PartyMaxMembers) &&
           PARTY_MEMBER_USED(party, index) &&
           Live_IsLocalXuid(PARTY_MEMBER_XUID(party, index));
}

/**
 * The local player's member slot, read from the party's host index. That index is
 * unverified and may be stale during a migration, so it only counts if it points at a
 * used slot with a local xuid.
 *
 * @return the slot, or -1 if the index doesn't point at the local player
 */
static int local_host_member(int party) {
    int member = PARTY_HOST_INDEX(party);
    return is_local_member(party, member) ? member : -1;
}

/**
 * Whether Party_StayHost would keep the lobby after a won vote: the same check with the
 * same arguments, after the Force Host patches.
 */
static bool is_good_host(int party) {
    int settings = PARTY_SETTINGS(party);
    if (!settings) {
        return false;
    }
    int slots = PARTY_SETTINGS_SLOTS(settings) + PARTY_SETTINGS_EXTRA_SLOTS(settings);
    return Live_IsGoodHost(PARTY_SETTINGS_CONTROLLER(settings), slots);
}

/**
 * Tells the members that a Force Host Migration can't win. Repeated, packets may get
 * lost.
 */
static void announce_force_host() {
    static bool announcing;  ///< only for the log line
    static bool checked;     ///< lastCheckTime is valid
    static system_time_t lastCheckTime;
    if (!Sys_IsMainThread()) {
        return;
    }
    // Without the hooks Force Host may lose the vote, so it must not block one.
    if (!installed || !should_keep_host(t5o(LobbyParty)) ||
        !host_menu_party_active(t5o(LobbyParty)) || !PARTY_RUNNING(t5o(LobbyParty)) ||
        !Com_IsPublicOnlineGame()) {
        announcing = false;
        checked = false;
        return;
    }
    system_time_t now = sys_time_get_system_time();
    if (checked && now - lastCheckTime < FORCE_HOST_ANNOUNCE_INTERVAL_US) {
        return;
    }
    checked = true;
    lastCheckTime = now;
    // Neither if the game rates this console as a bad host: Keep Host then sends the
    // original vote. Checked only once per interval, also while it fails: the check reads
    // the stats, dvars and the Demonware state.
    if (!is_good_host(t5o(LobbyParty))) {
        announcing = false;
        return;
    }
    int settings = PARTY_SETTINGS(t5o(LobbyParty));
    if (!settings) {
        return;
    }
    if (!announcing) {
        announcing = true;
        printf(T5INFO "Keep Host: announcing Force Host to the lobby.");
    }
    for (int i = 0; i < t5o(PartyMaxMembers); i++) {
        if (!PARTY_MEMBER_USED(t5o(LobbyParty), i) ||
            PARTY_MEMBER_ADDRESS_TYPE(t5o(LobbyParty), i) == PARTY_ADDRESS_TYPE_LOCAL) {
            continue;
        }
        Party_SendMessage(settings, PARTY_SETTINGS_CONTROLLER(settings), i,
                          PARTY_MEMBER_ADDRESS(t5o(LobbyParty), i), FORCE_HOST_MESSAGE);
    }
}

static bool host_has_force_host() {
    return forceHostAnnounced && PARTY_HOST_INDEX(t5o(LobbyParty)) == forceHostIndex &&
           sys_time_get_system_time() - forceHostAnnounceTime <
               FORCE_HOST_ANNOUNCE_TIMEOUT_US;
}

/** The host of the next lobby may have the same member index. */
static void forget_force_host_announcement() {
    if (!host_menu_party_active(t5o(LobbyParty))) {
        forceHostAnnounced = false;
    }
}

/** Takes the announcement of Force Host, but only from the host of the lobby. */
int Party_DispatchMigrationMessage_Hook(int party, const char* name, int localClientNum,
                                        uint64_t address0, uint64_t address1,
                                        uint64_t address2, void* msg) {
    if (party != t5o(LobbyParty) || strcmp(name, FORCE_HOST_MESSAGE) != 0) {
        return Party_DispatchMigrationMessage_Trampoline(
            party, name, localClientNum, address0, address1, address2, msg);
    }
    int sender = Party_FindMemberByAddress(party, address0, address1, address2);
    if (sender >= 0 && sender == PARTY_HOST_INDEX(party)) {
        if (!host_has_force_host()) {
            printf(T5INFO "Force Host Migration: the host uses Force Host.");
        }
        forceHostAnnounced = true;
        forceHostAnnounceTime = sys_time_get_system_time();
        forceHostIndex = sender;
    }
    return 1;
}

static void expire_force_migration() {
    if (!grabHost) {
        return;
    }
    const char* reason = NULL;
    if (!host_menu_party_active(t5o(LobbyParty)) || !PARTY_RUNNING(t5o(LobbyParty))) {
        reason = "the lobby ended or the match started";
    } else if (PARTY_HOST_INDEX(t5o(LobbyParty)) != grabOldHost) {
        // The start of a vote doesn't write the index (static), so this can't disarm the
        // vote before its first nomination.
        reason = "the lobby has a new host";
    } else if (!PARTY_MIGRATING(t5o(LobbyParty)) && grabVoteSeen) {
        // The old host won, the game cleared the flag (see T5_PartyMigratingOffset).
        reason = "the vote ended";
    } else if (sys_time_get_system_time() - grabStartTime >= FORCE_MIGRATION_TIMEOUT_US) {
        reason = "timed out";
    }
    if (reason) {
        grabHost = false;
        printf(T5INFO "Force Host Migration: vote disarmed, %s.", reason);
        return;
    }
    if (PARTY_MIGRATING(t5o(LobbyParty))) {
        grabVoteSeen = true;
    }
}

void keep_host_update() {
    announce_force_host();
    forget_force_host_announcement();
    expire_force_migration();
}

/**
 * Starts the host vote and restores the module's TOC (r2) afterwards.
 *
 * Party_StartHostMigration tail-calls the vote start (0x218AE0, ZM 0x523EB8), which
 * tail-calls Party_SendNomination (0x2187F4, ZM 0x523D14): its prehook (cshook) runs on
 * this frame and saves the game's r2 in its TOC save slot (0x28), where the call saved
 * the module's. The compiler reloads r2 from there after the call, so it is set again
 * from a register.
 */
static __attribute__((noinline)) void start_host_migration(int party) {
    uint64_t toc;
    __asm__ volatile("mr %0, 2" : "=r"(toc));
    Party_StartHostMigration_Trampoline(party);
    __asm__ volatile("mr 2, %0" : : "r"(toc));
}

void Party_StartHostMigration_Hook(int party) {
    if (!should_keep_host(party)) {
        start_host_migration(party);
        return;
    }
    // The countdown doesn't start while the flag is set; a finished migration clears it
    // too (see T5_PartyWantsMigrationOffset).
    PARTY_WANTS_MIGRATION(party) = 0;
    printf(T5INFO "Keep Host: skipped the search for a better host.");
}

/**
 * Overrides the local player's host vote with preferred = 1.
 *
 * Keep Host votes for the current host (the local player when it hosts). All values are
 * replaced: the game may pass those of another player's nominee it took over. Force
 * Host Migration votes for the local member when it armed a grab, so it wins the
 * migration it started; only the own nomination is boosted, since the hook also fires
 * when the console re-broadcasts a nominee adopted from others. Unmodded consoles compare
 * preferred first as well, so they take the boosted nominee over too. The game ends the
 * lobby after a won vote if it rates the host as a bad host. The Force Host patches skip
 * the NAT type, the bandwidth and the allow-host byte a server lag clears
 * (T5_GoodHost_*Patch); if it still fails (bad host ratio, no Demonware connection), Keep
 * Host sends the original vote, so another player can take the lobby over instead of it
 * ending. A member that wins isn't rated: Party_StayHost only rates a console that
 * already hosts (0x21627C).
 */
void Party_SendNomination_Hook(int party, int localClientNum, int nominee, int preferred,
                               int bandwidth, int natType, int flag) {
    // A frame may not have been painted since the vote expired.
    expire_force_migration();
    if (should_keep_host(party)) {
        int member = local_host_member(party);
        if (member < 0) {
            printf(T5WARNING
                   "Keep Host: host index %d isn't the local player, vote unchanged.",
                   PARTY_HOST_INDEX(party));
        } else if (!is_good_host(party)) {
            printf(T5WARNING
                   "Keep Host: the game doesn't rate this console as a good "
                   "host, vote unchanged.");
        } else {
            nominee = member;
            preferred = 1;
            natType = KEEP_HOST_NAT_TYPE;
            flag = KEEP_HOST_FLAG;
            bandwidth = KEEP_HOST_BANDWIDTH;
            printf(T5INFO "Keep Host: voting for the local player as host.");
        }
    } else if (grabHost && party == t5o(LobbyParty) && is_local_member(party, nominee)) {
        preferred = 1;
        printf(T5INFO "Force Host Migration: voting for the local player as host.");
    }
    Party_SendNomination_Trampoline(party, localClientNum, nominee, preferred, bandwidth,
                                    natType, flag);
}

bool keep_host_available() { return installed; }

void keep_host_force_migration() {
    // Runs before the update of the frame, an expired vote must not block a new one.
    expire_force_migration();
    if (!installed || !host_menu_party_active(t5o(LobbyParty)) ||
        !PARTY_RUNNING(t5o(LobbyParty)) || !Com_IsPublicOnlineGame()) {
        printf(
            T5WARNING
            "Force Host Migration: only as a member of a public online lobby, skipped.");
        host_menu_ui_show_status("Only as a member of a public lobby");
        return;
    }
    if (host_menu_party_is_local_host(t5o(LobbyParty))) {
        printf(T5WARNING "Force Host Migration: already the host, skipped.");
        host_menu_ui_show_status("You are already the host");
        return;
    }
    // Another start clears all nominations and restarts the game's migration timer. The
    // vote may be another console's; the own one stays armed after the game's ended only
    // if the start didn't set the flag.
    if (grabHost || PARTY_MIGRATING(t5o(LobbyParty))) {
        printf(T5WARNING "Force Host Migration: a vote is already running, skipped.");
        host_menu_ui_show_status("A host vote is already running");
        return;
    }
    if (host_has_force_host()) {
        printf(T5WARNING "Force Host Migration: the host uses Force Host, skipped.");
        host_menu_ui_show_status("Host uses Force Host");
        return;
    }
    grabHost = true;
    // The nomination inside the start already runs expire_force_migration().
    grabVoteSeen = false;
    grabStartTime = sys_time_get_system_time();
    grabOldHost = PARTY_HOST_INDEX(t5o(LobbyParty));
    start_host_migration(t5o(LobbyParty));
    // The start sets the flag right away (0x21856C, traced statically), else the timeout
    // disarms the vote.
    grabVoteSeen = PARTY_MIGRATING(t5o(LobbyParty)) != 0;
    if (!grabVoteSeen) {
        printf(T5WARNING
               "Force Host Migration: the start didn't set the migration flag, waiting "
               "for it.");
    }
}

int keep_host_init() {
    // party_map_init() also does it, but only runs in MP.
    t5ni(Com_IsPublicOnlineGame);
    t5ni(Party_SendMessage);
    t5ni(Party_FindMemberByAddress);
    t5nhi(Party_DispatchMigrationMessage);
    t5nhi(Party_StartHostMigration);
    t5nhi(Party_SendNomination);
    t5ni(Live_IsGoodHost);
    int res;
    if ((res = cs_hook_install(Party_StartHostMigration, CS_HOOK_TYPE_CTR)) < 0) {
        return res;
    }
    res = cs_hook_install(Party_SendNomination, CS_HOOK_TYPE_CTR);
    if (res < 0) {
        return res;
    }
    installed = true;
    // Without it only the check for the host's Force Host is missing.
    return cs_hook_install(Party_DispatchMigrationMessage, CS_HOOK_TYPE_CTR);
}
