#include "codboz_crossplay.h"
#include "s3e_host_internal.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

#if defined(NDEBUG)
#error "codboz_crossplay_test requires assertions"
#endif

enum {
    IMAGE_BASE = 0x60000000,
    IMAGE_SIZE = 0x430000,
    DEMONWARE_CONNECTION_OFFSET = 0x42c178,

    SET_HOST_ADDRESS_OFFSET = 0x010a64,
    SERIALIZE_ENDPOINT_OFFSET = 0x0cdedc,
    SERIALIZE_COMMON_ADDRESS_OFFSET = 0x00a80c,
    READ_ENDPOINT_OFFSET = 0x0cb638,
    WRITE_ENDPOINT_OFFSET = 0x0cb9b6,
    READ_BUFFER_OFFSET = 0x0cb5d0,

    DESERIALIZE_ROOM_SLOT_OFFSET = 0x3deb78,
    DESERIALIZE_ROOM_OFFSET = 0x01a116,
    ROOMS_LISTED_SLOT_OFFSET = 0x3deeac,
    ROOMS_LISTED_OFFSET = 0x018f04,
    SERIALIZE_VOICE_EVENT_SLOT_OFFSET = 0x3f9158,
    SERIALIZE_VOICE_EVENT_OFFSET = 0x17f980,
    READ_UINT_VECTOR_SLOT_OFFSET = 0x3f0318,
    READ_UINT_VECTOR_OFFSET = 0x0b29a4,
    READ_BOOL_VECTOR_SLOT_OFFSET = 0x3f4338,
    READ_BOOL_VECTOR_OFFSET = 0x0b2c28,

    ROOM_SIZE = 0x160,
    ROOM_ADDRESS_OFFSET = 0x0c,
    ROOM_ADDRESS_SIZE_OFFSET = 0x10c,
    ROOM_LABEL_OFFSET = 0x11c,
    ANDROID_HOST_ADDRESS_SIZE = 0x25,
    IOS_HOST_ADDRESS_SIZE = 0x73,

    ENDPOINT_SIZE = 0x108,
    ENDPOINT_TYPE_OFFSET = 0x104,
};

struct network_buffer {
    void *vtable;
    uint32_t readable;
    uint32_t capacity;
    uint32_t writable;
    uint8_t *base;
    uint32_t owns_base;
    uint8_t *read_cursor;
    uint8_t *write_cursor;
    uint8_t is_writing;
};

static const struct {
    uint32_t offset;
    uint8_t code[8];
} functions[] = {
    {SET_HOST_ADDRESS_OFFSET, {0x38, 0xb5, 0x05, 0x46, 0x0c, 0x68, 0x00, 0xf1}},
    {SERIALIZE_ENDPOINT_OFFSET, {0x90, 0xf8, 0x20, 0x30, 0x0b, 0xb1, 0xfd, 0xf7}},
    {SERIALIZE_COMMON_ADDRESS_OFFSET, {0xf0, 0xb5, 0x87, 0xb0, 0x04, 0xaf, 0x06, 0x46}},
    {READ_ENDPOINT_OFFSET, {0x2d, 0xe9, 0xf0, 0x47, 0x04, 0x46, 0x43, 0x68}},
    {WRITE_ENDPOINT_OFFSET, {0xf8, 0xb5, 0x04, 0x46, 0xd1, 0xf8, 0x04, 0x61}},
    {READ_BUFFER_OFFSET, {0x38, 0xb5, 0x04, 0x46, 0x43, 0x68, 0x15, 0x46}},
    {DESERIALIZE_ROOM_OFFSET, {0xf7, 0xb5, 0x01, 0xae, 0x04, 0x46, 0x0d, 0x46}},
    {ROOMS_LISTED_OFFSET, {0x2d, 0xe9, 0xf0, 0x4f, 0x81, 0x46, 0x4a, 0x48}},
    {SERIALIZE_VOICE_EVENT_OFFSET, {0x38, 0xb5, 0x0d, 0x46, 0x04, 0x46, 0x3d, 0xf0}},
    {READ_UINT_VECTOR_OFFSET, {0x2d, 0xe9, 0xf7, 0x43, 0x81, 0x46, 0x17, 0x46}},
    {READ_BOOL_VECTOR_OFFSET, {0x2d, 0xe9, 0xf7, 0x43, 0x80, 0x46, 0x89, 0x46}},
};
static const struct {
    uint32_t slot;
    uint32_t function;
} slots[] = {
    {DESERIALIZE_ROOM_SLOT_OFFSET, DESERIALIZE_ROOM_OFFSET},
    {ROOMS_LISTED_SLOT_OFFSET, ROOMS_LISTED_OFFSET},
    {SERIALIZE_VOICE_EVENT_SLOT_OFFSET, SERIALIZE_VOICE_EVENT_OFFSET},
    {READ_UINT_VECTOR_SLOT_OFFSET, READ_UINT_VECTOR_OFFSET},
    {READ_BOOL_VECTOR_SLOT_OFFSET, READ_BOOL_VECTOR_OFFSET},
};

