#ifndef ECLIPSE_DS_FILE_SELECT_EXPORT_H
#define ECLIPSE_DS_FILE_SELECT_EXPORT_H

#include "eclipse_ds/bridge_c.h"

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Exports live 3-slot save summaries from the active memory card directory
 * ($SMS_SAVE_DIR, else $XDG_DATA_HOME/sms-port/card-a, else ~/.local/share/sms-port/card-a)
 * into outSlots (expects at least ECLIPSE_DS_SAVE_SLOTS entries).
 * Uses file mtime/size caching so repeated per-frame calls on File Select incur minimal I/O.
 * Returns 1 if a valid Eclipse save file was loaded, 0 otherwise. */
int eclipse_ds_export_file_select_slots(struct EclipseDsSaveSlotRaw* outSlots, size_t count);

/* Clears cached card stat/slots (useful in tests or after save import). */
void eclipse_ds_reset_file_select_cache(void);

#ifdef __cplusplus
}
#endif

#endif  /* ECLIPSE_DS_FILE_SELECT_EXPORT_H */
