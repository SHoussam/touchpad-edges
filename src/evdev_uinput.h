#ifndef TOUCHPAD_EDGES_EVDEV_UINPUT_H
#define TOUCHPAD_EDGES_EVDEV_UINPUT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

int  evdev_find_touchpad(uint16_t vendor, uint16_t product, const char *name_substr,
                         char *out_path, size_t out_sz);
int  evdev_create_uinput_clone(int src_fd);
bool evdev_write_all(int fd, const void *buf, size_t len);

#endif /* TOUCHPAD_EDGES_EVDEV_UINPUT_H */