/* 192.168.1.20:50117 and 203.0.113.7:3074, as Android stores them. */
static const uint8_t private_address[] = {20, 1, 168, 192, 0xc5, 0xc3};
static const uint8_t public_address[] = {7, 113, 0, 203, 0x02, 0x0c};

static uint8_t g_android_address[ANDROID_HOST_ADDRESS_SIZE];
static uint8_t g_received_address[IOS_HOST_ADDRESS_SIZE];
static uint32_t g_received_size;
static int32_t g_received_result;
static uint32_t g_listed_labels[8];
static uint32_t g_listed_count;
static uint8_t g_written_endpoint[ENDPOINT_SIZE];
static uint8_t g_read_type;
static uint32_t g_voice_calls;
static uint32_t g_vector_calls;

static uint32_t read32(const void *address) {
    uint32_t value;
    memcpy(&value, address, sizeof(value));
    return value;
}

static void write32(void *address, uint32_t value) {
    memcpy(address, &value, sizeof(value));
}

static uint32_t pointer32(const void *pointer) {
    return (uint32_t)(uintptr_t)pointer;
}

static S3E_SOFTFP int32_t serialize_common_address_stub(void *common_address, uint8_t *output) {
    assert(common_address == g_android_address);
    memcpy(output, g_android_address, sizeof(g_android_address));
    return 1;
}

static S3E_SOFTFP int32_t deserialize_room_stub(uint8_t *room, void *reader) {
    assert(reader == &g_received_size);
    memset(room, 0xee, ROOM_SIZE);
    memcpy(room + ROOM_ADDRESS_OFFSET, g_received_address, g_received_size);
    write32(room + ROOM_ADDRESS_SIZE_OFFSET, g_received_size);
    return g_received_result;
}

static S3E_SOFTFP int32_t rooms_listed_stub(uint8_t *command) {
    const uint8_t *results = (const uint8_t *)(uintptr_t)read32(command + 0x3c);
    const uint8_t *rooms = (const uint8_t *)(uintptr_t)read32(results + 0x1c);
    g_listed_count = read32(results + 0x24);
    for (uint32_t i = 0; i < g_listed_count; ++i) {
        g_listed_labels[i] = read32(rooms + i * ROOM_SIZE + ROOM_LABEL_OFFSET);
    }
    return 0x55;
}

static S3E_SOFTFP int32_t read_endpoint_stub(struct network_buffer *buffer, uint8_t *endpoint) {
    (void)endpoint;
    g_read_type = *buffer->read_cursor;
    return 1;
}

static S3E_SOFTFP int32_t write_endpoint_stub(struct network_buffer *buffer, uint8_t *endpoint) {
    (void)buffer;
    memcpy(g_written_endpoint, endpoint, sizeof(g_written_endpoint));
    return 1;
}

static S3E_SOFTFP int32_t read_buffer_stub(struct network_buffer *buffer, void *output,
                                           uint32_t size) {
    assert(buffer->readable >= size);
    memcpy(output, buffer->read_cursor, size);
    buffer->read_cursor += size;
    buffer->readable -= size;
    buffer->writable += size;
    return 1;
}

static S3E_SOFTFP int32_t serialize_voice_event_stub(void *event, struct network_buffer *buffer) {
    assert(event && buffer);
    ++g_voice_calls;
    return 1;
}

static S3E_SOFTFP int32_t read_vector_stub(const void *property, void *vectors,
                                           struct network_buffer *buffer) {
    assert(property && vectors == &g_vector_calls && buffer);
    ++g_vector_calls;
    return 1;
}

static void redirect(uint8_t *base, uint32_t offset, uintptr_t target) {
    static const uint8_t load_and_jump[] = {0xdf, 0xf8, 0x04, 0xc0, 0x60, 0x47, 0x00, 0xbf};
    const size_t size = offset & 2 ? sizeof(load_and_jump) - 2 : sizeof(load_and_jump);
    memcpy(base + offset, load_and_jump, size);
    write32(base + offset + size, (uint32_t)target);
    __builtin___clear_cache((char *)base + offset, (char *)base + offset + size + sizeof(uint32_t));
}

