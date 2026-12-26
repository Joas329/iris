/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */
 
#ifndef CAMERA_PARAMETERS_H
#define CAMERA_PARAMETERS_H

#include <glib.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct camera_size {
    int32_t width;
    int32_t height;
} camera_size_t;

typedef struct camera_video_size {
    int32_t width;
    int32_t height;
    int32_t max_fps;
} camera_video_size_t;

typedef struct camera_fps_range {
    int32_t min;
    int32_t max;
} camera_fps_range_t;

typedef struct camera_video_profile {
    int32_t width;
    int32_t height;
    int32_t bit_rate;
    int32_t frame_rate;
} camera_video_profile_t;

typedef struct aspect_ratio {
    int32_t width;
    int32_t height;
    size_t photo_count;
    camera_size_t *photo_sizes;
    size_t preview_count;
    camera_size_t *preview_sizes;
    size_t video_count;
    camera_video_size_t *video_sizes;
} aspect_ratio_t;

typedef struct camera_info {
    char *id;
    bool front;
    int32_t orientation;
    size_t ratio_count;
    aspect_ratio_t *ratios;
    size_t fps_count;
    camera_fps_range_t *fps_ranges;
    size_t profile_count;
    camera_video_profile_t *profiles;
} camera_info_t;

/**
 * Read every camera's characteristics: its photo, preview and video sizes
 * sorted by aspect ratio, and the frame rates it can run at. Video sizes are
 * the ones the camera streams at 24 fps or more; whether the encoder takes
 * one is only known when recording starts. The vendor's H.264 recording
 * profiles are read too, if the device lists them. Call once at startup.
 *
 * @param error Return location for an error, or NULL
 * @return true on success
 */
bool
camera_parameters_load(GError **error);

/**
 * Free what camera_parameters_load() read.
 */
void
camera_parameters_free(void);

/**
 * Get the number of cameras.
 *
 * @return Number of cameras, 0 before camera_parameters_load()
 */
size_t
camera_parameters_count(void);

/**
 * Get one camera's parameters.
 *
 * @param index Index from 0 to camera_parameters_count() - 1
 * @return The camera's parameters, valid until camera_parameters_free(),
 *         or NULL if index is out of range
 */
const camera_info_t *
camera_parameters_get(size_t index);

#endif /* CAMERA_PARAMETERS_H */
