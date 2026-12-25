#ifndef TOUCHPAD_EDGES_EVDEV_UINPUT_H
#define TOUCHPAD_EDGES_EVDEV_UINPUT_H

#include <stddef.h>

int  evdev_find_touchpad(char *out_path, size_t out_sz);
int  evdev_create_uinput_clone(int src_fd);
void evdev_write_all(int fd, const void *buf, size_t len);

#endif /* TOUCHPAD_EDGES_EVDEV_UINPUT_H */
