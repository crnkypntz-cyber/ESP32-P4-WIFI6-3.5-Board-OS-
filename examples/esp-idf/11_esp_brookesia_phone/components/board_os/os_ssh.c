// SPDX-License-Identifier: Apache-2.0
#include "os_ssh.h"
#include "os_config.h"
#include "esp_log.h"

static const char *TAG = "os_ssh";
static os_ssh_state_t s_state = OS_SSH_DISCONNECTED;
static char s_ring[OS_SSH_TERM_RING_BYTES];
static size_t s_head = 0;
static size_t s_tail = 0;

esp_err_t os_ssh_init(void)
{
    s_state = OS_SSH_DISCONNECTED;
    os_ssh_term_clear();
    ESP_LOGI(TAG, "SSH client terminal buffer initialized (%u KiB static)",
             (unsigned)(OS_SSH_TERM_RING_BYTES / 1024U));
    return ESP_OK;
}

os_ssh_state_t os_ssh_get_state(void)
{
    return s_state;
}

size_t os_ssh_term_write(const char *data, size_t len)
{
    if (!data || len == 0) {
        return 0;
    }
    size_t written = 0;
    for (size_t i = 0; i < len; i++) {
        size_t next = (s_head + 1U) % OS_SSH_TERM_RING_BYTES;
        if (next == s_tail) {
            s_tail = (s_tail + 1U) % OS_SSH_TERM_RING_BYTES;
        }
        s_ring[s_head] = data[i];
        s_head = next;
        written++;
    }
    return written;
}

size_t os_ssh_term_read(char *out, size_t max_len)
{
    if (!out || max_len == 0) {
        return 0;
    }
    size_t read = 0;
    while (read < max_len && s_tail != s_head) {
        out[read++] = s_ring[s_tail];
        s_tail = (s_tail + 1U) % OS_SSH_TERM_RING_BYTES;
    }
    return read;
}

void os_ssh_term_clear(void)
{
    s_head = 0;
    s_tail = 0;
}