static void initialize_image(uint8_t *base) {
    memset(base, 0, IMAGE_SIZE);
    for (size_t i = 0; i < sizeof(functions) / sizeof(functions[0]); ++i) {
        memcpy(base + functions[i].offset, functions[i].code, sizeof(functions[i].code));
    }
    for (size_t i = 0; i < sizeof(slots) / sizeof(slots[0]); ++i) {
        write32(base + slots[i].slot, pointer32(base) + slots[i].function + 1);
    }
}

static void test_unknown_images_are_rejected(uint8_t *base) {
    struct s3e_loaded_image loaded = {.base = base, .map_size = IMAGE_SIZE};
    assert(!codboz_install_crossplay(NULL));

    static uint8_t original[IMAGE_SIZE];
    for (size_t i = 0; i < sizeof(functions) / sizeof(functions[0]); ++i) {
        initialize_image(base);
        base[functions[i].offset] ^= 0xff;
        memcpy(original, base, IMAGE_SIZE);
        assert(!codboz_install_crossplay(&loaded));
        assert(memcmp(base, original, IMAGE_SIZE) == 0);
    }
    for (size_t i = 0; i < sizeof(slots) / sizeof(slots[0]); ++i) {
        initialize_image(base);
        base[slots[i].slot] ^= 0xff;
        memcpy(original, base, IMAGE_SIZE);
        assert(!codboz_install_crossplay(&loaded));
        assert(memcmp(base, original, IMAGE_SIZE) == 0);
    }

    initialize_image(base);
    loaded.map_size = DEMONWARE_CONNECTION_OFFSET + sizeof(uint32_t) - 1;
    assert(!codboz_install_crossplay(&loaded));
    loaded.map_size = 0;
    assert(!codboz_install_crossplay(&loaded));
}

static void install(uint8_t *base) {
    struct s3e_loaded_image loaded = {.base = base, .map_size = IMAGE_SIZE};
    initialize_image(base);
    assert(codboz_install_crossplay(&loaded));
    redirect(base, SERIALIZE_COMMON_ADDRESS_OFFSET, (uintptr_t)serialize_common_address_stub);
    redirect(base, READ_ENDPOINT_OFFSET, (uintptr_t)read_endpoint_stub);
    redirect(base, WRITE_ENDPOINT_OFFSET, (uintptr_t)write_endpoint_stub);
    redirect(base, READ_BUFFER_OFFSET, (uintptr_t)read_buffer_stub);
    redirect(base, DESERIALIZE_ROOM_OFFSET, (uintptr_t)deserialize_room_stub);
    redirect(base, ROOMS_LISTED_OFFSET, (uintptr_t)rooms_listed_stub);
    redirect(base, SERIALIZE_VOICE_EVENT_OFFSET, (uintptr_t)serialize_voice_event_stub);
    redirect(base, READ_UINT_VECTOR_OFFSET, (uintptr_t)read_vector_stub);
    redirect(base, READ_BOOL_VECTOR_OFFSET, (uintptr_t)read_vector_stub);
}

static void set_online(uint8_t *base, bool online) {
    write32(base + DEMONWARE_CONNECTION_OFFSET, online ? pointer32(base) : 0);
}

static void write_ios_address(uint8_t *output, const uint8_t *android_address) {
    memset(output, 0, 0x13);
    output[0] = 1;
    memcpy(output + 1, android_address, 4);
    memcpy(output + 0x11, android_address + 4, 2);
}

