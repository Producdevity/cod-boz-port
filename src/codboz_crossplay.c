#include "codboz_crossplay.h"
#include "s3e_host_internal.h"

#include <string.h>

/* Online play with the iOS release (1.3.5). It uses the same servers and messages as Android
 * 1.0.11, but was made IPv6-capable later, which changed how it encodes peer addresses. */

enum {
    DEMONWARE_CONNECTION_OFFSET = 0x42c178,

    SET_HOST_ADDRESS_OFFSET = 0x010a64,
    SERIALIZE_ENDPOINT_OFFSET = 0x0cdedc,

    SERIALIZE_COMMON_ADDRESS_OFFSET = 0x00a80d,
    READ_ENDPOINT_OFFSET = 0x0cb639,
    WRITE_ENDPOINT_OFFSET = 0x0cb9b7,
    READ_BUFFER_OFFSET = 0x0cb5d1,

    DESERIALIZE_ROOM_SLOT_OFFSET = 0x3deb78,
    DESERIALIZE_ROOM_OFFSET = 0x01a117,
    ROOMS_LISTED_SLOT_OFFSET = 0x3deeac,
    ROOMS_LISTED_OFFSET = 0x018f05,
    SERIALIZE_VOICE_EVENT_SLOT_OFFSET = 0x3f9158,
    SERIALIZE_VOICE_EVENT_OFFSET = 0x17f981,
    READ_UINT_VECTOR_SLOT_OFFSET = 0x3f0318,
    READ_UINT_VECTOR_OFFSET = 0x0b29a5,
    READ_BOOL_VECTOR_SLOT_OFFSET = 0x3f4338,
    READ_BOOL_VECTOR_OFFSET = 0x0b2c29,
};

/* Host address of a room: the private address, four unused ones, the public address and the NAT
 * type. Android stores {u32 ip, u16 port}, iOS {u8 is_ipv4, u8 ip[16], u16 port}. */
enum {
    HOST_ADDRESS_CAPACITY = 0xff,
    ANDROID_ADDRESS_SIZE = 6,
    ANDROID_PUBLIC_ADDRESS_OFFSET = 0x1e,
    ANDROID_NAT_TYPE_OFFSET = 0x24,
    ANDROID_HOST_ADDRESS_SIZE = 0x25,
    IOS_ADDRESS_PORT_OFFSET = 0x11,
    IOS_PUBLIC_ADDRESS_OFFSET = 0x5f,
    IOS_NAT_TYPE_OFFSET = 0x72,
    IOS_HOST_ADDRESS_SIZE = 0x73,

    /* Neither game reads this range. The Vita port repeats the private address there, in the
     * Android format, behind a marker. */
    CROSSPLAY_MARKER_OFFSET = 0x40,
    CROSSPLAY_PRIVATE_ADDRESS_OFFSET = 0x44,
};

enum {
    ENDPOINT_STUN = 1,
    ENDPOINT_IPV4 = 2,
    ENDPOINT_IPV4_WIRE_SIZE = 7,
    IOS_ENDPOINT_IPV4 = 3,

    VOICE_EVENT_HEADER_SIZE = 4,
    IOS_VOICE_ADDRESS_SIZE = 26,

    MAX_VECTOR_LENGTH = 0x400,
};

struct room {
    uint8_t unused0[0x0c];
    uint8_t host_address[HOST_ADDRESS_CAPACITY];
    uint8_t unused1;
    uint32_t host_address_size;
    uint8_t unused2[0x0c];
    uint32_t label;
    uint8_t unused3[0x40];
};

struct room_results {
    uint8_t unused0[0x1c];
    uint32_t rooms;
    uint8_t unused1[4];
    uint32_t count;
};

struct list_rooms_command {
    uint8_t unused0[0x3c];
    uint32_t results;
};

struct network_buffer {
    uint32_t vtable;
    uint32_t readable;
    uint32_t capacity;
    uint32_t writable;
    uint32_t base;
    uint32_t owns_base;
    uint32_t read_cursor;
    uint32_t write_cursor;
    uint8_t is_writing;
};

struct endpoint {
    uint8_t addresses[0x104];
    uint32_t type;
};

struct voice_event {
    uint32_t vtable;
    uint32_t id;
    uint8_t unused0[8];
    uint32_t header;
};

struct property {
    uint8_t unused0[8];
    uint32_t name;
    uint8_t unused1[0x0c];
    uint32_t count;
};

