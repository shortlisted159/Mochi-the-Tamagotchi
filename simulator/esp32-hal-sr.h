#pragma once
// simulator stand-in for Espressif's speech recognizer: tests call the event callback directly
#include <cstddef>
typedef int esp_err_t;
#ifndef ESP_OK
#define ESP_OK 0
#endif
#define pdMS_TO_TICKS(x) (x)
typedef struct sr_cmd_t { int command_id; char str[256]; } sr_cmd_t;
typedef enum { SR_EVENT_WAKEWORD, SR_EVENT_WAKEWORD_CHANNEL, SR_EVENT_COMMAND, SR_EVENT_TIMEOUT, SR_EVENT_MAX } sr_event_t;
typedef enum { SR_MODE_OFF, SR_MODE_WAKEWORD, SR_MODE_COMMAND, SR_MODE_MAX } sr_mode_t;
typedef enum { SR_CHANNELS_MONO, SR_CHANNELS_STEREO, SR_CHANNELS_TRIPLE, SR_CHANNELS_QUAD, SR_CHANNELS_MAX } sr_channels_t;
typedef void (*sr_event_cb)(void *arg, sr_event_t event, int command_id, int phrase_id);
typedef esp_err_t (*sr_fill_cb)(void *arg, void *out, size_t len, size_t *bytes_read, uint32_t timeout_ms);
extern int SIM_SR_MODE, SIM_SR_PAUSED;
inline esp_err_t sr_start(sr_fill_cb, void*, sr_channels_t, sr_mode_t m, const char*, const sr_cmd_t*, size_t, sr_event_cb, void*) { SIM_SR_MODE=m; return ESP_OK; }
inline esp_err_t sr_stop(void) { return ESP_OK; }
inline esp_err_t sr_pause(void) { SIM_SR_PAUSED=1; return ESP_OK; }
inline esp_err_t sr_resume(void) { SIM_SR_PAUSED=0; return ESP_OK; }
inline esp_err_t sr_set_mode(sr_mode_t m) { SIM_SR_MODE=m; return ESP_OK; }