static void test_published_address_is_readable_everywhere(uint8_t *base) {
    typedef void(S3E_SOFTFP * set_host_address_fn)(uint8_t *room, void *const *common_address);
    set_host_address_fn set_host_address =
        (set_host_address_fn)(uintptr_t)(pointer32(base) + SET_HOST_ADDRESS_OFFSET + 1);

    memset(g_android_address, 0, sizeof(g_android_address));
    memcpy(g_android_address, private_address, sizeof(private_address));
    memcpy(g_android_address + 0x1e, public_address, sizeof(public_address));
    g_android_address[0x24] = 2;

    uint8_t room[ROOM_SIZE];
    memset(room, 0xee, sizeof(room));
    void *common_address = g_android_address;
    set_host_address(room, &common_address);
    const uint8_t *address = room + ROOM_ADDRESS_OFFSET;
    assert(read32(room + ROOM_ADDRESS_SIZE_OFFSET) == IOS_HOST_ADDRESS_SIZE);

    assert(memcmp(address, g_android_address, sizeof(g_android_address)) == 0);
    assert(memcmp(address + 0x40, "BZV1", 4) == 0);
    assert(memcmp(address + 0x44, private_address, sizeof(private_address)) == 0);
    uint8_t ios_public_address[0x13];
    write_ios_address(ios_public_address, public_address);
    assert(memcmp(address + 0x5f, ios_public_address, sizeof(ios_public_address)) == 0);
    assert(address[0x72] == 2);

    assert(room[ROOM_ADDRESS_OFFSET - 1] == 0xee && room[ROOM_ADDRESS_OFFSET + 0xff] == 0xee);
    assert(room[ROOM_ADDRESS_SIZE_OFFSET + 4] == 0xee);

    common_address = NULL;
    set_host_address(room, &common_address);
    assert(read32(room + ROOM_ADDRESS_SIZE_OFFSET) == 0);
}

static void receive_room(uint8_t *base, uint8_t *room) {
    typedef int32_t(S3E_SOFTFP * deserialize_room_fn)(uint8_t *room, void *reader);
    deserialize_room_fn deserialize_room =
        (deserialize_room_fn)(uintptr_t)read32(base + DESERIALIZE_ROOM_SLOT_OFFSET);
    assert(deserialize_room(room, &g_received_size) == g_received_result);
}

static void test_received_addresses_are_converted(uint8_t *base) {
    uint8_t room[ROOM_SIZE];
    const uint8_t *address = room + ROOM_ADDRESS_OFFSET;
    const uint8_t *address_size = room + ROOM_ADDRESS_SIZE_OFFSET;

    g_received_result = 1;
    g_received_size = IOS_HOST_ADDRESS_SIZE;
    memset(g_received_address, 0, sizeof(g_received_address));
    write_ios_address(g_received_address, private_address);
    write_ios_address(g_received_address + 0x5f, public_address);
    g_received_address[0x72] = 2;
    receive_room(base, room);
    assert(read32(address_size) == ANDROID_HOST_ADDRESS_SIZE);
    assert(memcmp(address, g_android_address, sizeof(g_android_address)) == 0);

    /* The marker wins over the private address at the start, whatever its format is. */
    memset(g_received_address, 0xaa, 0x13);
    memcpy(g_received_address + 0x40, "BZV1", 4);
    memcpy(g_received_address + 0x44, private_address, sizeof(private_address));
    receive_room(base, room);
    assert(memcmp(address, g_android_address, sizeof(g_android_address)) == 0);

    /* An IPv6 private address keeps only its port. */
    memset(g_received_address, 0, 0x5f);
    g_received_address[2] = 0xfe;
    memcpy(g_received_address + 0x11, private_address + 4, 2);
    receive_room(base, room);
    assert(read32(address) == 0);
    assert(memcmp(address + 4, private_address + 4, 2) == 0);
    assert(memcmp(address + 0x1e, public_address, sizeof(public_address)) == 0);

    g_received_result = 0;
    receive_room(base, room);
    assert(read32(address_size) == IOS_HOST_ADDRESS_SIZE);

    g_received_result = 1;
    g_received_size = ANDROID_HOST_ADDRESS_SIZE;
    memcpy(g_received_address, g_android_address, sizeof(g_android_address));
    receive_room(base, room);
    assert(read32(address_size) == ANDROID_HOST_ADDRESS_SIZE);
    assert(memcmp(address, g_android_address, sizeof(g_android_address)) == 0);
}

static void list_rooms(uint8_t *base, const uint32_t *labels, uint32_t count) {
    typedef int32_t(S3E_SOFTFP * rooms_listed_fn)(uint8_t *command);
    rooms_listed_fn rooms_listed =
        (rooms_listed_fn)(uintptr_t)read32(base + ROOMS_LISTED_SLOT_OFFSET);

    static uint8_t rooms[8 * ROOM_SIZE];
    uint8_t results[0x28] = {0};
    uint8_t command[0x40] = {0};
    for (uint32_t i = 0; i < count; ++i) {
        write32(rooms + i * ROOM_SIZE + ROOM_LABEL_OFFSET, labels[i]);
    }
    write32(results + 0x1c, pointer32(rooms));
    write32(results + 0x24, count);
    write32(command + 0x3c, pointer32(results));
    assert(rooms_listed(command) == 0x55);
    assert(read32(results + 0x24) == count);
}

