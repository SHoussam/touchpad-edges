#define _GNU_SOURCE
#include "evdev_uinput.h"
#include "config.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <linux/input.h>
#include <linux/uinput.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define BITS_PER_LONG (sizeof(unsigned long) * 8U)

static inline bool test_bit(const unsigned long *arr, unsigned int bit) {
    return ((arr[bit / BITS_PER_LONG] >> (bit % BITS_PER_LONG)) & 1UL) != 0;
}

bool evdev_write_all(int fd, const void *buf, size_t len) {
    const uint8_t *p = (const uint8_t *)buf;
    while (len > 0) {
        ssize_t n = write(fd, p, len);
        if (n > 0) {
            p += (size_t)n;
            len -= (size_t)n;
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else {
            if (n < 0) {
                perror("touchpad-edges: uinput write failed");
            } else {
                fprintf(stderr, "touchpad-edges: uinput write returned 0\n");
            }
            return false;
        }
    }
    return true;
}

int evdev_find_touchpad(uint16_t vendor, uint16_t product, const char *name_substr,
                        char *out_path, size_t out_sz) {
    DIR *dir = opendir("/dev/input");
    if (!dir) {
        perror("opendir /dev/input");
        return -1;
    }

    int found_fd = -1;
    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL) {
        if (strncmp(ent->d_name, "event", 5) != 0) continue;

        char path[PATH_MAX];
        int n = snprintf(path, sizeof(path), "/dev/input/%s", ent->d_name);
        if (n <= 0 || (size_t)n >= sizeof(path)) continue;

        int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;

        struct input_id id;
        char name[256] = {0};
        unsigned long abs_bits[(ABS_MAX / BITS_PER_LONG) + 1] = {0};
        unsigned long key_bits[(KEY_MAX / BITS_PER_LONG) + 1] = {0};
        unsigned long prop_bits[(INPUT_PROP_MAX / BITS_PER_LONG) + 1] = {0};

        bool match = false;
        if (ioctl(fd, EVIOCGID, &id) == 0 &&
            ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name) >= 0 &&
            ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(abs_bits)), abs_bits) >= 0 &&
            ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(key_bits)), key_bits) >= 0) {
            (void)ioctl(fd, EVIOCGPROP(sizeof(prop_bits)), prop_bits);
            bool is_physical_touchpad =
                (id.bustype != BUS_VIRTUAL) &&
                test_bit(abs_bits, ABS_MT_POSITION_X) &&
                test_bit(abs_bits, ABS_MT_POSITION_Y) &&
                test_bit(key_bits, BTN_TOOL_FINGER) &&
                !test_bit(prop_bits, INPUT_PROP_DIRECT);

            if (is_physical_touchpad &&
                (vendor == 0 || id.vendor == vendor) &&
                (product == 0 || id.product == product) &&
                (!name_substr || !name_substr[0] || strstr(name, name_substr) != NULL)) {
                match = true;
            }
        }

        if (match) {
            snprintf(out_path, out_sz, "%s", path);
            found_fd = fd;
            break;
        }
        close(fd);
    }

    closedir(dir);
    return found_fd;
}

int evdev_create_uinput_clone(int src_fd) {
    /* Blocking O_WRONLY prevents partial/dropped evdev frames on EAGAIN */
    int ufd = open("/dev/uinput", O_WRONLY | O_CLOEXEC);
    if (ufd < 0) {
        perror("open /dev/uinput");
        return -1;
    }

    unsigned long ev_bits[(EV_MAX / BITS_PER_LONG) + 1] = {0};
    unsigned long key_bits[(KEY_MAX / BITS_PER_LONG) + 1] = {0};
    unsigned long abs_bits[(ABS_MAX / BITS_PER_LONG) + 1] = {0};
    unsigned long msc_bits[(MSC_MAX / BITS_PER_LONG) + 1] = {0};
    unsigned long prop_bits[(INPUT_PROP_MAX / BITS_PER_LONG) + 1] = {0};

    if (ioctl(src_fd, EVIOCGBIT(0, sizeof(ev_bits)), ev_bits) < 0) {
        perror("EVIOCGBIT EV");
        close(ufd);
        return -1;
    }

    for (unsigned int ev = 0; ev <= EV_MAX; ev++) {
        if (ev == EV_SYN) continue;
        if (test_bit(ev_bits, ev)) (void)ioctl(ufd, UI_SET_EVBIT, ev);
    }

    if (test_bit(ev_bits, EV_KEY) &&
        ioctl(src_fd, EVIOCGBIT(EV_KEY, sizeof(key_bits)), key_bits) >= 0) {
        for (unsigned int k = 0; k <= KEY_MAX; k++) {
            if (test_bit(key_bits, k)) (void)ioctl(ufd, UI_SET_KEYBIT, k);
        }
    }

    if (test_bit(ev_bits, EV_MSC) &&
        ioctl(src_fd, EVIOCGBIT(EV_MSC, sizeof(msc_bits)), msc_bits) >= 0) {
        for (unsigned int m = 0; m <= MSC_MAX; m++) {
            if (test_bit(msc_bits, m)) (void)ioctl(ufd, UI_SET_MSCBIT, m);
        }
    }

    if (ioctl(src_fd, EVIOCGPROP(sizeof(prop_bits)), prop_bits) >= 0) {
        for (unsigned int p = 0; p <= INPUT_PROP_MAX; p++) {
            if (test_bit(prop_bits, p)) (void)ioctl(ufd, UI_SET_PROPBIT, p);
        }
    }

    if (test_bit(ev_bits, EV_ABS) &&
        ioctl(src_fd, EVIOCGBIT(EV_ABS, sizeof(abs_bits)), abs_bits) >= 0) {
        for (unsigned int a = 0; a <= ABS_MAX; a++) {
            if (!test_bit(abs_bits, a)) continue;
            (void)ioctl(ufd, UI_SET_ABSBIT, a);
            struct input_absinfo ai;
            if (ioctl(src_fd, EVIOCGABS(a), &ai) == 0) {
                struct uinput_abs_setup aset;
                memset(&aset, 0, sizeof(aset));
                aset.code = (uint16_t)a;
                aset.absinfo = ai;
                aset.absinfo.value = 0; /* Never inherit stale MT_TOOL_PALM or old coords */
                if (ioctl(ufd, UI_ABS_SETUP, &aset) < 0) perror("UI_ABS_SETUP");
            }
        }
    }

    struct uinput_setup usetup;
    memset(&usetup, 0, sizeof(usetup));
    struct input_id src_id;
    memset(&src_id, 0, sizeof(src_id));
    (void)ioctl(src_fd, EVIOCGID, &src_id);

    char src_name[UINPUT_MAX_NAME_SIZE] = "ELAN0524:00 04F3:3215 Touchpad";
    (void)ioctl(src_fd, EVIOCGNAME(sizeof(src_name) - 1), src_name);

    snprintf(usetup.name, sizeof(usetup.name), "%s", src_name);
    usetup.id.bustype = BUS_VIRTUAL;
    usetup.id.vendor  = src_id.vendor;
    usetup.id.product = src_id.product;
    usetup.id.version = src_id.version;

    if (ioctl(ufd, UI_DEV_SETUP, &usetup) < 0 || ioctl(ufd, UI_DEV_CREATE) < 0) {
        perror("uinput setup/create");
        close(ufd);
        return -1;
    }

    return ufd;
}
