#ifndef TOUCHPAD_EDGES_RUNTIME_CONFIG_H
#define TOUCHPAD_EDGES_RUNTIME_CONFIG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum tp_edge_action {
    TP_EDGE_NONE = 0,
    TP_EDGE_VOLUME,
    TP_EDGE_BRIGHTNESS,
};

enum tp_corner_action {
    TP_CORNER_NONE = 0,
    TP_CORNER_PLAY_PAUSE,
    TP_CORNER_MUTE,
};

enum tp_top_edge_action {
    TP_TOP_EDGE_NONE = 0,
    TP_TOP_EDGE_SEEK,
};

struct tp_config {
    /* Feature toggles (disable any part cleanly) */
    bool enable_right_edge;
    bool enable_left_edge;
    bool enable_top_edge;
    bool enable_top_left;
    bool enable_top_right;
    bool enable_osd;
    bool enable_audio;
    bool enable_brightness;
    bool enable_media;

    /* Zone actions */
    enum tp_edge_action right_edge_action;
    enum tp_edge_action left_edge_action;
    enum tp_top_edge_action top_edge_action;
    enum tp_corner_action top_left_action;
    enum tp_corner_action top_right_action;

    /* Slider limits & behavior */
    int brightness_min_pct;
    int volume_max_pct;
    bool unmute_on_volume_slide;
    int seek_range_sec;

    /* Geometry (fractions of touchpad width / height) */
    double side_edge_frac;
    double top_edge_frac;
    double corner_x_frac;
    double corner_y_frac;
    double rail_margin_frac;

    /* Movement & tap thresholds (sensor units / ms) */
    int slide_start_y;
    int inward_escape;
    int tap_max_move;
    int tap_max_ms;
    int pending_max_ms;

    /* Smoothing & cadence */
    double ema_alpha;
    int update_min_ms;

    /* Hardware selection (startup-only; restart service after changing) */
    uint16_t device_vendor;
    uint16_t device_product;
    char device_substr[64];
    char backlight_dev[64];
};

void tp_config_defaults(struct tp_config *cfg);
bool tp_config_default_path(char *out, size_t out_sz);
bool tp_config_load_file(struct tp_config *cfg, const char *path);
void tp_config_print(const struct tp_config *cfg, const char *source_path);

const char *tp_edge_action_name(enum tp_edge_action a);
const char *tp_corner_action_name(enum tp_corner_action a);
const char *tp_top_edge_action_name(enum tp_top_edge_action a);

#endif /* TOUCHPAD_EDGES_RUNTIME_CONFIG_H */
