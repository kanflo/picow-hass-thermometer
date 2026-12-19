/*
 * settings.c - Settings kept in flash across power cycles
 *
 * The last 4 KB sector of flash holds up to 16 records, one per 256 byte
 * page. Each save writes the next empty page; the newest valid record is the
 * current one. The sector is only erased when all pages are used, which
 * spreads the wear: flash survives about 100000 erases.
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

#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"
#include "pico/flash.h"
#include "hardware/flash.h"

#include "settings.h"

#define SETTINGS_OFFSET  (PICO_FLASH_SIZE_BYTES - FLASH_SECTOR_SIZE)
#define PAGES            ((int)(FLASH_SECTOR_SIZE / FLASH_PAGE_SIZE))
#define MAGIC            0x53435254u    /* "SCRT" */

typedef struct {
    uint32_t magic;
    uint8_t brightness;
    uint8_t flipped;
    uint8_t reserved[2];
    uint32_t check;                     /* ~ of the words before it */
} record_t;

static uint32_t record_check(const record_t *r)
{
    uint32_t w[2];
    memcpy(w, r, sizeof(w));
    return ~(w[0] ^ w[1]);
}

static const record_t *page(int i)
{
    return (const record_t *)(XIP_BASE + SETTINGS_OFFSET + i * FLASH_PAGE_SIZE);
}

static bool page_valid(int i)
{
    const record_t *r = page(i);
    return r->magic == MAGIC && r->check == record_check(r);
}

static bool page_empty(int i)
{
    const uint8_t *p = (const uint8_t *)page(i);
    for (unsigned j = 0; j < FLASH_PAGE_SIZE; j++)
        if (p[j] != 0xFF)
            return false;
    return true;
}

bool settings_load(settings_t *s)
{
    for (int i = PAGES - 1; i >= 0; i--) {
        if (page_valid(i)) {
            s->brightness = page(i)->brightness;
            s->flipped = page(i)->flipped;
            return true;
        }
    }
    return false;
}

typedef struct {
    int page;
    bool erase;
    uint8_t data[FLASH_PAGE_SIZE];
} write_job_t;

/* Called by flash_safe_execute() with interrupts disabled. */
static void do_write(void *arg)
{
    write_job_t *job = arg;
    if (job->erase)
        flash_range_erase(SETTINGS_OFFSET, FLASH_SECTOR_SIZE);
    flash_range_program(SETTINGS_OFFSET + job->page * FLASH_PAGE_SIZE,
                        job->data, FLASH_PAGE_SIZE);
}

bool settings_save(const settings_t *s)
{
    static write_job_t job;

    job.page = -1;
    for (int i = 0; i < PAGES; i++) {
        if (page_empty(i)) {
            job.page = i;
            break;
        }
    }
    job.erase = job.page < 0;
    if (job.erase)
        job.page = 0;

    record_t r = {
        .magic = MAGIC,
        .brightness = s->brightness,
        .flipped = s->flipped,
    };
    r.check = record_check(&r);
    memset(job.data, 0xFF, sizeof(job.data));
    memcpy(job.data, &r, sizeof(r));

    int err = flash_safe_execute(do_write, &job, 100);
    if (err != PICO_OK) {
        printf("Saving settings failed: %d\n", err);
        return false;
    }
    if (!page_valid(job.page)) {
        printf("Saving settings failed: readback mismatch\n");
        return false;
    }
    printf("Settings saved (page %d%s)\n", job.page, job.erase ? ", sector erased" : "");
    return true;
}
