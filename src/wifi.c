#include "wifi.h"
#include "hw.h"
#include "uart.h"
#include "secrets.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define EVENT_SCI3_RXI  0x139
#define PIN_ESP_RST     PIN(4, 14)      /* J5 pin 8 */
#define PIN_ESP_EN      PIN(4, 13)      /* J5 pin 9 */
#define RETRY_MS        30000U

typedef enum { S_RESET, S_BOOT, S_AT, S_ECHO, S_MODE, S_JOIN, S_ADDR, S_ONLINE, S_CHECK, S_WAIT,
               S_CLOSE, S_SNI, S_CONNECT, S_PROMPT, S_SENT, S_ANSWER } step_t;

static uart_t esp;
static uint8_t esp_ring[4096];
static void esp_isr(void) { uart_isr(&esp); }

static step_t step;
static uint32_t since, timeout;
static unsigned tries;
static wifi_state_t state = WIFI_STARTING;
static bool absent_logged;
static char reply[512];
static size_t reply_len;
static char ip[16];

#define SEND_MAX 2048U          /* ESP-AT limit for one AT+CIPSEND */
static const char *post_host;
static char request[3072];
static size_t request_len, request_sent;
static bool post_active, post_done;
static int post_status;

/* Received data arrives as "+IPD,<n>:<n bytes>" between the modem's own messages. */
static char answer[6144];
static size_t answer_len, ipd_left;
static unsigned ipd_state, ipd_size;    /* 0..4: characters of "+IPD," seen, 5: reading the size */

static void enter(step_t next, uint32_t limit_ms, const char *command)
{
    step = next;
    since = millis();
    timeout = limit_ms;
    uart_flush_rx(&esp);
    reply_len = 0;
    reply[0] = 0;
    if (command) {
        uart_write(&esp, command, strlen(command));
        uart_write(&esp, "\r\n", 2);
    }
}

static void received(char c)
{
    static const char tag[] = "+IPD,";
    if (ipd_left) {
        if (answer_len + 1 < sizeof(answer)) answer[answer_len++] = c;
        ipd_left--;
        return;
    }
    if (ipd_state == 5) {
        if (c >= '0' && c <= '9') { ipd_size = ipd_size * 10U + (unsigned)(c - '0'); return; }
        ipd_state = 0;
        if (c == ':') { ipd_left = ipd_size; return; }
    }
    if (c == tag[ipd_state]) { if (++ipd_state == 5) ipd_size = 0; }
    else ipd_state = c == tag[0];
    if (reply_len + 1 >= sizeof(reply)) {
        memmove(reply, reply + sizeof(reply) / 2, reply_len - sizeof(reply) / 2);
        reply_len -= sizeof(reply) / 2;
    }
    reply[reply_len++] = c ? c : ' ';
    reply[reply_len] = 0;
}

/* Undo "Transfer-Encoding: chunked" in place. */
static void dechunk(char *body)
{
    char *in = body, *out = body, *end = answer + answer_len;
    while (in < end) {
        char *after;
        size_t n = strtoul(in, &after, 16);
        char *line = strstr(after, "\r\n");
        if (after == in || !line || n == 0) break;
        in = line + 2;
        if (n > (size_t)(end - in)) n = (size_t)(end - in);
        memmove(out, in, n);
        out += n;
        in += n + 2;
    }
    *out = 0;
}

static char *answer_body(void)
{
    answer[answer_len] = 0;
    char *gap = strstr(answer, "\r\n\r\n");
    return gap ? gap + 4 : NULL;
}

static void post_finish(int status)
{
    post_active = false;
    post_done = true;
    post_status = status;
    if (!status) log_printf("[wifi] no answer from %s (step %d)\n", post_host, (int)step);
    enter(S_ONLINE, 60000, NULL);
}

static void send_piece(void)
{
    char line[32];
    size_t n = request_len - request_sent;
    snprintf(line, sizeof(line), "AT+CIPSEND=%u", (unsigned)(n > SEND_MAX ? SEND_MAX : n));
    enter(S_PROMPT, 7000, line);
}

bool wifi_post(const char *host, const char *path, const char *bearer, const char *json)
{
    if (state != WIFI_ONLINE || step != S_ONLINE || post_active) return false;
    int n = snprintf(request, sizeof(request),
                     "POST %s HTTP/1.1\r\nHost: %s\r\nConnection: close\r\n%s%s%s"
                     "Content-Type: application/json\r\nContent-Length: %u\r\n\r\n%s",
                     path, host, bearer ? "Authorization: Bearer " : "", bearer ? bearer : "", bearer ? "\r\n" : "",
                     (unsigned)strlen(json), json);
    if (n <= 0 || (size_t)n >= sizeof(request)) return false;
    request_len = (size_t)n;
    request_sent = 0;
    post_host = host;
    post_active = true;
    post_done = false;
    enter(S_CLOSE, 1500, "AT+CIPCLOSE");
    return true;
}

int wifi_post_result(const char **body)
{
    if (!post_done) return WIFI_BUSY;
    post_done = false;
    char *b = post_status ? answer_body() : NULL;
    if (b) {
        for (char *p = answer; p < b; ++p) {
            if (strncasecmp(p, "transfer-encoding: chunked", 26) == 0) { dechunk(b); break; }
        }
    }
    *body = b ? b : "";
    return post_status;
}

static void quoted(char *out, size_t size, const char *text)
{
    /* ESP-AT wants " , and \ escaped inside a quoted parameter. */
    size_t n = 0;
    for (; *text && n + 3 < size; ++text) {
        if (*text == '"' || *text == ',' || *text == '\\') out[n++] = '\\';
        out[n++] = *text;
    }
    out[n] = 0;
}

