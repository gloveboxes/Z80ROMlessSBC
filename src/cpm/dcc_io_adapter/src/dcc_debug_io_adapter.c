#include "dcc_debug_io_adapter.h"
#include "dcc_debug_terminal_input.h"
#include "sbc_disk.h"

#include "PortDrivers/environment_io.h"
#include "PortDrivers/host_files_io.h"
#include "PortDrivers/host_http_io.h"
#include "PortDrivers/host_chat_models.h"
#include "environment_service.h"
#include "PortDrivers/speaker_io.h"
#include "PortDrivers/utility_io.h"
#include "io_service.h"
#include "PortDrivers/time_io.h"
#include "PortDrivers/weather_io.h"
#include "interrupt_timer.h"
#include "io_ports.h"

#include <stdio.h>
#include <string.h>

/* The native adapter shares the firmware framing, HTTP mailbox and timers.
 * Read-only utility requests use the host utility port drivers. */
static io_service_result_t s_service_result;
static int s_service_result_ready;

void z80_io_service_init(void)
{
    memset(&s_service_result, 0, sizeof(s_service_result));
    s_service_result_ready = 0;
}

const io_service_result_t *z80_io_service_poll(void)
{
    if (!s_service_result_ready)
        return NULL;
    s_service_result_ready = 0;
    return &s_service_result;
}

static io_service_error_t submit_utility(const uint8_t *data, size_t length)
{
    uint8_t operation;
    size_t expected_length;
    size_t response_length;

    if (length == 0)
        return IO_SERVICE_INVALID_LENGTH;
    operation = data[0];
    if (operation > 5)
        return IO_SERVICE_UNKNOWN_OPERATION;
    expected_length =
        operation == IO_UTILITY_SYSTEM_INFO || operation == 2 || operation == 4 ? 2u : 1u;
    if (length != expected_length)
        return IO_SERVICE_INVALID_LENGTH;

    switch (operation)
    {
        case 0:
            response_length = utility_output(
                45, 0, (char *)s_service_result.data,
                sizeof(s_service_result.data));
            break;
        case IO_UTILITY_SYSTEM_INFO:
            if (data[1] == IO_INFO_Z80_CLOCK_MHZ)
                return IO_SERVICE_UNAVAILABLE; /* No physical Z80 clock. */
            if (data[1] > IO_INFO_Z80_CLOCK_MHZ)
                return IO_SERVICE_INVALID_PARAMETER;
            response_length = utility_output(
                48, data[1], (char *)s_service_result.data,
                sizeof(s_service_result.data));
            break;
        case 2:
            if (data[1] != 0xa5)
                return IO_SERVICE_REBOOT_CONFIRMATION;
            return IO_SERVICE_UNAVAILABLE;
        case 3:
            response_length = utility_output(
                70, 0, (char *)s_service_result.data,
                sizeof(s_service_result.data));
            break;
        case 4:
            if (data[1] > 1)
                return IO_SERVICE_INVALID_PARAMETER;
            return IO_SERVICE_UNAVAILABLE;
        case 5:
            return IO_SERVICE_UNAVAILABLE;
        default:
            return IO_SERVICE_UNKNOWN_OPERATION;
    }

    if (response_length == 0)
        return IO_SERVICE_UNAVAILABLE;
    s_service_result.length = response_length;
    s_service_result.has_response = true;
    return IO_SERVICE_OK;
}

io_service_error_t z80_io_service_submit(uint8_t command, const uint8_t *data,
                                        size_t length, uint32_t generation)
{
    memset(&s_service_result, 0, sizeof(s_service_result));
    s_service_result.generation = generation;
    switch (command) {
    case IO_SERVICE_UTILITY:
        s_service_result.error = submit_utility(data, length);
        break;
    case IO_SERVICE_ENVIRONMENT:
        s_service_result.error = z80_environment_service(data, length, &s_service_result);
        break;
    case IO_SERVICE_CHAT:
        s_service_result.error = host_chat_models_service(data, length, &s_service_result);
        break;
    default:
        s_service_result.error = IO_SERVICE_UNAVAILABLE;
        break;
    }
    s_service_result_ready = 1;
    return IO_SERVICE_OK;
}
uint64_t z80_service_micros(void)
{
    return time_monotonic_ms() * 1000;
}
uint64_t z80_service_millis(void) { return time_monotonic_ms(); }

static int s_initialized;

typedef struct adapter_context
{
    dcc_debug_terminal_input_t terminal;
    sbc_disk_context_t disk;
} adapter_context_t;

static adapter_context_t s_context;

static void set_error(char *error, size_t error_size, const char *message)
{
    if (error == NULL || error_size == 0)
        return;
    snprintf(error, error_size, "%s", message);
}

