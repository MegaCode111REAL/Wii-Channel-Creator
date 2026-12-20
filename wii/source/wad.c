// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from Empty Slot Creator by cmyksoda:
// https://github.com/cmyksoda/empty-slot-creator
#include <stdlib.h>
#include <string.h>
#include "crypto.h"
#include "wad.h"

#define MARKER "FWDPATH="
#define FIELD 256
#define WAD_ALIGN 64
#define BLOCK 16
#define CONTENT_RECORD 36
#define TITLE_ID_LENGTH 4
#define CRYPTO_FAILED "the console's AES or SHA-1 engine failed"

static const uint8_t common_key[16] = {
    0xeb,0xe4,0x2a,0x22,0x5e,0x85,0x93,0xe4,0x48,0xd9,0xc5,0x45,0x73,0x81,0xaa,0xf7
};

typedef struct {
    uint8_t *tik, *tmd, *contents;
    uint32_t tik_size, tmd_size, contents_size;
} wad_parts;

static uint32_t align_to(uint32_t n, uint32_t to) {
    return (n + to - 1) / to * to;
}
static uint16_t get16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}
static uint32_t get32(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 |
           (uint32_t)p[2] << 8 | (uint32_t)p[3];
}
static uint64_t get64(const uint8_t *p) {
    return (uint64_t)get32(p) << 32 | get32(p + 4);
}
static void put16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}
static void put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}
static void put64(uint8_t *p, uint64_t v) {
    put32(p, (uint32_t)(v >> 32));
    put32(p + 4, (uint32_t)v);
}

static const char *split_wad(uint8_t *wad, uint32_t size, wad_parts *w,
                             uint32_t *data_offset, uint32_t *footer_offset,
                             uint32_t *footer_size) {
    uint32_t sizes[4], at;
    uint8_t *parts[4];
    if (!wad || size < 0x20 || get32(wad) != 0x20 ||
        get32(wad + 4) != 0x49730000)
        return "invalid WAD template";
    at = align_to(get32(wad), WAD_ALIGN);
    for (int i = 0; i < 4; ++i) {
        sizes[i] = get32(wad + 8 + i * 4);
        if (at > size || sizes[i] > size - at)
            return "WAD section is truncated";
        parts[i] = wad + at;
        at = align_to(at + sizes[i], WAD_ALIGN);
    }
    *data_offset = at;
    w->contents_size = get32(wad + 0x18);
    *footer_size = get32(wad + 0x1C);
    if (*data_offset > size || w->contents_size > size - *data_offset)
        return "WAD content section is truncated";
    *footer_offset = align_to(*data_offset + w->contents_size, WAD_ALIGN);
    if (*footer_offset > size || *footer_size > size - *footer_offset)
        return "WAD footer is truncated";
    w->tik = parts[2];
    w->tmd = parts[3];
    w->contents = wad + *data_offset;
    w->tik_size = sizes[2];
    w->tmd_size = sizes[3];
    return NULL;
}

