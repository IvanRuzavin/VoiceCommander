/*
 * VoiceCommander: an offline voice assistant for the VK-RA8M1 voice kit.
 *
 *   "Эй, Сова"                -> "Слушаю", blue LED on: listening for a command
 *   "Рамка, ..."              -> a command for the SoVa DigiFrame:
 *       "включить" / "выключить"          on / dark (the green LED follows)
 *       "ярче" / "тускнее"                brightness
 *       "часы" "погода" "воздух"          screens
 *       "сердце" / "следующая картинка"   the heart / the next picture
 *   "Помощь"                  -> says what it understands
 *   "Отмена"                  -> cancel
 *
 * The board does not listen while it speaks. Button S1 replaces the wake word.
 */
#include "audio.h"
#include "frame.h"
#include "hw.h"
#include "kws.h"
#include "kws_model.h"
#include "replies.h"
#include "wifi.h"
#include <string.h>

#define HOPS_PER_RUN        3U      /* the network runs every 60 ms */
#define FULL_WINDOW         (KWS_FRAMES / HOPS_PER_RUN + 1U) /* runs until the network's window holds only fresh audio */
#define SMOOTH              4       /* results averaged before deciding */
#define WAKE_THRESHOLD      0.60f
#define COMMAND_THRESHOLD   0.60f
#define FRAME_THRESHOLD     0.30f   /* "рамка": may be cut short by the word after it */
#define FRAME_MS            3500U   /* how long after "рамка" its command may come */
#define LISTEN_MS           5000U
#define ECHO_TAIL_MS        250U    /* room echo after a reply */

#define REPLY_DELAY_MS      500U    /* words are recognized before they are finished: let people end */

#define SAY(name) say_later(reply_##name, sizeof(reply_##name))

static float recent[SMOOTH][KWS_CLASSES];
static unsigned recent_next, results;
static float smoothed[KWS_CLASSES];

static bool listening, frame_named, lamp_on = true;
static uint32_t frame_since, listen_since, quiet_until;
static uint8_t brightness = 10;

static const uint8_t *pending_reply;
static size_t pending_size;
static uint32_t pending_since;

static void say_later(const uint8_t *reply, size_t size)
{
    pending_reply = reply;
    pending_size = size;
    pending_since = millis();
}

static void forget_audio(void)
{
    audio_discard();
    kws_reset();
    memset(recent, 0, sizeof(recent));
    results = 0;
}

/* The green LED shows what was asked of the frame. */
static void lamp_update(void) { lamp_set(lamp_on ? brightness : 0); }

/* The frame's day level has only four steps, so each command moves it by a quarter. */
static void change_brightness(int step)
{
    static const uint8_t led[] = { 2, 5, 7, 10 };
    static int quarter = 4;
    if (!lamp_on) { lamp_on = true; } else { quarter += step; }
    quarter = quarter < 1 ? 1 : quarter > 4 ? 4 : quarter;
    brightness = led[quarter - 1];
    frame_set(FRAME_KEEP, FRAME_KEEP, quarter == 4 ? FRAME_BRIGHTNESS_AUTO : quarter * 25);
}

static void show(int mode, int picture)
{
    frame_set(mode, picture, lamp_on ? FRAME_KEEP : FRAME_BRIGHTNESS_AUTO);     /* wake it if it was off */
    lamp_on = true;
}

static void start_listening(void)
{
    listening = true;
    frame_named = false;
    pin_write(PIN_LED_BLUE, true);
    SAY(yes);
}

static void stop_listening(void)
{
    listening = false;
    pin_write(PIN_LED_BLUE, false);
}

/* What the DigiFrame does; needs "рамка" first. */
static bool run_frame_command(int word)
{
    static int picture = PICTURE_HEART;
    switch (word) {
    case KW_VKLYUCHIT: lamp_on = true; frame_set(FRAME_KEEP, FRAME_KEEP, FRAME_BRIGHTNESS_AUTO); SAY(light_on); break;
    case KW_VYKLYUCHIT: lamp_on = false; frame_set(FRAME_KEEP, FRAME_KEEP, 0); SAY(light_off); break;
    case KW_YARCHE: change_brightness(+1); SAY(brighter); break;
    case KW_TUSKNEE: change_brightness(-1); SAY(dimmer); break;
    case KW_CHASY: show(FRAME_CLOCK, FRAME_KEEP); SAY(clock); break;
    case KW_POGODA: show(FRAME_WEATHER, FRAME_KEEP); SAY(weather); break;
    case KW_VOZDUKH: show(FRAME_AIR, FRAME_KEEP); SAY(air); break;
    case KW_SERDTSE: picture = PICTURE_HEART; show(FRAME_PICTURE, picture); SAY(heart); break;
    case KW_KARTINKA: picture = (picture + 1) % PICTURE_COUNT; show(FRAME_PICTURE, picture); SAY(picture); break;
    default:      return false;
    }
    lamp_update();
    log_printf("[lamp] %s, brightness %u/10\n", lamp_on ? "on" : "off", brightness);
    return true;
}

/* Average the last results; returns the best word. */
static int decide(const float *probs)
{
    memcpy(recent[recent_next], probs, sizeof(recent[0]));
    recent_next = (recent_next + 1U) % SMOOTH;
    results++;
    int best = 0;
    for (int k = 0; k < KWS_CLASSES; ++k) {
        smoothed[k] = 0.0f;
        for (int i = 0; i < SMOOTH; ++i) smoothed[k] += recent[i][k] / SMOOTH;
        if (smoothed[k] > smoothed[best]) best = k;
    }
    return best;
}

