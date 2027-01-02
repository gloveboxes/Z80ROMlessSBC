#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Compile the SDK with its banked C code against the bio_* primitives below. */
#define DXSVC_BANK_TEST
#include "../../../Apps/COMMON/DXSVC.C"
#include "../../../Apps/COMMON/tests/SVCCORE.C"

/* The transport never touches a port. */
int inp(unsigned port) { (void)port; assert(0); return 0; }
void outp(unsigned port, unsigned value) { (void)port; (void)value; assert(0); }

#define TEST_FRAME 0xC800
#define TEST_EXPORTS 0xE300
#define TEST_ORIGIN 0x0100

static unsigned char bank[65536];
static unsigned int extent_live, calls, cleanup_calls, allocations, frees;
static unsigned int signature_reads, module_loaded, mock_generation, mock_epoch = 1;
static unsigned int mock_status, load_status, queries;
static int fail_read, fail_write, fail_free, fail_load_reply, fail_query, invoking;

unsigned int bio_pool_resets;

/* The SDK reset adapter counts every reset the resident allocator accepts. */
static void sdk_reset(void)
{
    ++mock_epoch;
    ++bio_pool_resets;
}

static void set_word(unsigned char *p, unsigned int offset, unsigned int value)
{
    p[offset] = (unsigned char)value;
    p[offset + 1] = (unsigned char)(value >> 8);
}

unsigned int bio_last_error(void) { return mock_status; }

int bio_query(bio_info_t *info)
{
    memset(info, 0, sizeof(*info));
    info->bytes = 48;
    info->revision = 1;
    info->abi = BIO_ABI;
    info->library_request = 0xDF20;
    info->library_request_bytes = 32;
    info->image_origin = TEST_ORIGIN;
    info->frame_bytes = LIB_FRAME_MAX;
    info->signature_bytes = LIB_SIGNATURE_MAX;
    info->export_count = 8;
    mock_status = 0;
    return 1;
}

unsigned int bio_alloc(unsigned int bytes)
{
    assert(!extent_live && bytes == LIB_FRAME_MAX + 16);
    ++allocations;
    extent_live = 1;
    mock_status = 0;
    return TEST_FRAME;
}

int bio_free(unsigned int handle)
{
    assert(handle == TEST_FRAME && extent_live);
    if (fail_free)
    {
        mock_status = BIO_IO;
        return 0;
    }
    ++frees;
    extent_live = 0;
    mock_status = 0;
    return 1;
}

int bio_read(unsigned int address, void *target, unsigned int bytes)
{
    assert(address + bytes <= sizeof(bank) && !(bytes & 15));
    if (address < TEST_ORIGIN + 64)
        ++signature_reads;
    if (fail_read && address == TEST_FRAME)
        return 0;
    memcpy(target, bank + address, bytes);
    return 1;
}

int bio_write(unsigned int address, const void *source, unsigned int bytes)
{
    assert(address + bytes <= sizeof(bank) && !(bytes & 15));
    if (fail_write && address == TEST_FRAME)
        return 0;
    if (address == TEST_FRAME && module_loaded)
    {
        const unsigned char *frame = source;
        unsigned int i, length = lib_word_at(frame);
        assert(bytes == ((length + 17U) & 0xFFF0U));
        for (i = length + 2; i < bytes; ++i)
            assert(frame[i] == 0);
    }
    memcpy(bank + address, source, bytes);
    return 1;
}

static void descriptor(unsigned char *p)
{
    set_word(p, 8, mock_generation);
    set_word(p, 16, module_loaded);
    set_word(p, 18, 2);
    set_word(p, 20, 12);
    set_word(p, 22, 64);
    set_word(p, 24, TEST_EXPORTS);
    set_word(p, 26, TEST_ORIGIN);
    set_word(p, 28, 0xC000);
    set_word(p, 30, mock_epoch);
}

