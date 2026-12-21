#ifndef ECLIPSE_DS_MAP_EXPORT_H
#define ECLIPSE_DS_MAP_EXPORT_H

class TApplication;
struct EclipseDsSnapshotRaw;

void eclipse_ds_export_stage_map_and_pins(TApplication* app, struct EclipseDsSnapshotRaw* raw);

#endif  /* ECLIPSE_DS_MAP_EXPORT_H */
