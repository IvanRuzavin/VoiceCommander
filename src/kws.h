/* Keyword recognition: 1.31 s of 16 kHz audio -> probability per word. */
#ifndef VC_KWS_H
#define VC_KWS_H

#include <stdint.h>

#define KWS_HOP     320     /* samples per feature frame, 20 ms */

/* Feed one hop of int16-scaled mono audio. */
void kws_feed(const float *hop);
/* Run the network on the last 1.31 s. The array has one entry per class. */
const float *kws_run(void);
void kws_reset(void);

#endif