static void title_key_iv(const uint8_t *tik, uint8_t iv[16]) {
    memset(iv, 0, 16);
    memcpy(iv, tik + 0x1DC, 8);
}
static uint8_t *find_bytes(uint8_t *data, uint32_t size, const char *needle) {
    uint32_t n = (uint32_t)strlen(needle);
    if (!n || size < n) return NULL;
    for (uint32_t i = 0; i <= size - n; ++i)
        if (!memcmp(data + i, needle, n)) return data + i;
    return NULL;
}
static int fakesign(uint8_t *blob, uint32_t size, uint32_t spare) {
    uint8_t hash[20];
    if (size < 0x140 || spare + 2 > size) return 0;
    memset(blob + 4, 0, 256);
    for (uint32_t v = 0; v < 0x10000; ++v) {
        put16(blob + spare, (uint16_t)v);
        if (sha1_hash(blob + 0x140, size - 0x140, hash)) return 0;
        if (hash[0] == 0) return 1;
    }
    return 0;
}
static const char *set_title_id(wad_parts *w, const uint8_t key[16],
                                const char *id) {
    uint8_t iv[16];
    if (w->tmd_size < 0x1E4 || w->tik_size < 0x264)
        return "WAD ticket or TMD is too small";
    memcpy(w->tmd + 0x190, id, TITLE_ID_LENGTH);
    memcpy(w->tik + 0x1DC, w->tmd + 0x18C, 8);
    title_key_iv(w->tik, iv);
    if (aes_cbc_encrypt(common_key, iv, key, w->tik + 0x1BF, 16))
        return CRYPTO_FAILED;
    if (!fakesign(w->tmd, w->tmd_size, 0x1D4) ||
        !fakesign(w->tik, w->tik_size, 0x262))
        return "could not prepare the modified WAD metadata";
    return NULL;
}
static void patch_path(uint8_t *field, const char *path) {
    uint8_t *target = field + strlen(MARKER);
    memset(target, 0, FIELD - strlen(MARKER));
    memcpy(target, path, strlen(path));
}

/*
 * Retarget a forwarder WAD and optionally replace content index 0 with a
 * generated 00000000.app banner. The content table, hashes, AES payloads,
 * WAD data length and footer offset are rebuilt together so the replacement
 * is allowed to be larger or smaller than the template banner.
 */