static void handle_result(const float *probs)
{
    int word = decide(probs);
    float p = smoothed[word];
    if (results < FULL_WINDOW) return;
    if (!listening) {
        if (word == KW_EY_SOVA && p > WAKE_THRESHOLD) {
            log_printf("[wake] ey_sova %d%%\n", (int)(p * 100));
            start_listening();
        }
        return;
    }
    if (smoothed[KW_RAMKA] > FRAME_THRESHOLD) {
        if (!frame_named) log_printf("[command] ramka %d%%\n", (int)(smoothed[KW_RAMKA] * 100));
        frame_named = true;
        frame_since = listen_since = millis();
    }
    if (frame_named && millis() - frame_since > FRAME_MS) frame_named = false;
    if (p > COMMAND_THRESHOLD) {
        if (word == KW_POMOSHCH) {
            log_printf("[command] pomoshch %d%%\n", (int)(p * 100));
            frame_named = false;
            SAY(help);              /* and keep listening for the command */
            return;
        }
        if (word == KW_OTMENA || (frame_named && run_frame_command(word))) {
            log_printf("[command] %s %d%%\n", kws_labels[word], (int)(p * 100));
            if (word == KW_OTMENA) SAY(okay);
            stop_listening();
            return;
        }
    }
    if (millis() - listen_since > LISTEN_MS) {
        log_printf("[command] nothing recognized\n");
        stop_listening();
        SAY(sorry);
    }
}

/* Console test: 'k' + KWS_SAMPLES mu-law bytes -> one recognition result. */
static void test_clip(void)
{
    static float hop[KWS_HOP];
    uint32_t start = millis();
    kws_reset();
    for (unsigned n = 0; n < KWS_SAMPLES;) {
        int c = console_getc();
        if (c < 0) { if (millis() - start > 4000) { log_printf("clip timeout %u\n", n); return; } continue; }
        /* The first analysis window is 480 samples: start the hops 160 early. */
        hop[(n + 160U) % KWS_HOP] = mulaw_decode((uint8_t)c);
        if (((++n + 160U) % KWS_HOP) == 0U) kws_feed(hop);
    }
    uint32_t t = DWT->CYCCNT;
    const float *p = kws_run();
    t = DWT->CYCCNT - t;
    int best = 0;
    for (int k = 0; k < KWS_CLASSES; ++k) if (p[k] > p[best]) best = k;
    log_printf("clip %s %d us=%lu\n", kws_labels[best], (int)(p[best] * 1000), (unsigned long)(t / 480U));
}

/* Console: 'r' records 20 s from the microphone (blue LED on), then sends it as 16-bit
 * samples. Used to collect voices and the room's own background noise for training. */
static void record(void)
{
    static int16_t take[320000];
    static audio_frame_t f[KWS_HOP];
    size_t n = 0;
    pin_write(PIN_LED_BLUE, true);
    audio_discard();
    while (n < 320000U) {
        size_t want = 320000U - n < KWS_HOP ? 320000U - n : KWS_HOP, got = audio_read(f, want);
        for (size_t i = 0; i < got; ++i) take[n++] = (int16_t)(((int32_t)f[i].left + f[i].right) / 2);
    }
    pin_write(PIN_LED_BLUE, false);
    log_printf("record %u\n", (unsigned)sizeof(take));
    console_write(take, sizeof(take));
}

int main(void)
{
    hw_init();
    log_printf("\nVoiceCommander, built %s %s\n", __DATE__, __TIME__);
    if (!audio_init()) {
        log_printf("Audio codec not found: is the MIC board plugged into J7?\n");
        for (;;) { pin_write(PIN_LED_RED, (millis() / 250U) & 1U); }
    }
    wifi_init();
    lamp_update();
    kws_reset();
    log_printf("Say \"Ey, Sova\", then a command (see README.md).\n");
    SAY(ready);

    static audio_frame_t frames[KWS_HOP];
    static float hop[KWS_HOP];
    size_t filled = 0;
    unsigned hops = 0;
    bool speaking = true, button_was = false;

    for (;;) {
        wifi_poll();
        frame_poll();
        if (!listening && !pending_reply && !audio_playing() && frame_take_failure()) SAY(offline);

        int c = console_getc();
        if (c == 'k') { test_clip(); forget_audio(); }
        if (c == 'r') { record(); forget_audio(); }
        if (c == 'w' && !listening) start_listening();
        bool button = !pin_read(PIN_BUTTON);
        if (button && !button_was && !listening) start_listening();
        button_was = button;

        if (pending_reply && millis() - pending_since >= REPLY_DELAY_MS) {
            audio_play(pending_reply, pending_size);
            pending_reply = NULL;
        }
        if (pending_reply || audio_playing()) {
            speaking = true;
            quiet_until = millis() + ECHO_TAIL_MS;
            audio_discard();
            continue;
        }
        if (speaking) {
            audio_discard();
            if ((int32_t)(millis() - quiet_until) < 0) continue;
            speaking = false;
            filled = 0;
            forget_audio();
            listen_since = millis();
        }

        filled += audio_read(frames + filled, KWS_HOP - filled);
        if (filled < KWS_HOP) { __WFI(); continue; }
        filled = 0;
        for (unsigned i = 0; i < KWS_HOP; ++i) hop[i] = 0.5f * ((float)frames[i].left + (float)frames[i].right);
        kws_feed(hop);
        if (++hops % HOPS_PER_RUN == 0U) handle_result(kws_run());
    }
}
