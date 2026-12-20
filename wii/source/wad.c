// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from Empty Slot Creator by cmyksoda:
// https://github.com/cmyksoda/empty-slot-creator
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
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
           (uint32_t)p[2] << 8 | p[3];
}
static void put16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v;
}
static void put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}

static const char *split_wad(uint8_t *wad, uint32_t size, wad_parts *w) {
    uint32_t header_size, cert_size, ticket_size, tmd_size, data_size;
    uint32_t cert_off, ticket_off, tmd_off, data_off, footer_off, footer_size;
    if (!wad || !w || size < 0x20 || get32(wad) != 0x20 ||
        get32(wad + 4) != 0x49730000)
        return "invalid WAD template";

    header_size = get32(wad);
    cert_size = get32(wad + 8);
    ticket_size = get32(wad + 0x10);
    tmd_size = get32(wad + 0x14);
    data_size = get32(wad + 0x18);
    footer_size = get32(wad + 0x1c);

    cert_off = align_to(header_size, WAD_ALIGN);
    ticket_off = align_to(cert_off + cert_size, WAD_ALIGN);
    tmd_off = align_to(ticket_off + ticket_size, WAD_ALIGN);
    data_off = align_to(tmd_off + tmd_size, WAD_ALIGN);
    footer_off = align_to(data_off + data_size, WAD_ALIGN);
    if (footer_off > size || footer_size > size - footer_off)
        return "WAD template is truncated";

    w->tik = wad + ticket_off;
    w->tmd = wad + tmd_off;
    w->contents = wad + data_off;
    w->tik_size = ticket_size;
    w->tmd_size = tmd_size;
    w->contents_size = data_size;
    return NULL;
}

static void title_key_iv(const uint8_t *tik, uint8_t iv[16]) {
    memset(iv, 0, 16);
    memcpy(iv, tik + 0x1DC, 8);
}
static uint8_t *find_bytes(uint8_t *d, uint32_t n, const char *s) {
    uint32_t z = (uint32_t)strlen(s);
    for (uint32_t i = 0; i + z <= n; i++)
        if (!memcmp(d + i, s, z)) return d + i;
    return NULL;
}
static bool has_u8_magic(const uint8_t *data, uint32_t size) {
    static const uint8_t magic[4] = {0x55, 0xAA, 0x38, 0x2D};
    uint32_t limit = size < 0x1000 ? size : 0x1000;
    for (uint32_t i = 0x100; i + sizeof(magic) <= limit; ++i)
        if (!memcmp(data + i, magic, sizeof(magic))) return true;
    return false;
}
static bool is_banner_app(const uint8_t *data, uint32_t size) {
    bool imet = (size >= 0x44 && !memcmp(data + 0x40, "IMET", 4)) ||
                (size >= 0x84 && !memcmp(data + 0x80, "IMET", 4));
    return imet && has_u8_magic(data, size);
}
static int fakesign(uint8_t *blob, uint32_t size, uint32_t spare) {
    uint8_t hash[20];
    if (!blob || size < 0x140 || spare + 2 > size) return 0;
    memset(blob + 4, 0, 256);
    for (uint32_t v = 0; v < 0x10000; v++) {
        put16(blob + spare, (uint16_t)v);
        if (sha1_hash(blob + 0x140, size - 0x140, hash)) return 0;
        if (hash[0] == 0) return 1;
    }
    return 0;
}
static const char *set_title_id(wad_parts *w, const uint8_t key[16], const char *id) {
    uint8_t iv[16];
    memcpy(w->tmd + 0x190, id, TITLE_ID_LENGTH);
    memcpy(w->tik + 0x1DC, w->tmd + 0x18C, 8);
    title_key_iv(w->tik, iv);
    if (aes_cbc_encrypt(common_key, iv, key, w->tik + 0x1BF, 16))
        return CRYPTO_FAILED;
    if (!fakesign(w->tmd, w->tmd_size, 0x1D4) ||
        !fakesign(w->tik, w->tik_size, 0x262))
        return "could not update WAD metadata signatures";
    return NULL;
}
static void patch_path(uint8_t *field, const char *path) {
    uint8_t *target = field + strlen(MARKER);
    memset(target, 0, FIELD - strlen(MARKER));
    memcpy(target, path, strlen(path));
}

