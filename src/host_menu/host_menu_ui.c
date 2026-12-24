/**
 * @file host_menu_ui.c
 * @brief The host menu UI as one translation unit, built from its topic files.
 *
 * The topic files are only compiled through this file (build.py skips a .c that another
 * .c includes), so what they share in host_menu_internal.h stays static. GCC 4.1 has no
 * LTO: compiled one by one, the shared helpers were extern, not inlined and each got an
 * OPD and TOC entries, which took the module from 5 to 6 pages of 64 KB (see
 * MAX_MODULE_PAGES in build.py).
 */

#include "host_menu_anim.c"     // easing and tweens
#include "host_menu_draw.c"     // colors, fonts and the drawing primitives
#include "host_menu_input.c"    // pad input, cursor and tabs, runs in the menu thread
#include "host_menu_list.c"     // option rows, toggles and row fades
#include "host_menu_modal.c"    // modals and the line of the open animation
#include "host_menu_mods.c"     // Change Mod and the mod on the info line
#include "host_menu_options.c"  // menu structure (host_menu_ui_init), option callbacks
#include "host_menu_osk.c"      // the on-screen keyboard for zombies
#include "host_menu_overlay.c"  // status line and overlay bar
#include "host_menu_panel.c"    // panel layout and host_menu_ui_draw (both draw hooks)
#include "host_menu_players.c"  // player list, player modal and kicks
#include "host_menu_stats.c"    // Save / Load / Delete Stats
#include "host_menu_visuals.c"  // player visuals of the DEBUG tab, debug builds only
