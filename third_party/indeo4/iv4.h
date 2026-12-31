/* Decoder for Indeo Video Interactive 4 pictures (fourcc IV41). Licence: LGPL 2.1 or later, see COPYING.LGPLv2.1 */
#pragma once
#include <stdint.h>
typedef struct Iv4 Iv4;
typedef struct { const uint8_t *y, *u, *v; int ys, uvs, w, h; } Iv4Pic; /* chroma: one value per 4 x 4 pixels */
Iv4 *iv4_open(void);
int iv4_decode(Iv4 *d, const uint8_t *data, int size, Iv4Pic *out); /* 1 = new picture, 0 = keep the last one, < 0 = error */
void iv4_close(Iv4 *d);