static void join(void)
{
    char ssid[70], password[134], line[224];
    quoted(ssid, sizeof(ssid), WIFI_SSID);
    quoted(password, sizeof(password), WIFI_PASSWORD);
    snprintf(line, sizeof(line), "AT+CWJAP=\"%s\",\"%s\"", ssid, password);
    state = WIFI_JOINING;
    enter(S_JOIN, 35000, line);
}

void wifi_init(void)
{
    pin_config(PIN_ESP_RST, PFS_OUT);
    pin_config(PIN_ESP_EN, PFS_OUT);
    R_MSTP->MSTPCRB &= ~(1U << 28);             /* SCI3 */
    (void)R_MSTP->MSTPCRB;
    pin_config(PIN(4, 9), PFS_PERIPH(5) | PFS_HIGH);
    pin_config(PIN(4, 8), PFS_PERIPH(5) | PFS_PULLUP);
    uart_init(&esp, (R_SCI_B0_Type *)R_SCI_B3_BASE, 115200, EVENT_SCI3_RXI,
              esp_isr, esp_ring, sizeof(esp_ring));
    step = S_RESET;
    since = millis();
}

wifi_state_t wifi_state(void) { return state; }
const char *wifi_ip(void) { return ip; }

static void fail(const char *what)
{
    if (state != WIFI_ABSENT || !absent_logged) log_printf("[wifi] %s\n", what);
    state = strncmp(what, "no answer", 9) ? WIFI_STARTING : WIFI_ABSENT;
    absent_logged = state == WIFI_ABSENT;
    ip[0] = 0;
    if (post_active) { post_active = false; post_done = true; post_status = 0; }
    enter(S_WAIT, RETRY_MS, NULL);
}

void wifi_poll(void)
{
    char chunk[64];
    size_t got = uart_read(&esp, chunk, sizeof(chunk));
    for (size_t i = 0; i < got; ++i) received(chunk[i]);
    bool ok = strstr(reply, "OK\r\n") != NULL;
    bool bad = strstr(reply, "ERROR\r\n") || strstr(reply, "FAIL\r\n");
    bool late = millis() - since > timeout;

    switch (step) {
    case S_RESET:
        pin_write(PIN_ESP_RST, false);
        pin_write(PIN_ESP_EN, true);
        if (millis() - since < 100) break;
        pin_write(PIN_ESP_RST, true);
        tries = 0;
        enter(S_BOOT, 1500, NULL);
        break;
    case S_BOOT:
        if (late) enter(S_AT, 1000, "AT");
        break;
    case S_AT:
        if (ok) enter(S_ECHO, 1500, "ATE0");
        else if (late && ++tries < 5) enter(S_AT, 1000, "AT");
        else if (late) fail("no answer from the WiFi ESP Click; voice works without it");
        break;
    case S_ECHO:
        if (ok || bad || late) enter(S_MODE, 2500, "AT+CWMODE=1");
        break;
    case S_MODE:
        if (ok) { log_printf("[wifi] click found, joining\n"); join(); }
        else if (bad || late) fail("cannot select station mode");
        break;
    case S_JOIN:
        if (ok) enter(S_ADDR, 3000, "AT+CIFSR");
        else if (bad || late) fail("could not join the network");
        break;
    case S_ADDR:
        if (ok) {
            const char *p = strstr(reply, "STAIP,\"");
            if (p) sscanf(p + 7, "%15[0-9.]", ip);
            state = WIFI_ONLINE;
            log_printf("[wifi] online, address %s\n", ip);
            enter(S_ONLINE, 60000, NULL);
        } else if (bad || late) fail("no address");
        break;
    case S_ONLINE:
        if (late) enter(S_CHECK, 3000, "AT+CWJAP?");
        break;
    case S_CHECK:
        if (ok && strstr(reply, "+CWJAP:")) enter(S_ONLINE, 60000, NULL);
        else if (ok || bad || late) fail("connection lost");
        break;
    case S_CLOSE: {
        char line[80];
        if (!(ok || bad || late)) break;
        snprintf(line, sizeof(line), "AT+CIPSSLCSNI=\"%s\"", post_host);
        enter(S_SNI, 1500, line);
        break;
    }
    case S_SNI: {
        char line[80];
        if (!(ok || bad || late)) break;
        snprintf(line, sizeof(line), "AT+CIPSTART=\"SSL\",\"%s\",443", post_host);
        enter(S_CONNECT, 20000, line);
        break;
    }
    case S_CONNECT:
        if (ok && !strstr(reply, "CLOSED")) {
            answer_len = ipd_left = 0;
            ipd_state = 0;
            send_piece();
        } else if (ok || bad || late) post_finish(0);
        break;
    case S_PROMPT:
        if (strchr(reply, '>')) {
            size_t n = request_len - request_sent;
            if (n > SEND_MAX) n = SEND_MAX;
            enter(S_SENT, 10000, NULL);
            uart_write(&esp, request + request_sent, n);
            request_sent += n;
        } else if (bad || late) post_finish(0);
        break;
    case S_SENT:
        if (strstr(reply, "SEND OK")) {
            if (request_sent < request_len) send_piece();
            else { step = S_ANSWER; since = millis(); timeout = 15000; }
        } else if (bad || late) post_finish(0);
        break;
    case S_ANSWER:
        /* "Connection: close" makes the server end the answer by closing. */
        if ((strstr(reply, "CLOSED") && !ipd_left) || late) {
            int status = 0;
            answer[answer_len] = 0;
            sscanf(answer, "HTTP/1.%*d %d", &status);
            post_finish(status);
        }
        break;
    case S_WAIT:
        if (late) { step = S_RESET; since = millis(); }
        break;
    }
}