_Static_assert(offsetof(struct room, host_address_size) == 0x10c, "room address size");
_Static_assert(offsetof(struct room, label) == 0x11c, "room label");
_Static_assert(sizeof(struct room) == 0x160, "room size");
_Static_assert(offsetof(struct room_results, count) == 0x24, "room count");
_Static_assert(offsetof(struct network_buffer, is_writing) == 0x20, "network buffer direction");
_Static_assert(sizeof(struct endpoint) == 0x108, "endpoint size");
_Static_assert(offsetof(struct voice_event, header) == 0x10, "voice event header");
_Static_assert(offsetof(struct property, count) == 0x18, "property count");

typedef int32_t(S3E_SOFTFP *serialize_common_address_fn)(void *common_address, uint8_t *output);
typedef int32_t(S3E_SOFTFP *endpoint_fn)(struct network_buffer *buffer, struct endpoint *endpoint);
typedef int32_t(S3E_SOFTFP *read_buffer_fn)(struct network_buffer *buffer, void *output,
                                            uint32_t size);
typedef int32_t(S3E_SOFTFP *deserialize_room_fn)(struct room *room, void *reader);
typedef int32_t(S3E_SOFTFP *rooms_listed_fn)(struct list_rooms_command *command);
typedef int32_t(S3E_SOFTFP *serialize_voice_event_fn)(struct voice_event *event,
                                                      struct network_buffer *buffer);
typedef int32_t(S3E_SOFTFP *read_vector_fn)(const struct property *property, void *vectors,
                                            struct network_buffer *buffer);

static const uint8_t crossplay_marker[] = {'B', 'Z', 'V', '1'};

static const uint8_t *g_demonware_connection;
static serialize_common_address_fn g_serialize_common_address;
static endpoint_fn g_read_endpoint;
static endpoint_fn g_write_endpoint;
static read_buffer_fn g_read_buffer;
static deserialize_room_fn g_deserialize_room;
static rooms_listed_fn g_rooms_listed;
static serialize_voice_event_fn g_serialize_voice_event;
static read_vector_fn g_read_uint_vector;
static read_vector_fn g_read_bool_vector;

static void *game_pointer(uint32_t address) {
    return (void *)(uintptr_t)address;
}

/* Local Wi-Fi uses the same code without a Demonware connection. */
static bool playing_online(void) {
    uint32_t connection;
    memcpy(&connection, g_demonware_connection, sizeof(connection));
    return connection != 0;
}

static void write_ios_address(uint8_t *output, const uint8_t *android_address) {
    memset(output, 0, IOS_ADDRESS_PORT_OFFSET);
    output[0] = 1;
    memcpy(output + 1, android_address, 4);
    memcpy(output + IOS_ADDRESS_PORT_OFFSET, android_address + 4, 2);
}

/* The game cannot use IPv6 addresses. They stay zero. */
static void read_ios_address(uint8_t *android_address, const uint8_t *ios_address) {
    if (ios_address[0] == 1) {
        memcpy(android_address, ios_address + 1, 4);
    }
    memcpy(android_address + 4, ios_address + IOS_ADDRESS_PORT_OFFSET, 2);
}

/* Both games read fixed offsets and ignore the size, so one message can hold the public address in
 * both formats. Only the private address overlaps. It keeps the Android format, which the server at
 * boz-online.xubi.org converts for iOS guests. */
static S3E_SOFTFP void set_host_address(struct room *room, void *const *common_address) {
    uint8_t *output = room->host_address;
    memset(output, 0, HOST_ADDRESS_CAPACITY);
    room->host_address_size = 0;
    if (!*common_address) {
        return;
    }

    uint8_t android[ANDROID_HOST_ADDRESS_SIZE] = {0};
    g_serialize_common_address(*common_address, android);

    memcpy(output, android, sizeof(android));
    memcpy(output + CROSSPLAY_MARKER_OFFSET, crossplay_marker, sizeof(crossplay_marker));
    memcpy(output + CROSSPLAY_PRIVATE_ADDRESS_OFFSET, android, ANDROID_ADDRESS_SIZE);
    write_ios_address(output + IOS_PUBLIC_ADDRESS_OFFSET, android + ANDROID_PUBLIC_ADDRESS_OFFSET);
    output[IOS_NAT_TYPE_OFFSET] = android[ANDROID_NAT_TYPE_OFFSET];
    room->host_address_size = IOS_HOST_ADDRESS_SIZE;
}

