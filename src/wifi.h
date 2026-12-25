/*
 * WiFi ESP Click (ESP-AT, 115200) on the PMOD connector J5.
 * Everything runs from wifi_poll(): no call here ever waits for the modem.
 */
#ifndef VC_WIFI_H
#define VC_WIFI_H

#include <stdbool.h>

typedef enum { WIFI_ABSENT, WIFI_STARTING, WIFI_JOINING, WIFI_ONLINE } wifi_state_t;

void wifi_init(void);
void wifi_poll(void);
wifi_state_t wifi_state(void);
const char *wifi_ip(void);

/*
 * One HTTPS POST at a time, with a JSON body, TLS on the ESP8266. The strings must stay
 * valid until it is done. Returns false when offline or busy.
 */
bool wifi_post(const char *host, const char *path, const char *bearer, const char *json);
/* WIFI_BUSY while it runs, then the HTTP status once, 0 if there was no answer. */
#define WIFI_BUSY (-1)
int wifi_post_result(const char **body);

#endif
