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

typedef struct aspect_ratio {
    int32_t width;
    int32_t height;
    size_t photo_count;
    camera_size_t *photo_sizes;
    size_t preview_count;
    camera_size_t *preview_sizes;
} aspect_ratio_t;

typedef struct camera_info {
    char *id;
    bool front;
    int32_t orientation;
    size_t ratio_count;
    aspect_ratio_t *ratios;
} camera_info_t;

/**
 * Read every camera's characteristics and sort their photo and preview
 * sizes by aspect ratio. Call once at startup.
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