static void convert_host_address(struct room *room) {
    if (room->host_address_size != IOS_HOST_ADDRESS_SIZE) {
        return;
    }

    const uint8_t *input = room->host_address;
    uint8_t android[ANDROID_HOST_ADDRESS_SIZE] = {0};
    if (memcmp(input + CROSSPLAY_MARKER_OFFSET, crossplay_marker, sizeof(crossplay_marker)) == 0) {
        memcpy(android, input + CROSSPLAY_PRIVATE_ADDRESS_OFFSET, ANDROID_ADDRESS_SIZE);
    } else {
        read_ios_address(android, input);
    }
    read_ios_address(android + ANDROID_PUBLIC_ADDRESS_OFFSET, input + IOS_PUBLIC_ADDRESS_OFFSET);
    android[ANDROID_NAT_TYPE_OFFSET] = input[IOS_NAT_TYPE_OFFSET];

    memset(room->host_address, 0, HOST_ADDRESS_CAPACITY);
    memcpy(room->host_address, android, sizeof(android));
    room->host_address_size = sizeof(android);
}

static S3E_SOFTFP int32_t deserialize_room(struct room *room, void *reader) {
    int32_t result = g_deserialize_room(room, reader);
    if (result) {
        convert_host_address(room);
    }
    return result;
}

static uint32_t hash_label(uint32_t hash, const char *text) {
    while (*text) {
        hash = hash * 33 + (uint8_t)*text++;
    }
    return hash;
}

/* A room's label is the hash of its map name, with "s_" in front once the match has started. */
static bool has_map(uint32_t label) {
    static const char *const names[] = {
        "kino",      "ascension", "callofthedead", "deadops",
        "vote_room", "", /* published by a guest of a map vote who takes over the match */
    };
    const uint32_t empty = 5381;
    const uint32_t started = hash_label(empty, "s_");
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
        if (label == hash_label(empty, names[i]) || label == hash_label(started, names[i])) {
            return true;
        }
    }
    return false;
}

/* A map vote finds rooms with any map, including those of modified Android releases. The game would
 * join such a room and then fail to load its map. */
static S3E_SOFTFP int32_t rooms_listed(struct list_rooms_command *command) {
    struct room_results *results = game_pointer(command->results);
    struct room *rooms = game_pointer(results->rooms);
    const uint32_t total = results->count;
    uint32_t kept = 0;
    for (uint32_t i = 0; i < total; ++i) {
        if (!has_map(rooms[i].label)) {
            continue;
        }
        if (kept != i) {
            rooms[kept] = rooms[i];
        }
        ++kept;
    }

    results->count = kept;
    int32_t result = g_rooms_listed(command);
    results->count = total;
    return result;
}

/* Type 2 means IPv6 on iOS, where IPv4 is type 3. Every release reads the STUN pair the same way,
 * so send a single address as both halves of a pair. */
static S3E_SOFTFP int32_t serialize_endpoint(struct network_buffer *buffer,
                                             struct endpoint *endpoint) {
    if (buffer->is_writing) {
        if (endpoint->type != ENDPOINT_IPV4 || !playing_online()) {
            return g_write_endpoint(buffer, endpoint);
        }
        struct endpoint pair = {.type = ENDPOINT_STUN};
        memcpy(pair.addresses, endpoint->addresses, ANDROID_ADDRESS_SIZE);
        memcpy(pair.addresses + 8, endpoint->addresses, ANDROID_ADDRESS_SIZE);
        return g_write_endpoint(buffer, &pair);
    }

    if (buffer->readable >= ENDPOINT_IPV4_WIRE_SIZE && playing_online()) {
        uint8_t *type = game_pointer(buffer->read_cursor);
        if (*type == IOS_ENDPOINT_IPV4) {
            *type = ENDPOINT_IPV4;
        }
    }
    return g_read_endpoint(buffer, endpoint);
}

/* {u8 is_ipv6, u8 unused[3], u8 ipv4[4], u8 ipv6[16], u16 port} */
static bool is_ios_voice_address(const uint8_t *address) {
    static const uint8_t zero[16];
    if (address[0] == 0) {
        return memcmp(address + 8, zero, 16) == 0;
    }
    return address[0] == 1 && memcmp(address + 4, zero, 4) == 0;
}

/* iOS sends two 26-byte voice addresses instead of 12 bytes. Read as Android's, they turn into an
 * unrelated address, which the game then contacts on every frame. Skip the message and clear its
 * ID, so that nothing handles it. Voice chat with iOS is not supported. */
