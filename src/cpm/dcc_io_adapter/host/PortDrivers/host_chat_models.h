#ifndef Z80SBC_HOST_CHAT_MODELS_H
#define Z80SBC_HOST_CHAT_MODELS_H

#include "io_service.h"

void host_chat_models_init(void);
void host_chat_models_poll(void);
void host_chat_models_close(void);
io_service_error_t host_chat_models_service(const uint8_t *data, size_t length,
                                            io_service_result_t *result);
#endif
