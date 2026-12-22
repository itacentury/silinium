#ifndef VIDEO_RECORD_H
#define VIDEO_RECORD_H

/**
 * @file video_record.h
 * @brief Video recording removal (MP only, always on): the game no longer loads the
 *        cellRec module (sysmodule 0x35) at boot, so its 128 kB stay in the game's
 *        budget.
 *
 * Recording through the recordvid command looks unreachable in the retail game anyway;
 * the cellRec import stubs return 0 in case a path is reached.
 */

/**
 * Patches the module load and the cellRec stubs. Has to run before the game loads the
 * module at boot; if that already happened or any patch site holds something unexpected,
 * it logs a warning, changes nothing and returns 0.
 *
 * @return the negative write error, else 0
 */
int video_record_remove();

#endif /* VIDEO_RECORD_H */