const char *wad_retarget(uint8_t *wad, uint32_t size, const char *path, const char *id) {
    if (!path || path[0] != '/' || strlen(path) >= FIELD - strlen(MARKER) - 1)
        return "forwarder path must start with / and be shorter than 248 characters";
    if (!id || strlen(id) != TITLE_ID_LENGTH)
        return "channel ID must be four characters";

    wad_parts w;
    const char *err = split_wad(wad, size, &w);
    if (err) return err;

    uint8_t key[16], iv[16];
    title_key_iv(w.tik, iv);
    if (aes_cbc_decrypt(common_key, iv, w.tik + 0x1BF, key, 16))
        return CRYPTO_FAILED;

    if (w.tmd_size < 0x1E4) return "WAD TMD is truncated";
    uint16_t count = get16(w.tmd + 0x1DE);
    if ((uint64_t)0x1E4 + (uint64_t)count * CONTENT_RECORD > w.tmd_size)
        return "WAD content table is truncated";

    uint32_t offset = 0;
    for (uint16_t i = 0; i < count; i++) {
        uint8_t *record = w.tmd + 0x1E4 + (uint32_t)i * CONTENT_RECORD;
        uint32_t plain = get32(record + 12);
        uint32_t stored = align_to(plain, BLOCK);
        uint32_t stride = align_to(stored, WAD_ALIGN);
        if (offset > w.contents_size || stored > w.contents_size - offset)
            return "WAD content is truncated";

        uint8_t civ[16] = {record[4], record[5]};
        uint8_t *clear = memalign(32, stored ? stored : 32);
        if (!clear) return "out of memory";
        if (aes_cbc_decrypt(key, civ, w.contents + offset, clear, stored)) {
            free(clear); return CRYPTO_FAILED;
        }
        uint8_t *field = find_bytes(clear, plain, MARKER);
        if (field) {
            patch_path(field, path);
            int failed = sha1_hash(clear, plain, record + 16) ||
                         aes_cbc_encrypt(key, civ, clear, w.contents + offset, stored);
            free(clear);
            if (failed) return CRYPTO_FAILED;
            return set_title_id(&w, key, id);
        }
        free(clear);
        if (stride > w.contents_size - offset) return "WAD content is truncated";
        offset += stride;
    }
    return "template does not contain the forwarder FWDPATH marker";
}

/*
 * Replace the encrypted banner-content U8/IMET app while preserving the
 * forwarder executable and all unrelated WAD contents. The output is rebuilt
 * because a generated banner app can differ in size from the template's app.
 */
