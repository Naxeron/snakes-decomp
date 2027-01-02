#ifndef SNAKES_S60_ASSETS_H
#define SNAKES_S60_ASSETS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Support utilities for regular Symbian S60 asset packages (S60 3rd Edition
 * .sis/.sisx and S60 2nd Edition .sis):
 *   - Blowfish-ECB decryption of S60v3 6r45-zz01..05.pakc archives
 *   - Symbian v3 compressed Unicode RSS (0x101F4A6B) SCSU entry decoding
 *   - N-Gage (6r45_1.r01) -> S60v3 (6r45_1b.r01..r161) resource ID remapping
 */

/* Decrypt an encrypted S60v3 .pakc buffer into a newly malloc()'d standard .pak buffer.
 * Returns true on success (*out_buf must be freed by caller). */
bool s60_decrypt_pakc(const uint8_t *in, size_t in_len,
                      uint8_t **out_buf, size_t *out_len);

/* Decode one entry from a Symbian v3 compressed Unicode resource file (0x101F4A6B).
 * If is_compressed is false, copies raw bytes verbatim.
 * Returns newly malloc()'d buffer (*out_buf) and byte length (*out_len). */
bool s60_rsc_decode_entry(const uint8_t *raw, size_t raw_len, bool is_compressed,
                          uint8_t **out_buf, size_t *out_len);

/* Map an N-Gage 6r45_1.rXX 1-based resource index (1..740) to the corresponding
 * 1-based resource index in S60v3 6r45_1b.rXX (1..510), or 0 if not present. */
uint16_t s60_map_ngage_res_id(uint16_t ngage_idx);

/* Localized UTF-8 fallback string for N-Gage-only UI IDs absent in S60v3
 * (lang_id: 1=EN, 2=FR, 3=DE, 4=ES, 5=IT; returns "" if none). */
const char *s60_fallback_label(uint16_t ngage_idx, int lang_id);

#endif
