
/*
   Copyright (C) 2025 by Ronnie Sahlberg <ronniesahlberg@gmail.com>

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU Lesser General Public License as published by
   the Free Software Foundation; either version 2.1 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU Lesser General Public License for more details.

   You should have received a copy of the GNU Lesser General Public License
   along with this program; if not, see <http://www.gnu.org/licenses/>.
*/

#include "aes.h"
#include <string.h>

#ifdef __APPLE__
#include "aes_apple.h"
#else
#include "aes_reference.h"
#endif

void smb2_aes128_init(struct smb2_aes128_context* ctx, const uint8_t* key) {
#ifdef __APPLE__
memcpy(ctx->round_key, key, 16);
#else
AES128_expand_key_reference(key, ctx->round_key);
#endif
}

void smb2_aes128_encrypt(struct smb2_aes128_context* ctx, uint8_t* input, uint8_t* output) {
#ifdef __APPLE__
AES128_ECB_encrypt_apple(input, ctx->round_key, output);
#else
AES128_encrypt_expanded_reference(input, ctx->round_key, output);
#endif
}

void AES128_ECB_encrypt(uint8_t* input, const uint8_t* key, uint8_t *output) {
#ifdef __APPLE__
AES128_ECB_encrypt_apple(input, key, output);
#else
AES128_ECB_encrypt_reference(input, key, output);
#endif
}
