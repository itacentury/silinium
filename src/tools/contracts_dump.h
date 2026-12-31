#ifndef CONTRACTS_DUMP_H
#define CONTRACTS_DUMP_H

/**
 * @file contracts_dump.h
 * @brief Dump Contracts of the DEBUG tab: writes the contracts.info of the online WAD to
 * SCRIPTS_PATH "/contracts.info" (MP only).
 *
 * Debug builds only. The stats only store contract indices, the names come from this
 * file. The game parses it once per start, usually before the menu can be opened, so the
 * dump inflates it again from the WAD instead of hooking the parser.
 */

#ifdef SILINIUM_DEBUG

void contracts_dump_init();
/** Any thread, contracts_dump_run does the work. */
void contracts_dump_start();
/** Runs a started dump. Every frame, on the main thread like the game's own inflate. */
void contracts_dump_run();

#endif

#endif /* CONTRACTS_DUMP_H */
