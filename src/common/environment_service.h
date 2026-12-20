#ifndef Z80SBC_ENVIRONMENT_SERVICE_H
#define Z80SBC_ENVIRONMENT_SERVICE_H

#include "io_service.h"

io_service_error_t z80_environment_load_error(void);
io_service_error_t z80_environment_service(const uint8_t *data, size_t length,
                                           io_service_result_t *result);

#endif
