#ifndef SNAKES_I18N_H
#define SNAKES_I18N_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Internal Snakes language IDs (1..5 match original N-Gage, 6 = Russian) */
enum {
    I18N_LANG_EN = 1,
    I18N_LANG_FR = 2,
    I18N_LANG_DE = 3,
    I18N_LANG_ES = 4,
    I18N_LANG_IT = 5,
    I18N_LANG_RU = 6,
    I18N_LANG_COUNT = 6
};

#define I18N_SYMBIAN_RUSSIAN 16
#define I18N_MAX_RSC_ID      740
#define I18N_BANNER_COUNT    11

/* Initialize embedded locales and merge any runtime override JSONs from disk. */
void i18n_init(const char *save_dir, const char *app_dir);
void i18n_shutdown(void);

/* Active language state (1..I18N_LANG_COUNT). */
int  i18n_get_lang(void);
void i18n_set_lang(int lang_id);

/* Explicit startup language override (from CLI --lang <code>; 0 = unset). */
void i18n_set_cli_lang(int lang_id);
int  i18n_get_cli_lang(void);

/* Language code / Symbian TLanguage mapping helpers. */
int         i18n_lang_from_code(const char *code);
int         i18n_lang_from_symbian(int symbian_lang);
int         i18n_lang_to_symbian(int lang_id);
const char *i18n_lang_code(int lang_id);
const char *i18n_lang_name(int lang_id);
int         i18n_detect_system_lang(void);

/* Localized lookups (UTF-8; automatically fall back to English if missing). */
const char *i18n_rsc(int lang_id, uint16_t res_idx);
const char *i18n_ui(const char *key);
const char *i18n_touch(const char *key);
const char *i18n_banner(int lang_id, int banner_idx);
bool        i18n_banner_use_text(int lang_id);
const char *i18n_level_name(int lang_id, const char *stem);
const char *i18n_intro_line(int lang_id, const char *stem, int line_idx);

/* UTF-8 decoding / UTF-16LE encoding helpers shared by UI & text renderers. */
uint32_t i18n_utf8_next(const char **p);
size_t   i18n_utf8_to_u16(const char *utf8, uint16_t *out, size_t max_chars);

#endif /* SNAKES_I18N_H */
