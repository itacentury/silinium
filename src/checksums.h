#ifndef CHECKSUMS_H
#define CHECKSUMS_H

#include <stdbool.h>

/**
 * @file checksums.h
 * @brief Precomputed GSC checksums of the unmodified scripts, taken from InfinityOps.
 */

typedef struct ChecksumEntry {
    int mapHash;
    int gametypeHash;
    /** Written to scrChecksum_t; substract is set to 0 (as InfinityOps sends it). */
    unsigned int checksum;
    unsigned int programLen;
} ChecksumEntry;

/**
 * Bob Jenkins' one-at-a-time hash (signed arithmetic shifts, as in InfinityOps).
 * Wrapping math is done in uint32_t to avoid signed overflow UB; only the right shifts
 * are signed.
 */
int jenkins_hash(const char* key);
const ChecksumEntry* checksum_lookup(bool multiplayer, const char* mapname,
                                     const char* gametype);

#endif
