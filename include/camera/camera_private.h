/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */

#ifndef CAMERA_PRIVATE_H
#define CAMERA_PRIVATE_H

#include "camera/camera.h"
#include "camera/photo_stream.h"
#include "camera/preview_stream.h"
#include "camera/video_stream.h"

#include <camera2/camera2.h>
#include <stdatomic.h>

struct camera {
    char *id;
    const camera_info_t *info;
    const aspect_ratio_t *ratio;
    const camera_size_t *photo_size;
    camera_frame_func_t frame_func;
    void *user_data;
    atomic_int refs;

    camera2_manager_t *manager;
    camera2_device_t *device;
    camera2_session_output_container_t *outputs;
    camera2_session_t *session;

    camera_mode_t mode;
    struct preview_stream preview;
    struct photo_stream photo;
    struct video_stream video;

    int rotation;
    bool mirror;
    bool has_photo;
    bool has_video;

    atomic_bool stopping;

    GMutex lock;
    GCond cond;
    bool closed;
};

void
camera_set_error(GError **error,
                 const char *what,
                 camera2_status_t status);

void
camera_unref(struct camera *c);

struct camera *
camera_get(void);

#endif /* CAMERA_PRIVATE_H */
