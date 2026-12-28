#ifndef TOUCHPAD_EDGES_MEDIA_H
#define TOUCHPAD_EDGES_MEDIA_H

#include <stdbool.h>
#include <stdint.h>

bool media_init(void);
void media_shutdown(void);
int  media_poll_fd(short *events_out);
void media_on_poll(short revents);
void media_seek(int64_t delta_us, int64_t now_ms);

#endif /* TOUCHPAD_EDGES_MEDIA_H */