static uint8_t adapter_input(void *context, uint8_t port)
{
    adapter_context_t *adapter = (adapter_context_t *)context;
    host_http_io_poll();
    host_chat_models_poll();
    if ((port >= IO_SERVICE_COMMAND_PORT && port <= IO_SERVICE_RESPONSE_PORT) ||
        port == IO_TIMER_PORT)
        return z80_io_port_in(port);
    if (sbc_disk_handles_port(port))
        return sbc_disk_input(&adapter->disk, port);
    if (port == SPEAKER_IO_PORT)
        return speaker_io_input();
    return io_port_in(port);
}

static void adapter_output(void *context, uint8_t port, uint8_t data)
{
    adapter_context_t *adapter = (adapter_context_t *)context;
    host_http_io_poll();
    host_chat_models_poll();
    if ((port >= IO_SERVICE_COMMAND_PORT && port <= IO_SERVICE_RESPONSE_PORT) ||
        port == IO_TIMER_PORT) {
        z80_io_port_out(port, data);
        return;
    }
    if (sbc_disk_handles_port(port))
        sbc_disk_output(&adapter->disk, port, data);
    else if (port == SPEAKER_IO_PORT)
        speaker_io_output(data);
    else
        io_port_out(port, data);
}

static size_t adapter_terminal_input(
    void *context, const uint8_t *input, size_t input_size,
    uint8_t *output, size_t output_size, uint64_t now_ms)
{
    adapter_context_t *adapter = (adapter_context_t *)context;
    return dcc_debug_terminal_input_process(
        &adapter->terminal, input, input_size, output, output_size, now_ms);
}

static size_t adapter_terminal_poll(
    void *context, uint8_t *output, size_t output_size, uint64_t now_ms)
{
    adapter_context_t *adapter = (adapter_context_t *)context;
    host_http_io_poll();
    host_chat_models_poll();
    return dcc_debug_terminal_input_poll(
        &adapter->terminal, output, output_size, now_ms);
}

static void adapter_close(void *context)
{
    (void)context;
    if (!s_initialized)
        return;
    interrupt_timer_close();
    speaker_io_close();
    weather_io_close();
    host_chat_models_close();
    host_http_io_close();
    host_files_close();
    environment_io_close();
    sbc_disk_close(&s_context.disk);
    s_initialized = 0;
}

int dcc_debug_io_adapter_init(const dcc_debug_io_adapter_config_t *config,
                              dcc_debug_io_adapter_t *adapter,
                              char *error, size_t error_size)
{
    if (config == NULL || adapter == NULL)
    {
        set_error(error, error_size, "config and adapter are required");
        return 0;
    }
    if (config->abi_version != DCC_DEBUG_IO_ADAPTER_ABI_VERSION ||
        config->struct_size < sizeof(*config) ||
        config->host.abi_version != DCC_DEBUG_IO_ADAPTER_ABI_VERSION ||
        config->host.struct_size < sizeof(config->host))
    {
        set_error(error, error_size, "unsupported I/O adapter ABI version");
        return 0;
    }
    if (config->host.register_interrupt == NULL ||
        config->host.raise_interrupt == NULL ||
        config->host.clear_interrupt == NULL)
    {
        set_error(error, error_size, "interrupt host services are required");
        return 0;
    }
    if (s_initialized)
    {
        set_error(error, error_size, "adapter is already initialized");
        return 0;
    }
    if (!interrupt_timer_init(&config->host))
    {
        set_error(error, error_size, "cannot register interrupt timer");
        return 0;
    }

    if (!sbc_disk_init(&s_context.disk, config->environment_file,
                       error, error_size))
    {
        interrupt_timer_close();
        return 0;
    }
    dcc_debug_terminal_input_init(&s_context.terminal);
    host_files_init(config->files_root ? config->files_root : ".");
    environment_io_init(config->environment_file);
    z80_io_ports_init();
    host_http_io_init();
    host_chat_models_init();
    weather_io_init();
    speaker_io_init(SPEAKER_IO_CLOCK_AUDIO);
    time_reset();
    s_initialized = 1;

    memset(adapter, 0, sizeof(*adapter));
    adapter->abi_version = DCC_DEBUG_IO_ADAPTER_ABI_VERSION;
    adapter->struct_size = sizeof(*adapter);
    adapter->context = &s_context;
    adapter->input = adapter_input;
    adapter->output = adapter_output;
    adapter->close = adapter_close;
    adapter->terminal_input = adapter_terminal_input;
    adapter->terminal_poll = adapter_terminal_poll;
    if (error != NULL && error_size != 0)
        error[0] = '\0';
    return 1;
}
