/*
 * SoVa DigiFrame, the LED clock (github.com/IvanRuzavin/SoVa_DigiFrame). It polls the
 * Firestore document digiframe/control, the same one the SoVa app writes. This does
 * what the app does, with an account of its own.
 */
#ifndef VC_FRAME_H
#define VC_FRAME_H

#include <stdbool.h>

/* Screens and pictures, as in the DigiFrame firmware (digiframe64.h). */
enum { FRAME_CLOCK = 0, FRAME_WEATHER = 1, FRAME_AIR = 2, FRAME_PICTURE = 5 };
enum { PICTURE_HEART = 0, PICTURE_COUNT = 5 };
#define FRAME_KEEP            (-2)      /* leave this setting as it is */
#define FRAME_BRIGHTNESS_AUTO (-1)      /* the frame's own day and night levels */

/* Call often; never waits. Signs in as soon as the network is up. */
void frame_poll(void);
/* Queue a change; brightness in percent. Changes made while one is on its way are merged. */
void frame_set(int mode, int picture, int brightness);
/* True once after a change could not be delivered. */
bool frame_take_failure(void);
/* False when secrets.h has no Firebase account. */
bool frame_configured(void);

#endif