int bio_control_library(unsigned int address, void *buffer)
{
    unsigned char *p = buffer, *frame = bank + TEST_FRAME;
    unsigned int action = lib_word_at(p + 4), index, length;
    assert(address == 0xDF20 && lib_word_at(p) == 32 && lib_word_at(p + 2) == 1);
    mock_status = 0;
    if (action == BIO_LIBRARY_LOAD)
    {
        assert(lib_word_at(p + 12) == TEST_FRAME && extent_live);
        module_loaded = 1;
        ++mock_generation;
        memset(bank + TEST_EXPORTS, 0, 96);
        memcpy(bank + TEST_EXPORTS, "ADD", 3);
        bank[TEST_EXPORTS + 10] = 8;
        memcpy(bank + TEST_EXPORTS + 12, "ONUNLOAD", 8);
        bank[TEST_EXPORTS + 20] = 16;
        bank[TEST_EXPORTS + 22] = 32;
        memcpy(bank + TEST_ORIGIN + 8, "u16(u16)", 9);
        memcpy(bank + TEST_ORIGIN + 32, "u16()", 6);
        mock_status = fail_load_reply ? BIO_IO : load_status;
        if (load_status)
            module_loaded = 0;
        descriptor(p);
    }
    else if (action == BIO_LIBRARY_INVALIDATE)
    {
        module_loaded = 0;
        ++mock_generation;
        descriptor(p);
    }
    else if (action == BIO_LIBRARY_QUERY)
    {
        ++queries;
        if (fail_query)
            mock_status = BIO_IO;
        else
            descriptor(p);
    }
    else
    {
        /* CALL is submitted without a read-back; see bio_invoke_library. */
        assert(action == BIO_LIBRARY_INVOKE && invoking && module_loaded && extent_live);
        assert(lib_word_at(p + 12) == TEST_FRAME);
        index = lib_word_at(p + 10);
        length = lib_word_at(frame);
        /* Resident dispatch rejects a stale generation or epoch itself. */
        if (lib_word_at(p + 8) != mock_generation || lib_word_at(p + 30) != mock_epoch)
        {
            set_word(p, 6, BIO_STALE);
            mock_status = BIO_STALE;
            return 0;
        }
        set_word(bank, LIB_TOKEN_ADDRESS, lib_word_at(p + 14));
        ++calls;
        if (index == 1)
        {
            assert(length == 2);
            ++cleanup_calls;
            set_word(frame, 2, 1);
        }
        else if (length != 4)
            mock_status = BIO_DISPATCH;
        else
        {
            assert(index == 0);
            set_word(frame, 2, frame[4] + 7);
        }
    }
    set_word(p, 6, mock_status);
    return mock_status == 0;
}

/* The resident service updates its own copy; the caller's record is not
 * read back, so only the status reaches the caller. */
int bio_invoke_library(unsigned int address, void *buffer)
{
    unsigned char resident[BIO_LIBRARY_REQUEST_BYTES];
    int result;
    memcpy(resident, buffer, sizeof(resident));
    invoking = 1;
    result = bio_control_library(address, resident);
    invoking = 0;
    return result;
}