static S3E_SOFTFP int32_t serialize_voice_event(struct voice_event *event,
                                                struct network_buffer *buffer) {
    uint8_t ios_event[VOICE_EVENT_HEADER_SIZE + 2 * IOS_VOICE_ADDRESS_SIZE];
    if (!buffer->is_writing && buffer->readable >= sizeof(ios_event)) {
        const uint8_t *addresses =
            (const uint8_t *)game_pointer(buffer->read_cursor) + VOICE_EVENT_HEADER_SIZE;
        if (is_ios_voice_address(addresses) &&
            is_ios_voice_address(addresses + IOS_VOICE_ADDRESS_SIZE)) {
            int32_t result = g_read_buffer(buffer, ios_event, sizeof(ios_event));
            memcpy(&event->header, ios_event, sizeof(event->header));
            event->id = 0;
            return result;
        }
    }
    return g_serialize_voice_event(event, buffer);
}

/* 64-bit iOS writes the length of a replicated vector as eight bytes, but every release reads four.
 * Remove the other four only when the size of the message proves that they are there. */
static void remove_ios_length_padding(const struct property *property,
                                      struct network_buffer *buffer, uint32_t element_size) {
    /* Size of the properties that follow in the same message. */
    static const struct {
        const char *name;
        uint32_t trailing_size;
    } vectors[] = {
        {"entsList", 0},
        {"m_ActiveShieldSegments", 0},
        {"playerNamedHashes", 5},
    };

    if (buffer->is_writing || property->count != 1 || buffer->readable < 8) {
        return;
    }

    uint8_t *data = game_pointer(buffer->read_cursor);
    uint32_t length[2];
    memcpy(length, data, sizeof(length));
    if (length[0] > MAX_VECTOR_LENGTH || length[1] != 0) {
        return;
    }

    const char *name = game_pointer(property->name);
    for (size_t i = 0; i < sizeof(vectors) / sizeof(vectors[0]); ++i) {
        if (strcmp(name, vectors[i].name) != 0) {
            continue;
        }
        if (buffer->readable ==
            sizeof(length) + length[0] * element_size + vectors[i].trailing_size) {
            memcpy(data + 4, &length[0], sizeof(length[0]));
            buffer->read_cursor += 4;
            buffer->readable -= 4;
            buffer->writable += 4;
        }
        return;
    }
}

static S3E_SOFTFP int32_t read_uint_vector(const struct property *property, void *vectors,
                                           struct network_buffer *buffer) {
    remove_ios_length_padding(property, buffer, 4);
    return g_read_uint_vector(property, vectors, buffer);
}

static S3E_SOFTFP int32_t read_bool_vector(const struct property *property, void *vectors,
                                           struct network_buffer *buffer) {
    remove_ios_length_padding(property, buffer, 1);
    return g_read_bool_vector(property, vectors, buffer);
}

static bool image_matches(const struct s3e_loaded_image *loaded, size_t offset,
                          const void *expected, size_t size) {
    return offset <= loaded->map_size && size <= loaded->map_size - offset &&
           memcmp(loaded->base + offset, expected, size) == 0;
}

/* LDR.W PC, [PC], followed by the address. Both functions start at a multiple of four. */
static void replace_function(uint8_t *function, uint32_t replacement) {
    static const uint8_t load_pc[] = {0xdf, 0xf8, 0x00, 0xf0};
    memcpy(function, load_pc, sizeof(load_pc));
    memcpy(function + sizeof(load_pc), &replacement, sizeof(replacement));
    __builtin___clear_cache((char *)function,
                            (char *)function + sizeof(load_pc) + sizeof(replacement));
}

