#ifndef VICE_EXSID_H
#define VICE_EXSID_H

#ifdef HAVE_EXSID
#include "sid/sid-snapshot.h"
#include "types.h"

#define XS_MAXSID 2
#define XS_START_DELAY 40000

bool exsid_open(void);
void exsid_close(void);
void exsid_flush(void);
void exsid_reset(void);
int exsid_read(uint16_t addr, int chipno);
void exsid_store(uint16_t addr, uint8_t val, int chipno);
void exsid_set_chip_model(int chipno, int model);
void exsid_set_machine_parameter(long clock_rate);
void exsid_state_read(int chipno, struct sid_exsid_snapshot_state_s *sid_state);
void exsid_state_write(int chipno, struct sid_exsid_snapshot_state_s *sid_state);
void exsid_restore_registers(void);
bool exsid_enabled(void);
bool exsid_available(void);

#endif /* HAVE_EXSID */
#endif /* VICE_EXSID_H */