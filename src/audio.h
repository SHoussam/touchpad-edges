#ifndef TOUCHPAD_EDGES_AUDIO_H
#define TOUCHPAD_EDGES_AUDIO_H

#include <stdbool.h>
#include <stdint.h>

bool audio_init(void);
void audio_shutdown(void);
void audio_set_volume(int pct, bool ensure_unmute, int64_t now_ms);
void audio_toggle_mute(int64_t now_ms);

#endif /* TOUCHPAD_EDGES_AUDIO_H */
