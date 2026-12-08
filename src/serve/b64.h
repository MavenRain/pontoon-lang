/* RFC 4648 Base64 for the x402 headers of `langc serve` (S17a, Q-S17-3
   (a)). The alphabet is the standard one ('+' and '/'). The encoder adds
   '=' padding. The decoder accepts text with the padding or without it.
   No line breaks and no URL-safe bytes. */
#ifndef PONTOON_SERVE_B64_H
#define PONTOON_SERVE_B64_H

#include <stddef.h>

/* Gives the byte count of the Base64 text of RAW_LEN bytes, without a NUL.
   Gives SIZE_MAX when that count does not fit in a size_t. */
size_t b64_encoded_len(size_t raw_len);
/* Gives the largest byte count that B64_LEN bytes of Base64 text can
   decode to. */
size_t b64_decoded_max(size_t b64_len);
/* Writes the padded Base64 text of the LEN bytes at SRC to DST, adds a NUL
   and sets *OUT_LEN (without the NUL). Returns 1, or 0 when CAP is less
   than b64_encoded_len(LEN) + 1. */
int b64_encode(const unsigned char *src, size_t len, char *dst, size_t cap, size_t *out_len);
/* Decodes the LEN bytes of Base64 text at SRC to DST and sets *OUT_LEN.
   The text can end with its 1 or 2 '=' bytes or have none. Returns 0 and
   writes no length when a byte is not in the alphabet, a '=' is not part
   of correct padding at the end, the symbol count is 1 more than a
   multiple of 4, the unused bits of the last symbol are not 0, or the
   result does not fit in CAP bytes. It adds no NUL. */
int b64_decode(const char *src, size_t len, unsigned char *dst, size_t cap, size_t *out_len);

#endif
