/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */

#ifndef PREVIEW_STREAM_H
#define PREVIEW_STREAM_H

#include <camera2/camera2.h>
#include <glib.h>
#include <stdatomic.h>
#include <stdbool.h>

struct camera;

struct preview_stream {
    camera2_image_reader_t *reader;
    camera2_window_t *window;
    camera2_session_output_t *output;
    camera2_output_target_t *target;
    camera2_request_t *request;
    int32_t width, height;
    atomic_bool pending;
};

bool
preview_stream_open(struct camera *c,
                    GError **error);

bool
preview_stream_add_output(struct camera *c,
                          GError **error);

bool
preview_stream_create_request(struct camera *c,
                              GError **error);

void
preview_stream_stop(struct camera *c);

void
preview_stream_close(struct camera *c);

void
preview_stream_free(struct camera *c);

#endif /* PREVIEW_STREAM_H */