static void test_rooms_with_other_maps_are_skipped(uint8_t *base) {
    static const uint32_t known[] = {
        0x7c998956, 0xef3be7a8, 0x220c2a65, 0x082c6625, 0xe7f7ff9f, 0x00001505,
    };
    static const uint32_t started[] = {
        0x1b13d6c8, 0x511a6c5a, 0xa421b817, 0xf6de1657, 0x49d68451, 0x00597977,
    };
    list_rooms(base, known, 6);
    assert(g_listed_count == 6 && memcmp(g_listed_labels, known, sizeof(known)) == 0);
    list_rooms(base, started, 6);
    assert(g_listed_count == 6 && memcmp(g_listed_labels, started, sizeof(started)) == 0);

    static const uint32_t mixed[] = {0xacf1d971, known[0], 0x9ba389a3, 0, started[1], 0x102a2359};
    list_rooms(base, mixed, 6);
    assert(g_listed_count == 2);
    assert(g_listed_labels[0] == known[0] && g_listed_labels[1] == started[1]);

    list_rooms(base, mixed, 1);
    assert(g_listed_count == 0);
    list_rooms(base, mixed, 0);
    assert(g_listed_count == 0);
}

static void test_endpoints_use_types_that_every_release_reads(uint8_t *base) {
    typedef int32_t(S3E_SOFTFP * endpoint_fn)(struct network_buffer * buffer, uint8_t *endpoint);
    endpoint_fn serialize_endpoint =
        (endpoint_fn)(uintptr_t)(pointer32(base) + SERIALIZE_ENDPOINT_OFFSET + 1);

    uint8_t endpoint[ENDPOINT_SIZE] = {0};
    memcpy(endpoint, public_address, sizeof(public_address));
    write32(endpoint + ENDPOINT_TYPE_OFFSET, 2);
    struct network_buffer writer = {.is_writing = 1};

    set_online(base, false);
    assert(serialize_endpoint(&writer, endpoint) == 1);
    assert(memcmp(g_written_endpoint, endpoint, sizeof(endpoint)) == 0);

    set_online(base, true);
    assert(serialize_endpoint(&writer, endpoint) == 1);
    uint8_t pair[ENDPOINT_SIZE] = {0};
    memcpy(pair, public_address, sizeof(public_address));
    memcpy(pair + 8, public_address, sizeof(public_address));
    write32(pair + ENDPOINT_TYPE_OFFSET, 1);
    assert(memcmp(g_written_endpoint, pair, sizeof(pair)) == 0);

    memcpy(pair + 8, private_address, sizeof(private_address));
    pair[16] = 1;
    assert(serialize_endpoint(&writer, pair) == 1);
    assert(memcmp(g_written_endpoint, pair, sizeof(pair)) == 0);

    static const uint8_t types[] = {1, 2, 3, 4};
    static const uint8_t online_types[] = {1, 2, 2, 4};
    for (size_t i = 0; i < sizeof(types); ++i) {
        uint8_t message[7] = {types[i]};
        struct network_buffer reader = {.readable = sizeof(message), .read_cursor = message};
        set_online(base, false);
        assert(serialize_endpoint(&reader, endpoint) == 1 && g_read_type == types[i]);
        set_online(base, true);
        assert(serialize_endpoint(&reader, endpoint) == 1 && g_read_type == online_types[i]);
    }

    /* Android's type 3 has no address, so it can end a message. */
    uint8_t short_message[1] = {3};
    struct network_buffer reader = {.readable = 1, .read_cursor = short_message};
    assert(serialize_endpoint(&reader, endpoint) == 1 && g_read_type == 3);
}

