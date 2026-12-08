/* See b64.h. */
#include "b64.h"

#include <stdint.h>

static const char alphabet[65] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

size_t b64_encoded_len(size_t raw_len) {
  if (raw_len > SIZE_MAX / 4 * 3 - 2) {
    return SIZE_MAX;
  }
  return (raw_len + 2) / 3 * 4;
}

size_t b64_decoded_max(size_t b64_len) {
  return b64_len / 4 * 3 + 3;
}

int b64_encode(const unsigned char *src, size_t len, char *dst, size_t cap, size_t *out_len) {
  size_t enc = b64_encoded_len(len);
  size_t i = 0;
  size_t o = 0;
  size_t rest;
  if (enc == SIZE_MAX || cap <= enc) {
    return 0;
  }
  while (len - i >= 3) {
    uint32_t v = ((uint32_t)src[i] << 16) | ((uint32_t)src[i + 1] << 8) | (uint32_t)src[i + 2];
    dst[o++] = alphabet[(v >> 18) & 63];
    dst[o++] = alphabet[(v >> 12) & 63];
    dst[o++] = alphabet[(v >> 6) & 63];
    dst[o++] = alphabet[v & 63];
    i += 3;
  }
  rest = len - i;
  if (rest == 1) {
    uint32_t v = (uint32_t)src[i] << 16;
    dst[o++] = alphabet[(v >> 18) & 63];
    dst[o++] = alphabet[(v >> 12) & 63];
    dst[o++] = '=';
    dst[o++] = '=';
  }
  if (rest == 2) {
    uint32_t v = ((uint32_t)src[i] << 16) | ((uint32_t)src[i + 1] << 8);
    dst[o++] = alphabet[(v >> 18) & 63];
    dst[o++] = alphabet[(v >> 12) & 63];
    dst[o++] = alphabet[(v >> 6) & 63];
    dst[o++] = '=';
  }
  dst[o] = '\0';
  *out_len = o;
  return 1;
}

/* sym_val gives the 6-bit value of one alphabet byte, or -1. The '=' byte
   is not in the alphabet. */
static int sym_val(unsigned char ch) {
  if (ch >= 'A' && ch <= 'Z') {
    return ch - 'A';
  }
  if (ch >= 'a' && ch <= 'z') {
    return ch - 'a' + 26;
  }
  if (ch >= '0' && ch <= '9') {
    return ch - '0' + 52;
  }
  if (ch == '+') {
    return 62;
  }
  if (ch == '/') {
    return 63;
  }
  return -1;
}

int b64_decode(const char *src, size_t len, unsigned char *dst, size_t cap, size_t *out_len) {
  size_t pad = 0;
  size_t rem;
  size_t out;
  size_t i;
  size_t o = 0;
  uint32_t acc = 0;
  unsigned bits = 0;
  /* At most 2 '=' bytes at the end are padding. A third one stays in the
     text and fails as a byte that is not in the alphabet. */
  while (pad < 2 && len > 0 && src[len - 1] == '=') {
    len--;
    pad++;
  }
  rem = len % 4;
  /* With padding, the symbols and the '=' bytes must fill the last group. */
  if (rem == 1 || (pad > 0 && rem + pad != 4)) {
    return 0;
  }
  out = len / 4 * 3 + (rem == 0 ? 0 : rem - 1);
  if (out > cap) {
    return 0;
  }
  for (i = 0; i < len; i++) {
    int v = sym_val((unsigned char)src[i]);
    if (v < 0) {
      return 0;
    }
    acc = (acc << 6) | (uint32_t)v;
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      dst[o++] = (unsigned char)((acc >> bits) & 0xff);
    }
  }
  /* The bits of the last symbol that are not part of a byte must be 0. */
  if ((acc & ((1u << bits) - 1u)) != 0) {
    return 0;
  }
  *out_len = o;
  return 1;
}
