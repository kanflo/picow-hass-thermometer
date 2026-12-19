/*
 * hass.h - Read a sensor state from the Home Assistant REST API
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

#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "lwip/ip_addr.h"

/*
 * GET http://<host>:<port>/api/states/<entity_id> with a long-lived access
 * token and parse the entity's "state" as a number. Blocks (while polling
 * the network stack) for at most timeout_ms. Returns false on any network or
 * HTTP error, or when the state isn't a number ("unavailable", "unknown").
 * poll (may be NULL) is called about every 10 ms while waiting.
 */
bool hass_get_state(const ip_addr_t *ip, const char *host, int port,
                    const char *token, const char *entity_id,
                    float *value, uint32_t timeout_ms, void (*poll)(void));