static void test_ios_voice_addresses_are_ignored(uint8_t *base) {
    typedef int32_t(S3E_SOFTFP * voice_event_fn)(uint32_t *event, struct network_buffer *buffer);
    voice_event_fn serialize_voice_event =
        (voice_event_fn)(uintptr_t)read32(base + SERIALIZE_VOICE_EVENT_SLOT_OFFSET);

    uint8_t message[4 + 2 * 26 + 3] = {0x11, 0x22, 0x33, 0x44};
    memcpy(message + 8, public_address, 4);
    memcpy(message + 28, public_address + 4, 2);
    message[30] = 1;
    message[38] = 0xfe;
    struct network_buffer reader = {.readable = sizeof(message), .read_cursor = message};
    uint32_t event[9] = {0, 0x1234};
    g_voice_calls = 0;
    assert(serialize_voice_event(event, &reader) == 1);
    assert(g_voice_calls == 0);
    assert(event[1] == 0 && event[4] == 0x44332211);
    assert(reader.readable == 3 && reader.read_cursor == message + 56);

    /* Android sends 12 bytes. More data can follow them. */
    static const uint8_t android[] = {7, 113, 0, 203, 2, 12, 20, 1, 168, 192, 0xc5, 0xc3};
    memset(message, 0x5a, sizeof(message));
    memcpy(message + 4, android, sizeof(android));
    reader = (struct network_buffer){.readable = sizeof(message), .read_cursor = message};
    event[1] = 0x1234;
    assert(serialize_voice_event(event, &reader) == 1);
    reader.readable = 4 + sizeof(android);
    assert(serialize_voice_event(event, &reader) == 1);
    struct network_buffer writer = {.is_writing = 1};
    assert(serialize_voice_event(event, &writer) == 1);
    assert(g_voice_calls == 3 && event[1] == 0x1234);
    assert(reader.read_cursor == message);
}

static uint32_t read_vector(uint8_t *base, uint32_t slot, const char *name, uint32_t count,
                            const uint32_t *message, uint32_t size) {
    typedef int32_t(S3E_SOFTFP * read_vector_fn)(const uint32_t *property, void *vectors,
                                                 struct network_buffer *buffer);
    read_vector_fn read = (read_vector_fn)(uintptr_t)read32(base + slot);

    uint8_t data[64];
    memcpy(data, message, size);
    struct network_buffer buffer = {.readable = size, .writable = 100, .read_cursor = data};
    const uint32_t property[7] = {0, 0, pointer32(name), 0, 0, 0, count};
    assert(read(property, &g_vector_calls, &buffer) == 1);

    const uint32_t removed = (uint32_t)(buffer.read_cursor - data);
    assert(read32(buffer.read_cursor) == message[0]);
    assert(memcmp(buffer.read_cursor + 4, (const uint8_t *)message + removed + 4,
                  size - removed - 4) == 0);
    assert(buffer.readable == size - removed && buffer.writable == 100 + removed);
    return removed;
}

static void test_ios_vector_lengths_are_shortened(uint8_t *base) {
    const uint32_t uint_slot = READ_UINT_VECTOR_SLOT_OFFSET;
    const uint32_t bool_slot = READ_BOOL_VECTOR_SLOT_OFFSET;
    static const uint32_t ios[] = {2, 0, 0x11111111, 0x22222222, 0x33333333, 0x44444444};
    static const uint32_t android[] = {2, 0x11111111, 0x22222222, 0x33333333};
    static const uint32_t empty_value[] = {2, 0, 0x22222222};
    static const uint32_t bools[] = {4, 0, 0x01000100};

    g_vector_calls = 0;
    assert(read_vector(base, uint_slot, "entsList", 1, ios, 16) == 4);
    assert(read_vector(base, uint_slot, "playerNamedHashes", 1, ios, 16 + 5) == 4);
    assert(read_vector(base, bool_slot, "m_ActiveShieldSegments", 1, bools, 12) == 4);

    assert(read_vector(base, uint_slot, "entsList", 1, android, 12) == 0);
    assert(read_vector(base, uint_slot, "entsList", 1, empty_value, 12) == 0);
    assert(read_vector(base, uint_slot, "entsList", 1, ios, 20) == 0);
    assert(read_vector(base, uint_slot, "entsList", 2, ios, 16) == 0);
    assert(read_vector(base, uint_slot, "playerNamedHashes", 1, ios, 16) == 0);
    assert(read_vector(base, uint_slot, "otherList", 1, ios, 16) == 0);
    assert(g_vector_calls == 9);
}

int main(void) {
    uint8_t *base =
        mmap((void *)(uintptr_t)IMAGE_BASE, IMAGE_SIZE, PROT_READ | PROT_WRITE | PROT_EXEC,
             MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    assert(base == (void *)(uintptr_t)IMAGE_BASE);

    test_unknown_images_are_rejected(base);
    install(base);
    test_published_address_is_readable_everywhere(base);
    test_received_addresses_are_converted(base);
    test_rooms_with_other_maps_are_skipped(base);
    test_endpoints_use_types_that_every_release_reads(base);
    test_ios_voice_addresses_are_ignored(base);
    test_ios_vector_lengths_are_shortened(base);

    munmap(base, IMAGE_SIZE);
    puts("crossplay tests passed");
    return 0;
}