const char *wad_retarget_with_banner(uint8_t *wad, uint32_t template_size,
                                     uint32_t capacity, const char *path,
                                     const char *id, const uint8_t *banner,
                                     uint32_t banner_size, uint32_t *output_size) {
    wad_parts w;
    uint32_t data_offset, footer_offset, footer_size;
    uint8_t key[16], iv[16], *new_contents = NULL, *footer_copy = NULL;
    uint32_t old_cursor = 0, new_cursor = 0;
    uint16_t count;
    int found_forwarder = 0, replaced_banner = 0;
    const char *error;

    if (!path || path[0] != '/' || strlen(path) >= FIELD - strlen(MARKER) - 1)
        return "forwarder path must start with / and be shorter than 248 characters";
    if (!id || strlen(id) != TITLE_ID_LENGTH)
        return "channel ID must be four characters";
    if (banner && banner_size == 0)
        return "custom channel banner is empty";

    error = split_wad(wad, template_size, &w, &data_offset,
                      &footer_offset, &footer_size);
    if (error) return error;
    if (w.tik_size < 0x264 || w.tmd_size < 0x1E4)
        return "WAD ticket or TMD is truncated";

    title_key_iv(w.tik, iv);
    if (aes_cbc_decrypt(common_key, iv, w.tik + 0x1BF, key, 16))
        return CRYPTO_FAILED;

    count = get16(w.tmd + 0x1DE);
    if (!count || w.tmd_size < 0x1E4 + (uint32_t)count * CONTENT_RECORD)
        return "WAD TMD content table is truncated";

    new_contents = (uint8_t *)malloc(capacity);
    if (!new_contents) return "not enough memory to rebuild WAD contents";
    if (footer_size) {
        footer_copy = (uint8_t *)malloc(footer_size);
        if (!footer_copy) {
            free(new_contents);
            return "not enough memory to preserve WAD footer";
        }
        memcpy(footer_copy, wad + footer_offset, footer_size);
    }

    for (uint16_t i = 0; i < count; ++i) {
        uint8_t *record = w.tmd + 0x1E4 + (uint32_t)i * CONTENT_RECORD;
        uint16_t content_index = get16(record + 4);
        uint64_t plain64 = get64(record + 8);
        uint32_t old_plain, old_stored, old_padded;
        uint32_t plain, stored, padded;
        uint8_t content_iv[16] = {0};
        uint8_t *clear = NULL, *encrypted = NULL, *marker;

        if (plain64 == 0 || plain64 > 0xFFFFFFFFu) {
            error = "WAD content has an unsupported size";
            goto cleanup;
        }
        old_plain = (uint32_t)plain64;
        old_stored = align_to(old_plain, BLOCK);
        old_padded = align_to(old_stored, WAD_ALIGN);
        if (old_cursor > w.contents_size ||
            old_padded > w.contents_size - old_cursor) {
            error = "WAD encrypted content is truncated";
            goto cleanup;
        }

        clear = (uint8_t *)malloc(old_stored);
        if (!clear) {
            error = "not enough memory to decrypt WAD content";
            goto cleanup;
        }
        content_iv[0] = record[4];
        content_iv[1] = record[5];
        if (aes_cbc_decrypt(key, content_iv, w.contents + old_cursor,
                            clear, old_stored)) {
            free(clear);
            error = CRYPTO_FAILED;
            goto cleanup;
        }

        plain = old_plain;
        if (banner && content_index == 0) {
            free(clear);
            plain = banner_size;
            stored = align_to(plain, BLOCK);
            clear = (uint8_t *)calloc(1, stored);
            if (!clear) {
                error = "not enough memory for custom banner";
                goto cleanup;
            }
            memcpy(clear, banner, banner_size);
            replaced_banner = 1;
        }

        marker = find_bytes(clear, plain, MARKER);
        if (marker) {
            uint32_t marker_offset = (uint32_t)(marker - clear);
            if (marker_offset + FIELD > plain) {
                free(clear);
                error = "forwarder path field is truncated";
                goto cleanup;
            }
            patch_path(marker, path);
            found_forwarder = 1;
        }

        stored = align_to(plain, BLOCK);
        padded = align_to(stored, WAD_ALIGN);
        if (new_cursor > capacity || padded > capacity - new_cursor) {
            free(clear);
            error = "custom banner makes the WAD exceed available memory";
            goto cleanup;
        }
        if (plain != old_plain || marker) {
            encrypted = (uint8_t *)calloc(1, stored);
            if (!encrypted) {
                free(clear);
                error = "not enough memory to encrypt WAD content";
                goto cleanup;
            }
            if (aes_cbc_encrypt(key, content_iv, clear, encrypted, stored)) {
                free(clear);
                free(encrypted);
                error = CRYPTO_FAILED;
                goto cleanup;
            }
        }
        if (sha1_hash(clear, plain, record + 16)) {
            free(clear);
            free(encrypted);
            error = CRYPTO_FAILED;
            goto cleanup;
        }
        put64(record + 8, plain);
        if (encrypted) {
            memcpy(new_contents + new_cursor, encrypted, stored);
        } else {
            memcpy(new_contents + new_cursor, w.contents + old_cursor, old_stored);
        }
        memset(new_contents + new_cursor + stored, 0, padded - stored);
        new_cursor += padded;
        old_cursor += old_padded;
        free(clear);
        free(encrypted);
    }

    if (!found_forwarder) {
        error = "template does not contain the forwarder FWDPATH marker";
        goto cleanup;
    }
    if (banner && !replaced_banner) {
        error = "template has no content index 0 for the custom banner";
        goto cleanup;
    }

    {
        uint32_t new_footer = align_to(data_offset + new_cursor, WAD_ALIGN);
        if (new_footer > capacity || footer_size > capacity - new_footer) {
            error = "rebuilt WAD exceeds available memory";
            goto cleanup;
        }
        memcpy(wad + data_offset, new_contents, new_cursor);
        memset(wad + data_offset + new_cursor, 0, new_footer - data_offset - new_cursor);
        if (footer_size) memcpy(wad + new_footer, footer_copy, footer_size);
        put32(wad + 0x18, new_cursor);
        error = set_title_id(&w, key, id);
        if (error) goto cleanup;
        if (output_size) *output_size = new_footer + footer_size;
    }

cleanup:
    free(new_contents);
    free(footer_copy);
    return error;
}

const char *wad_retarget(uint8_t *wad, uint32_t size,
                         const char *path, const char *id) {
    uint32_t output_size = 0;
    return wad_retarget_with_banner(wad, size, size, path, id,
                                    NULL, 0, &output_size);
}
