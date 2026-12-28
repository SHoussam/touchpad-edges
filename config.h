#ifndef TOUCHPAD_EDGES_CONFIG_H
#define TOUCHPAD_EDGES_CONFIG_H

#include <linux/input.h>

/* Physical target device (0x0000 = auto-detect any non-virtual multitouch touchpad) */
#define TP_TARGET_VENDOR     0x0000
#define TP_TARGET_PRODUCT    0x0000
#define TP_TARGET_SUBSTR     ""

/* Backlight sysfs device ("auto" = auto-detect under /sys/class/backlight/) */
#define TP_BACKLIGHT_DEV     "auto"

/* Multi-touch buffer limits (fixed stack/struct storage, zero malloc) */
#define TP_MAX_SLOTS         10
#define TP_FRAME_CAP         64
#define TP_PENDING_CAP       256

/* Zone geometry as fractions of the 123.0 mm x 74.7 mm surface */
#define TP_CORNER_X_FRAC     0.175   /* ~21.5 mm wide  */
#define TP_CORNER_Y_FRAC     0.270   /* ~20.2 mm tall  */
#define TP_SIDE_EDGE_FRAC    0.140   /* ~17.2 mm left/right strip */
#define TP_TOP_EDGE_FRAC     0.180   /* ~13.4 mm top strip */

/* Vertical 0–100% rail bezel margins (top 8% = 100%, bottom 8% = 0%/1%) */
#define TP_RAIL_MARGIN_FRAC  0.080   /* ~6.0 mm top/bottom margin */
#define TP_SEEK_RANGE_SEC    90      /* full top-rail swipe seeks +/- 90 seconds */

/* Movement thresholds in sensor units (~31.4 units/mm) */
#define TP_SLIDE_START_Y     65      /* ~2.1 mm vertical travel locks into slider */
#define TP_INWARD_ESCAPE     150     /* ~4.8 mm inward travel -> normal cursor */
#define TP_TAP_MAX_MOVE      165     /* ~5.2 mm max drift for hot-corner tap */
#define TP_TAP_MAX_MS        300     /* max press duration for hot-corner tap */
#define TP_PENDING_MAX_MS    400     /* max dwell on non-corner edge before passthrough */

/* Smoothing & update cadence */
#define TP_EMA_ALPHA         0.48
#define TP_UPDATE_MIN_MS     14      /* ~70 Hz max hardware & OSD update cadence */

/* IPC & reconnect safety bounds */
#define TP_OSD_TIMEOUT_US    5000    /* 5 ms hard cap on Omarchy socket I/O */
#define TP_SOCK_RESCAN_MS    2000    /* min interval between runtime dir scans */
#define TP_PA_RECONNECT_MS   2000    /* min interval between PA reconnect attempts */
#define TP_BUS_RECONNECT_MS  2000    /* min interval between D-Bus reconnect attempts */
#define TP_PA_SELF_ECHO_MS   180     /* ignore own sink change echo during slide */

#endif /* TOUCHPAD_EDGES_CONFIG_H */
