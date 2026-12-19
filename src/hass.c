/*
 * hass.c - Read a sensor state from the Home Assistant REST API
 *
 * A minimal HTTP/1.0 client on the lwIP raw TCP API. HTTP/1.0 keeps the
 * response simple: no chunked encoding, and the server closes the connection
 * when it is done, so everything up to the close is the response.
 *
 * Written in 2026 by Johan Kanflo
 *
 * To the extent possible under law, the author(s) have dedicated all copyright
 * and related and neighboring rights to this software to the public domain
 * worldwide. This software is distributed without any warranty.
 *
 * You should have received a copy of the CC0 Public Domain Dedication along
 * with this software. If not, see
 * <http://creativecommons.org/publicdomain/zero/1.0/>.
 *
 * SPDX-License-Identifier: CC0-1.0
 */

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pico/stdlib.h"
#include "pico/cyw43_arch.h"
#include "lwip/tcp.h"

#include "hass.h"

/* A state object with a handful of attributes is well under 1 KB. Only the
 * beginning is needed: "state" comes before "attributes". */
#define RESPONSE_MAX 2048
#define REQUEST_MAX  768

typedef enum { HTTP_BUSY, HTTP_DONE, HTTP_ERROR } http_state_t;

typedef struct {
    struct tcp_pcb *pcb;
    volatile http_state_t state;
    char request[REQUEST_MAX];
    size_t request_len;
    char response[RESPONSE_MAX];
    size_t response_len;
} http_t;

static http_t http;

static void http_err_cb(void *arg, err_t err)
{
    http_t *h = arg;
    printf("HTTP: connection error %d\n", err);
    h->pcb = NULL;              /* lwIP has already freed it */
    h->state = HTTP_ERROR;
}

static err_t http_recv_cb(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err)
{
    http_t *h = arg;

    if (!p) {                   /* Server closed: response complete */
        h->state = HTTP_DONE;
        return ERR_OK;
    }
    if (err != ERR_OK) {
        pbuf_free(p);
        h->state = HTTP_ERROR;
        return err;
    }

    size_t room = sizeof(h->response) - 1 - h->response_len;
    size_t n = p->tot_len < room ? p->tot_len : room;
    pbuf_copy_partial(p, &h->response[h->response_len], n, 0);
    h->response_len += n;

    tcp_recved(pcb, p->tot_len);
    pbuf_free(p);
    return ERR_OK;
}

static err_t http_connected_cb(void *arg, struct tcp_pcb *pcb, err_t err)
{
    http_t *h = arg;
    if (err != ERR_OK) {
        h->state = HTTP_ERROR;
        return err;
    }
    err = tcp_write(pcb, h->request, h->request_len, TCP_WRITE_FLAG_COPY);
    if (err == ERR_OK)
        err = tcp_output(pcb);
    if (err != ERR_OK) {
        printf("HTTP: send failed: %d\n", err);
        h->state = HTTP_ERROR;
    }
    return ERR_OK;
}

static void http_close(http_t *h)
{
    if (!h->pcb)
        return;
    tcp_arg(h->pcb, NULL);
    tcp_recv(h->pcb, NULL);
    tcp_err(h->pcb, NULL);
    if (tcp_close(h->pcb) != ERR_OK)
        tcp_abort(h->pcb);
    h->pcb = NULL;
}

/* Run the request in h->request against ip:port, response in h->response. */
static bool http_run(http_t *h, const ip_addr_t *ip, int port, uint32_t timeout_ms,
                     void (*poll)(void))
{
    h->response_len = 0;
    h->state = HTTP_BUSY;

    cyw43_arch_lwip_begin();
    h->pcb = tcp_new_ip_type(IP_GET_TYPE(ip));
    if (!h->pcb) {
        cyw43_arch_lwip_end();
        printf("HTTP: out of memory\n");
        return false;
    }
    tcp_arg(h->pcb, h);
    tcp_recv(h->pcb, http_recv_cb);
    tcp_err(h->pcb, http_err_cb);
    err_t err = tcp_connect(h->pcb, ip, port, http_connected_cb);
    cyw43_arch_lwip_end();

    if (err != ERR_OK) {
        printf("HTTP: connect failed: %d\n", err);
        cyw43_arch_lwip_begin();
        http_close(h);
        cyw43_arch_lwip_end();
        return false;
    }

    absolute_time_t deadline = make_timeout_time_ms(timeout_ms);
    while (h->state == HTTP_BUSY && !time_reached(deadline)) {
        cyw43_arch_poll();
        if (poll)
            poll();
        cyw43_arch_wait_for_work_until(make_timeout_time_ms(10));
    }
    if (h->state == HTTP_BUSY)
        printf("HTTP: timeout\n");

    cyw43_arch_lwip_begin();
    http_close(h);
    cyw43_arch_lwip_end();

    h->response[h->response_len] = '\0';
    return h->state == HTTP_DONE;
}

/* Find "key" in a JSON object and return a pointer to its string value
 * (after the opening quote), or NULL. */
static const char *json_string_value(const char *json, const char *key, size_t *len)
{
    char pattern[32];
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    const char *p = strstr(json, pattern);
    if (!p)
        return NULL;
    p += strlen(pattern);
    while (isspace((unsigned char)*p))
        p++;
    if (*p++ != ':')
        return NULL;
    while (isspace((unsigned char)*p))
        p++;
    if (*p++ != '"')
        return NULL;
    const char *end = strchr(p, '"');
    if (!end)
        return NULL;
    *len = (size_t)(end - p);
    return p;
}

bool hass_get_state(const ip_addr_t *ip, const char *host, int port,
                    const char *token, const char *entity_id,
                    float *value, uint32_t timeout_ms, void (*poll)(void))
{
    http_t *h = &http;

    int n = snprintf(h->request, sizeof(h->request),
                     "GET /api/states/%s HTTP/1.0\r\n"
                     "Host: %s:%d\r\n"
                     "Authorization: Bearer %s\r\n"
                     "Accept: application/json\r\n"
                     "Connection: close\r\n"
                     "\r\n",
                     entity_id, host, port, token);
    if (n < 0 || (size_t)n >= sizeof(h->request)) {
        printf("HASS: request too long\n");
        return false;
    }
    h->request_len = (size_t)n;

    if (!http_run(h, ip, port, timeout_ms, poll))
        return false;

    int status = 0;
    if (sscanf(h->response, "HTTP/%*d.%*d %d", &status) != 1) {
        printf("HASS: bad response\n");
        return false;
    }
    const char *body = strstr(h->response, "\r\n\r\n");
    if (status != 200) {
        /* 401: wrong token. 404 with "Entity not found": no such entity.
         * Another 404 body means another web server answered. */
        printf("HASS: HTTP status %d for GET http://%s:%d/api/states/%s (%s): %.100s\n",
               status, host, port, entity_id, ipaddr_ntoa(ip),
               body ? body + 4 : "");
        return false;
    }

    size_t len;
    const char *state = body ? json_string_value(body, "state", &len) : NULL;
    if (!state) {
        printf("HASS: no state in response\n");
        return false;
    }

    char buf[24];
    if (len >= sizeof(buf))
        len = sizeof(buf) - 1;
    memcpy(buf, state, len);
    buf[len] = '\0';

    char *end;
    float v = strtof(buf, &end);
    if (end == buf || *end != '\0' || !isfinite(v)) {
        printf("HASS: %s is \"%s\", not a number\n", entity_id, buf);
        return false;
    }
    *value = v;
    return true;
}