bool codboz_install_crossplay(struct s3e_loaded_image *loaded) {
    static const struct {
        uint32_t offset;
        uint8_t code[8];
    } functions[] = {
        {SET_HOST_ADDRESS_OFFSET, {0x38, 0xb5, 0x05, 0x46, 0x0c, 0x68, 0x00, 0xf1}},
        {SERIALIZE_ENDPOINT_OFFSET, {0x90, 0xf8, 0x20, 0x30, 0x0b, 0xb1, 0xfd, 0xf7}},
        {SERIALIZE_COMMON_ADDRESS_OFFSET & ~1u, {0xf0, 0xb5, 0x87, 0xb0, 0x04, 0xaf, 0x06, 0x46}},
        {READ_ENDPOINT_OFFSET & ~1u, {0x2d, 0xe9, 0xf0, 0x47, 0x04, 0x46, 0x43, 0x68}},
        {WRITE_ENDPOINT_OFFSET & ~1u, {0xf8, 0xb5, 0x04, 0x46, 0xd1, 0xf8, 0x04, 0x61}},
        {READ_BUFFER_OFFSET & ~1u, {0x38, 0xb5, 0x04, 0x46, 0x43, 0x68, 0x15, 0x46}},
        {DESERIALIZE_ROOM_OFFSET & ~1u, {0xf7, 0xb5, 0x01, 0xae, 0x04, 0x46, 0x0d, 0x46}},
        {ROOMS_LISTED_OFFSET & ~1u, {0x2d, 0xe9, 0xf0, 0x4f, 0x81, 0x46, 0x4a, 0x48}},
        {SERIALIZE_VOICE_EVENT_OFFSET & ~1u, {0x38, 0xb5, 0x0d, 0x46, 0x04, 0x46, 0x3d, 0xf0}},
        {READ_UINT_VECTOR_OFFSET & ~1u, {0x2d, 0xe9, 0xf7, 0x43, 0x81, 0x46, 0x17, 0x46}},
        {READ_BOOL_VECTOR_OFFSET & ~1u, {0x2d, 0xe9, 0xf7, 0x43, 0x80, 0x46, 0x89, 0x46}},
    };
    const struct {
        uint32_t slot_offset;
        uint32_t original_offset;
        uint32_t hook;
    } slots[] = {
        {DESERIALIZE_ROOM_SLOT_OFFSET, DESERIALIZE_ROOM_OFFSET,
         (uint32_t)(uintptr_t)deserialize_room},
        {ROOMS_LISTED_SLOT_OFFSET, ROOMS_LISTED_OFFSET, (uint32_t)(uintptr_t)rooms_listed},
        {SERIALIZE_VOICE_EVENT_SLOT_OFFSET, SERIALIZE_VOICE_EVENT_OFFSET,
         (uint32_t)(uintptr_t)serialize_voice_event},
        {READ_UINT_VECTOR_SLOT_OFFSET, READ_UINT_VECTOR_OFFSET,
         (uint32_t)(uintptr_t)read_uint_vector},
        {READ_BOOL_VECTOR_SLOT_OFFSET, READ_BOOL_VECTOR_OFFSET,
         (uint32_t)(uintptr_t)read_bool_vector},
    };

    if (!loaded || !loaded->base || loaded->map_size < sizeof(uint32_t) ||
        DEMONWARE_CONNECTION_OFFSET > loaded->map_size - sizeof(uint32_t)) {
        return false;
    }
    const uintptr_t image_base = (uintptr_t)loaded->base;
    for (size_t i = 0; i < sizeof(functions) / sizeof(functions[0]); ++i) {
        if (!image_matches(loaded, functions[i].offset, functions[i].code,
                           sizeof(functions[i].code))) {
            return false;
        }
    }
    for (size_t i = 0; i < sizeof(slots) / sizeof(slots[0]); ++i) {
        const uint32_t original = (uint32_t)image_base + slots[i].original_offset;
        if (!image_matches(loaded, slots[i].slot_offset, &original, sizeof(original))) {
            return false;
        }
    }

    g_demonware_connection = loaded->base + DEMONWARE_CONNECTION_OFFSET;
    g_serialize_common_address =
        (serialize_common_address_fn)(image_base + SERIALIZE_COMMON_ADDRESS_OFFSET);
    g_read_endpoint = (endpoint_fn)(image_base + READ_ENDPOINT_OFFSET);
    g_write_endpoint = (endpoint_fn)(image_base + WRITE_ENDPOINT_OFFSET);
    g_read_buffer = (read_buffer_fn)(image_base + READ_BUFFER_OFFSET);
    g_deserialize_room = (deserialize_room_fn)(image_base + DESERIALIZE_ROOM_OFFSET);
    g_rooms_listed = (rooms_listed_fn)(image_base + ROOMS_LISTED_OFFSET);
    g_serialize_voice_event = (serialize_voice_event_fn)(image_base + SERIALIZE_VOICE_EVENT_OFFSET);
    g_read_uint_vector = (read_vector_fn)(image_base + READ_UINT_VECTOR_OFFSET);
    g_read_bool_vector = (read_vector_fn)(image_base + READ_BOOL_VECTOR_OFFSET);

    for (size_t i = 0; i < sizeof(slots) / sizeof(slots[0]); ++i) {
        memcpy(loaded->base + slots[i].slot_offset, &slots[i].hook, sizeof(slots[i].hook));
    }
    replace_function(loaded->base + SET_HOST_ADDRESS_OFFSET, (uint32_t)(uintptr_t)set_host_address);
    replace_function(loaded->base + SERIALIZE_ENDPOINT_OFFSET,
                     (uint32_t)(uintptr_t)serialize_endpoint);
    return true;
}
