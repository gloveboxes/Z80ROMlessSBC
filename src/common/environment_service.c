#include "environment_service.h"
#include "../cpm/dcc_io_adapter/host/PortDrivers/environment_io.h"
#include <string.h>

static io_service_error_t env_status(uint8_t status) {
  switch (status) {
  case 0: return IO_SERVICE_OK;
  case 255: return IO_SERVICE_STORAGE_OPEN;
  case 254: return IO_SERVICE_STORAGE_READ;
  case 253: return IO_SERVICE_STORAGE_WRITE;
  case 252: return IO_SERVICE_CAPACITY;
  case 251: return IO_SERVICE_NOT_FOUND;
  default: return IO_SERVICE_UNAVAILABLE;
  }
}

/* Check the persistent store read status without reloading it. */
io_service_error_t z80_environment_load_error(void) {
  return env_status((uint8_t)environment_io_load_status());
}

io_service_error_t z80_environment_service(const uint8_t *data, size_t length,
                                           io_service_result_t *result) {
  if (!length)
    return IO_SERVICE_INVALID_LENGTH;
  uint8_t operation = data[0];
  bool has_key = operation == 2 || operation == 3 ||
                 operation == 4 || operation == 8;
  size_t key_length = 0;
  size_t value_length = 0;
  if (operation > 9)
    return IO_SERVICE_UNKNOWN_OPERATION;
  if (has_key) {
    if (length < 2)
      return IO_SERVICE_INVALID_LENGTH;
    key_length = data[1];
    if (key_length == 0 || key_length > 16)
      return IO_SERVICE_INVALID_PARAMETER;
    if (length < 2 + key_length)
      return IO_SERVICE_INVALID_LENGTH;
    if (memchr(data + 2, 0, key_length))
      return IO_SERVICE_INVALID_PARAMETER;
    if (operation == 3) {
      if (length < 4 + key_length)
        return IO_SERVICE_INVALID_LENGTH;
      value_length = data[2 + key_length] |
                     ((uint16_t)data[3 + key_length] << 8);
      if (value_length > 255)
        return IO_SERVICE_INVALID_PARAMETER;
      if (length != 4 + key_length + value_length)
        return IO_SERVICE_INVALID_LENGTH;
      if (memchr(data + 4 + key_length, 0, value_length))
        return IO_SERVICE_INVALID_PARAMETER;
    } else if (length != 2 + key_length) {
      return IO_SERVICE_INVALID_LENGTH;
    }
  } else if (operation == 9) {
    if (length > 512)
      return IO_SERVICE_INVALID_LENGTH;
    if (memchr(data + 1, 0, length - 1))
      return IO_SERVICE_INVALID_PARAMETER;
  } else if (length != 1) {
    return IO_SERVICE_INVALID_LENGTH;
  }

  io_service_error_t error = z80_environment_load_error();
  if (error != IO_SERVICE_OK)
    return error;
  environment_output(ENVIRONMENT_PORT_COMMAND, 0, NULL, 0);
  if (has_key) {
    for (size_t i = 0; i < key_length; ++i)
      environment_output(ENVIRONMENT_PORT_DATA, data[2 + i], NULL, 0);
    environment_output(ENVIRONMENT_PORT_DATA, 0, NULL, 0);
    if (operation == 3)
      for (size_t i = 0; i < value_length; ++i)
        environment_output(ENVIRONMENT_PORT_DATA,
                           data[4 + key_length + i], NULL, 0);
  } else if (operation == 9) {
    for (size_t i = 1; i < length; ++i)
      environment_output(ENVIRONMENT_PORT_DATA, data[i], NULL, 0);
  }
  result->length = environment_output(ENVIRONMENT_PORT_COMMAND, operation,
                                     (char *)result->data, sizeof(result->data));
  result->has_response =
      operation == 2 || operation == 5 || operation == 6 || operation == 9;
  return env_status(environment_input(ENVIRONMENT_PORT_COMMAND));
}