int main(void)
{
    unsigned char frame[4] = {0xA5, 0xA5, 5, 0}, maximum_frame[256];
    char name[9], signature[256];
    unsigned int before, before_reads, before_allocations, before_frees, i;
    unsigned int before_queries;
    lib_binding_t binding = {0, 0};
    unsigned int statuses[] = {BIO_FORMAT, BIO_IO};
    unsigned int errors[] = {LIB_FORMAT, LIB_IO};

    fail_load_reply = 1;
    assert(!lib_open("DATA.LIB") && lib_last_error() == LIB_IO &&
           !module_loaded && !extent_live);
    fail_load_reply = 0;
    for (i = 0; i < 2; ++i)
    {
        load_status = statuses[i];
        assert(!lib_open("DATA.LIB") && lib_last_error() == errors[i] &&
               !module_loaded && !extent_live);
    }
    load_status = 0;
    fail_write = 1;
    assert(!lib_open("DATA.LIB") && lib_last_error() == LIB_IO && !extent_live);
    fail_write = 0;
    assert(!lib_open("../BAD.LIB") && lib_last_error() == LIB_ARGUMENT);
    assert(lib_open("B:DATA.LIB") && lib_last_error() == LIB_OK && extent_live);
    assert(lib_export_count() == 2 && lib_export_name(0, name) && !strcmp(name, "ADD"));
    assert(lib_export_signature(0, signature, sizeof(signature)) && !strcmp(signature, "u16(u16)"));
    memset(maximum_frame, 0xA5, sizeof(maximum_frame));
    assert(!lib_call("ADD", "u16(u16)", maximum_frame, sizeof(maximum_frame)) &&
           lib_last_error() == LIB_DISPATCH && extent_live);
    for (i = 0; i < sizeof(maximum_frame); ++i)
        assert(maximum_frame[i] == 0xA5);
    assert(!lib_export_signature(0, signature, 3) && lib_last_error() == LIB_BOUNDS);
    before = calls;
    assert(!lib_call("ADD", "i16(i16)", frame, sizeof(frame)) &&
           lib_last_error() == LIB_SIGNATURE && calls == before);
    assert(!lib_call("UNKNOWN", "u16(u16)", frame, sizeof(frame)) &&
           lib_last_error() == LIB_ARGUMENT && calls == before);
    assert(!lib_call("ADD", "u16(u16)", frame, 257) &&
           lib_last_error() == LIB_BOUNDS && calls == before);
    assert(!lib_call("ADD", "u16(u16)", frame, 1) &&
           lib_last_error() == LIB_DISPATCH && frame[0] == 0xA5);
    fail_write = 1;
    assert(!lib_call("ADD", "u16(u16)", frame, sizeof(frame)) &&
           lib_last_error() == LIB_IO && frame[0] == 0xA5);
    fail_write = 0;
    fail_read = 1;
    assert(!lib_call("ADD", "u16(u16)", frame, sizeof(frame)) &&
           lib_last_error() == LIB_IO && frame[0] == 0xA5);
    fail_read = 0;
    assert(lib_call_bound(&binding, "ADD", "u16(u16)", frame, sizeof(frame)));
    before_reads = signature_reads;
    before_allocations = allocations;
    before_frees = frees;
    before_queries = queries;
    /* Steady-state calls stay in bank 0 until the frame is written. */
    fail_query = 1;
    for (i = 0; i < 20; ++i)
        assert(lib_call_bound(&binding, "ADD", "u16(u16)", frame, sizeof(frame)) &&
               lib_last_error() == LIB_OK && frame[0] == 12);
    assert(signature_reads == before_reads && allocations == before_allocations &&
           frees == before_frees && queries == before_queries);
    assert(lib_word_at(bank + LIB_TOKEN_ADDRESS) == lib_serial);
    assert(!lib_check() && lib_last_error() == LIB_IO && queries == before_queries + 1 && extent_live);
    fail_query = 0;
    assert(lib_check() && lib_last_error() == LIB_OK);
    fail_free = 1;
    assert(!lib_close() && lib_last_error() == LIB_CLEANUP && extent_live && !module_loaded);
    fail_free = 0;
    assert(lib_close() && lib_last_error() == LIB_OK && !extent_live);
    assert(lib_open("DATA"));
    before_reads = signature_reads;
    assert(lib_call_bound(&binding, "ADD", "u16(u16)", frame, sizeof(frame)));
    assert(signature_reads == before_reads + 1 && binding.generation == mock_generation);
    before_frees = frees;
    before = calls;
    /* An SDK pool reset gives the frame's address to another owner: nothing
     * may be written or freed there, by either kind of call or by close. */
    sdk_reset();
    memset(bank + TEST_FRAME, 0x5A, 512);
    assert(!lib_call("ADD", "u16(u16)", frame, sizeof(frame)) &&
           lib_last_error() == LIB_STALE && !lib_workspace);
    assert(!lib_call_bound(&binding, "ADD", "u16(u16)", frame, sizeof(frame)) &&
           lib_last_error() == LIB_STALE);
    assert(!lib_close() && lib_last_error() == LIB_STALE && frees == before_frees && calls == before);
    for (i = 0; i < 512; ++i)
        assert(bank[TEST_FRAME + i] == 0x5A);
    extent_live = 0;
    /* Reopening records the current reset count. */
    assert(lib_open("DATA") && lib_call("ADD", "u16(u16)", frame, sizeof(frame)));
    assert(lib_close() && lib_last_error() == LIB_OK && !extent_live);
    assert(lib_open("DATA"));
    /* A reset that bypasses the SDK is still refused by resident dispatch. */
    before = calls;
    before_frees = frees;
    ++mock_epoch;
    assert(!lib_call("ADD", "u16(u16)", frame, sizeof(frame)) &&
           lib_last_error() == LIB_STALE && calls == before);
    assert(!lib_close() && lib_last_error() == LIB_STALE && frees == before_frees && !lib_workspace);
    extent_live = 0;
    assert(lib_open("DATA"));
    before = calls;
    ++mock_generation;
    assert(!lib_call("ADD", "u16(u16)", frame, sizeof(frame)) &&
           lib_last_error() == LIB_STALE && calls == before);
    assert(!lib_close() && lib_last_error() == LIB_STALE && !extent_live && module_loaded);
    module_loaded = 0;
    assert(lib_open("DATA"));
    lib_serial = 65534;
    before = calls;
    assert(!lib_call("ADD", "u16(u16)", frame, sizeof(frame)) &&
           lib_last_error() == LIB_EXHAUSTED && calls == before);
    assert(lib_close() && lib_last_error() == LIB_OK && lib_serial == 65535 && !extent_live && !lib_export_count());
    assert(cleanup_calls > 0);
    assert(!lib_call("ADD", "u16(u16)", frame, sizeof(frame)) && lib_last_error() == LIB_ARGUMENT);
    assert(lib_open("DATA") &&
           !lib_call("ADD", "u16(u16)", frame, sizeof(frame)) &&
           lib_last_error() == LIB_EXHAUSTED && lib_serial == 65535);
    assert(!lib_close() && lib_last_error() == LIB_EXHAUSTED && !extent_live);
    puts("PASS: typed transport, reusable frames, cached bindings, generations and cleanup");
    return 0;
}