const char *wad_inject_banner(uint8_t **wad_ptr, uint32_t *wad_size,
                              const uint8_t *app, uint32_t app_size) {
    if (!wad_ptr || !*wad_ptr || !wad_size || !app || app_size < 0x644)
        return "invalid banner injection arguments";
    if (!is_banner_app(app, app_size))
        return "selected file is not a valid IMET/U8 banner app";

    uint8_t *old_wad = *wad_ptr;
    uint32_t old_size = *wad_size;
    wad_parts old;
    const char *err = split_wad(old_wad, old_size, &old);
    if (err) return err;
    if (old.tmd_size < 0x1E4) return "WAD TMD is truncated";

    uint16_t count = get16(old.tmd + 0x1DE);
    if ((uint64_t)0x1E4 + (uint64_t)count * CONTENT_RECORD > old.tmd_size)
        return "WAD content table is truncated";

    uint8_t title_iv[16], title_key[16];
    title_key_iv(old.tik, title_iv);
    if (aes_cbc_decrypt(common_key, title_iv, old.tik + 0x1BF, title_key, 16))
        return CRYPTO_FAILED;

    int banner_index = -1;
    uint32_t old_content_offset = 0;
    uint32_t offset = 0;
    for (uint16_t i = 0; i < count; ++i) {
        uint8_t *record = old.tmd + 0x1E4 + (uint32_t)i * CONTENT_RECORD;
        uint32_t plain = get32(record + 12);
        uint32_t stored = align_to(plain, BLOCK);
        uint32_t stride = align_to(stored, WAD_ALIGN);
        if (offset > old.contents_size || stored > old.contents_size - offset)
            return "WAD content is truncated";
        uint8_t civ[16] = {record[4], record[5]};
        uint8_t *clear = memalign(32, stored ? stored : 32);
        if (!clear) return "out of memory";
        if (aes_cbc_decrypt(title_key, civ, old.contents + offset, clear, stored)) {
            free(clear); return CRYPTO_FAILED;
        }
        bool is_banner = is_banner_app(clear, plain);
        free(clear);
        if (is_banner) {
            banner_index = (int)i;
            old_content_offset = offset;
            break;
        }
        if (stride > old.contents_size - offset) return "WAD content is truncated";
        offset += stride;
    }
    if (banner_index < 0)
        return "forwarder template has no IMET/U8 banner content";

    uint8_t *banner_record = old.tmd + 0x1E4 + (uint32_t)banner_index * CONTENT_RECORD;
    uint32_t old_plain = get32(banner_record + 12);
    uint32_t new_stored = align_to(app_size, BLOCK);
    uint32_t new_stride = align_to(new_stored, WAD_ALIGN);

    uint64_t new_data_size_64 = 0;
    offset = 0;
    for (uint16_t i = 0; i < count; ++i) {
        uint8_t *record = old.tmd + 0x1E4 + (uint32_t)i * CONTENT_RECORD;
        uint32_t plain = get32(record + 12);
        uint32_t stored = align_to(plain, BLOCK);
        uint32_t stride = (i == (uint16_t)banner_index) ? new_stride : align_to(stored, WAD_ALIGN);
        if (offset > old.contents_size || stored > old.contents_size - offset)
            return "WAD content is truncated";
        new_data_size_64 += stride;
        offset += align_to(stored, WAD_ALIGN);
    }
    if (new_data_size_64 > 0xFFFFFFFFu) return "rebuilt WAD content is too large";
    uint32_t new_data_size = (uint32_t)new_data_size_64;

    uint32_t cert_size = get32(old_wad + 8);
    uint32_t ticket_size = get32(old_wad + 0x10);
    uint32_t tmd_size = get32(old_wad + 0x14);
    uint32_t footer_size = get32(old_wad + 0x1c);
    uint32_t cert_off = align_to(get32(old_wad), WAD_ALIGN);
    uint32_t ticket_off = align_to(cert_off + cert_size, WAD_ALIGN);
    uint32_t tmd_off = align_to(ticket_off + ticket_size, WAD_ALIGN);
    uint32_t data_off = align_to(tmd_off + tmd_size, WAD_ALIGN);
    uint32_t footer_off = align_to(data_off + new_data_size, WAD_ALIGN);
    uint64_t final_size_64 = (uint64_t)footer_off + footer_size;
    if (final_size_64 > 0xFFFFFFFFu) return "rebuilt WAD is too large";
    uint32_t final_size = (uint32_t)final_size_64;

    uint8_t *rebuilt = memalign(32, align_to(final_size, 32));
    if (!rebuilt) return "not enough memory to rebuild the WAD";
    memset(rebuilt, 0, align_to(final_size, 32));
    memcpy(rebuilt, old_wad, 0x20);
    memcpy(rebuilt + cert_off, old_wad + align_to(get32(old_wad), WAD_ALIGN), cert_size);
    memcpy(rebuilt + ticket_off, old.tik, ticket_size);
    memcpy(rebuilt + tmd_off, old.tmd, tmd_size);
    put32(rebuilt + 0x18, new_data_size);

    uint32_t new_offset = 0;
    offset = 0;
    for (uint16_t i = 0; i < count; ++i) {
        uint8_t *record = rebuilt + tmd_off + 0x1E4 + (uint32_t)i * CONTENT_RECORD;
        uint32_t old_plain_size = get32(old.tmd + 0x1E4 + (uint32_t)i * CONTENT_RECORD + 12);
        uint32_t old_stored = align_to(old_plain_size, BLOCK);
        uint32_t old_stride = align_to(old_stored, WAD_ALIGN);
        uint32_t write_stored = old_stored;
        uint32_t write_stride = old_stride;

        if (i == (uint16_t)banner_index) {
            uint8_t *clear = memalign(32, new_stored);
            if (!clear) { free(rebuilt); return "out of memory"; }
            memset(clear, 0, new_stored);
            memcpy(clear, app, app_size);
            put32(record + 12, app_size);
            if (sha1_hash(app, app_size, record + 16)) {
                free(clear); free(rebuilt); return CRYPTO_FAILED;
            }
            uint8_t civ[16] = {record[4], record[5]};
            if (aes_cbc_encrypt(title_key, civ, clear, rebuilt + data_off + new_offset, new_stored)) {
                free(clear); free(rebuilt); return CRYPTO_FAILED;
            }
            free(clear);
            write_stored = new_stored;
            write_stride = new_stride;
        } else {
            if (old_stored > old.contents_size - offset) {
                free(rebuilt); return "WAD content is truncated";
            }
            memcpy(rebuilt + data_off + new_offset, old.contents + offset, old_stored);
        }
        new_offset += write_stride;
        offset += old_stride;
    }

    if (footer_size) {
        uint32_t old_data_off = (uint32_t)(old.contents - old_wad);
        uint32_t old_footer_off = align_to(old_data_off + old.contents_size, WAD_ALIGN);
        if (old_footer_off > old_size || footer_size > old_size - old_footer_off) {
            free(rebuilt); return "WAD footer is truncated";
        }
        memcpy(rebuilt + footer_off, old_wad + old_footer_off, footer_size);
    }

    wad_parts updated;
    err = split_wad(rebuilt, final_size, &updated);
    if (err) { free(rebuilt); return err; }
    if (!fakesign(updated.tmd, updated.tmd_size, 0x1D4)) {
        free(rebuilt); return "could not update WAD title metadata signature";
    }

    free(old_wad);
    *wad_ptr = rebuilt;
    *wad_size = final_size;
    (void)old_plain;
    (void)old_content_offset;
    return NULL;
}
