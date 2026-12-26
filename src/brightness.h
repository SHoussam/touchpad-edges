#ifndef TOUCHPAD_EDGES_BRIGHTNESS_H
#define TOUCHPAD_EDGES_BRIGHTNESS_H

#include <stdbool.h>
#include <stdint.h>

bool bright_init(const char *backlight_dev);
void bright_shutdown(void);
int  bright_poll_fd(short *events_out);
void bright_on_poll(short revents);
void bright_set_percent(int pct, int64_t now_ms);

#endif /* TOUCHPAD_EDGES_BRIGHTNESS_H */
