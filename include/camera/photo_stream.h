/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */

#ifndef PHOTO_STREAM_H
#define PHOTO_STREAM_H

#include "camera/camera.h"
#include <camera2/camera2.h>
#include <glib.h>
#include <stdatomic.h>
#include <stdbool.h>

struct camera;

struct photo_stream {
    camera2_image_reader_t *reader;
    camera2_window_t *window;
    camera2_session_output_t *output;
    camera2_output_target_t *target;
    camera2_request_t *request;
    camera_photo_func_t func;
    void *user_data;
    atomic_bool taking;
};

bool
photo_stream_open(struct camera *c,
                  GError **error);

bool
photo_stream_add_output(struct camera *c,
                        GError **error);

bool
photo_stream_create_request(struct camera *c,
                            GError **error);

void
photo_stream_stop(struct camera *c);

void
photo_stream_close(struct camera *c);

void
photo_stream_free(struct camera *c);

#endif /* PHOTO_STREAM_H */
