// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from Empty Slot Creator by cmyksoda:
// https://github.com/cmyksoda/empty-slot-creator
#include <malloc.h>
#include <string.h>
#include <gccore.h>
#include <ogc/aes.h>
#include <ogc/sha.h>
#include "crypto.h"

static bool aes_ready;
static bool sha_ready;

static int ensure_aes(void)
{
    if (aes_ready)
        return 0;
    if (AES_Init() < 0)
        return -1;
    aes_ready = true;
    return 0;
}

static int ensure_sha(void)
{
    if (sha_ready)
        return 0;
    if (SHA_Init() < 0)
        return -1;
    sha_ready = true;
    return 0;
}

/* libogc's IOS AES interface requires aligned buffers and complete AES blocks.
 * Keep all per-call state local so independent callers cannot overwrite keys,
 * IVs, or intermediate data while an operation is in progress. */
static int aes_cbc(bool encrypt, const uint8_t key[16], const uint8_t iv[16],
                   const uint8_t *input, uint8_t *output, uint32_t size)
{
    u8 aligned_key[16] ATTRIBUTE_ALIGN(32);
    u8 aligned_iv[16] ATTRIBUTE_ALIGN(32);
    u8 *source = NULL;
    u8 *destination = NULL;
    s32 result = -1;

    if (!key || !iv || !input || !output || size == 0 || (size & 15u) != 0)
        return -1;
    if (ensure_aes() < 0)
        return -1;

    source = (u8 *)memalign(32, size);
    destination = (u8 *)memalign(32, size);
    if (!source || !destination)
        goto cleanup;

    memcpy(aligned_key, key, sizeof(aligned_key));
    memcpy(aligned_iv, iv, sizeof(aligned_iv));
    memcpy(source, input, size);

    result = encrypt
        ? AES_Encrypt(aligned_key, sizeof(aligned_key), aligned_iv,
                      sizeof(aligned_iv), source, destination, size)
        : AES_Decrypt(aligned_key, sizeof(aligned_key), aligned_iv,
                      sizeof(aligned_iv), source, destination, size);
    if (result >= 0)
        memcpy(output, destination, size);

cleanup:
    memset(aligned_key, 0, sizeof(aligned_key));
    memset(aligned_iv, 0, sizeof(aligned_iv));
    if (source) {
        memset(source, 0, size);
        free(source);
    }
    if (destination) {
        memset(destination, 0, size);
        free(destination);
    }
    return result < 0 ? -1 : 0;
}

int aes_cbc_decrypt(const uint8_t key[16], const uint8_t iv[16],
                    const uint8_t *input, uint8_t *output, uint32_t size)
{
    return aes_cbc(false, key, iv, input, output, size);
}

int aes_cbc_encrypt(const uint8_t key[16], const uint8_t iv[16],
                    const uint8_t *input, uint8_t *output, uint32_t size)
{
    return aes_cbc(true, key, iv, input, output, size);
}

int sha1_hash(const uint8_t *data, uint32_t size, uint8_t digest[20])
{
    static const uint8_t empty_input = 0;
    u8 aligned_digest[20] ATTRIBUTE_ALIGN(32);
    const uint8_t *input = data ? data : &empty_input;

    if (!digest || (!data && size != 0))
        return -1;
    memset(digest, 0, 20);
    if (ensure_sha() < 0)
        return -1;
    if (SHA_Calculate(input, size, aligned_digest) < 0) {
        memset(aligned_digest, 0, sizeof(aligned_digest));
        return -1;
    }
    memcpy(digest, aligned_digest, sizeof(aligned_digest));
    memset(aligned_digest, 0, sizeof(aligned_digest));
    return 0;
}
