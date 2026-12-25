#include "frame.h"
#include "hw.h"
#include "wifi.h"
#include "secrets.h"
#include <stdio.h>
#include <string.h>

#ifndef FIREBASE_PROJECT_ID
#define FIREBASE_PROJECT_ID     ""
#define FIREBASE_API_KEY        ""
#define FIREBASE_VOICE_EMAIL    ""
#define FIREBASE_VOICE_PASSWORD ""
#endif

#define AUTH_HOST   "identitytoolkit.googleapis.com"
#define DATA_HOST   "firestore.googleapis.com"
#define DOCUMENTS   "projects/" FIREBASE_PROJECT_ID "/databases/(default)/documents"
#define TOKEN_MS    (50U * 60U * 1000U)     /* tokens last an hour */
#define RETRY_MS    30000U
#define GIVE_UP_MS  20000U

typedef enum { IDLE, SIGNING_IN, SENDING } job_t;

static job_t job;
static char token[1600];
static uint32_t token_since, retry_at;
static bool waiting, failure, retry_wait;
static uint32_t waiting_since;
static int want_mode = FRAME_KEEP, want_picture = FRAME_KEEP, want_brightness = FRAME_KEEP;
static char json[768];

bool frame_configured(void) { return FIREBASE_VOICE_EMAIL[0] != 0; }

bool frame_take_failure(void)
{
    bool was = failure;
    failure = false;
    return was;
}

void frame_set(int mode, int picture, int brightness)
{
    if (mode != FRAME_KEEP) want_mode = mode;
    if (picture != FRAME_KEEP) want_picture = picture;
    if (brightness != FRAME_KEEP) want_brightness = brightness;
    waiting = true;
    waiting_since = millis();
    retry_wait = false;
}

static void give_up(const char *why, int status)
{
    log_printf("[frame] %s (HTTP %d)\n", why, status);
    if (waiting) failure = true;
    waiting = false;
    want_mode = want_picture = want_brightness = FRAME_KEEP;
}

static void escaped(char *out, size_t size, const char *in)
{
    size_t n = 0;
    for (; *in && n + 3 < size; ++in) {
        if (*in == '"' || *in == '\\') out[n++] = '\\';
        out[n++] = *in;
    }
    out[n] = 0;
}

static void sign_in(void)
{
    char email[100], password[140];
    escaped(email, sizeof(email), FIREBASE_VOICE_EMAIL);
    escaped(password, sizeof(password), FIREBASE_VOICE_PASSWORD);
    snprintf(json, sizeof(json), "{\"email\":\"%s\",\"password\":\"%s\",\"returnSecureToken\":true}", email, password);
    if (wifi_post(AUTH_HOST, "/v1/accounts:signInWithPassword?key=" FIREBASE_API_KEY, NULL, json)) job = SIGNING_IN;
}

static void field(char *fields, char *paths, size_t size, const char *name, int value)
{
    size_t f = strlen(fields), p = strlen(paths);
    snprintf(fields + f, size - f, "%s\"%s\":{\"integerValue\":\"%d\"}", f ? "," : "", name, value);
    snprintf(paths + p, size - p, "%s\"%s\"", p ? "," : "", name);
}

static void send_change(void)
{
    char fields[200] = "", paths[200] = "";
    if (want_mode != FRAME_KEEP) field(fields, paths, sizeof(fields), "mode", want_mode);
    if (want_picture != FRAME_KEEP) field(fields, paths, sizeof(fields), "picture", want_picture);
    if (want_brightness != FRAME_KEEP) field(fields, paths, sizeof(fields), "brightness", want_brightness);
    /* The frame applies the document when "seq" changes. */
    int n = snprintf(json, sizeof(json),
        "{\"writes\":[{\"update\":{\"name\":\"" DOCUMENTS "/digiframe/control\",\"fields\":{%s}},"
        "\"updateMask\":{\"fieldPaths\":[%s]},"
        "\"updateTransforms\":[{\"fieldPath\":\"seq\",\"increment\":{\"integerValue\":\"1\"}}]}]}", fields, paths);
    if (n <= 0 || (size_t)n >= sizeof(json)) { give_up("request too long", 0); return; }
    if (wifi_post(DATA_HOST, "/v1/" DOCUMENTS ":commit", token, json)) {
        job = SENDING;
        waiting = false;
        want_mode = want_picture = want_brightness = FRAME_KEEP;
    }
}

static bool take_token(const char *body)
{
    const char *p = strstr(body, "\"idToken\"");
    if (!p || !(p = strchr(p + 9, '"'))) return false;
    const char *end = strchr(++p, '"');
    if (!end || (size_t)(end - p) >= sizeof(token)) return false;
    memcpy(token, p, (size_t)(end - p));
    token[end - p] = 0;
    token_since = millis();
    return true;
}

void frame_poll(void)
{
    if (!frame_configured()) {              /* no frame: the green LED is the only lamp */
        waiting = false;
        return;
    }
    if (job != IDLE) {
        const char *body;
        int status = wifi_post_result(&body);
        if (status == WIFI_BUSY) return;
        if (job == SIGNING_IN) {
            memset(json, 0, sizeof(json));      /* held the password */
            if (status == 200 && take_token(body)) log_printf("[frame] signed in\n");
            else { give_up("sign-in failed", status); retry_at = millis() + RETRY_MS; retry_wait = true; }
        } else if (status == 200) {
            log_printf("[frame] command delivered\n");
        } else {
            token[0] = 0;
            log_printf("[frame] command refused or lost (HTTP %d)%s\n", status, status == 403 ? ": check firestore.rules" : "");
            failure = true;
        }
        job = IDLE;
        return;
    }
    if (waiting && millis() - waiting_since > GIVE_UP_MS) { give_up("no connection", 0); return; }
    if (retry_wait) { if ((int32_t)(millis() - retry_at) < 0) return; retry_wait = false; }
    if (wifi_state() != WIFI_ONLINE) return;
    if (!token[0] || millis() - token_since > TOKEN_MS) sign_in();
    else if (waiting) send_change();
}
