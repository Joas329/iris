/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */

#ifndef VIDEO_STREAM_H
#define VIDEO_STREAM_H

#include "camera/audio_stream.h"
#include "camera/camera.h"
#include <camera2/camera2.h>
#include <glib.h>
#include <stdatomic.h>
#include <stdbool.h>

struct camera;

struct video_stream {
    camera2_codec_t *codec;
    camera2_media_format_t *format;
    camera2_window_t *surface;
    camera2_session_output_t *output;
    camera2_output_target_t *target;
    camera2_output_target_t *preview_target;
    camera2_request_t *request;
    const camera_video_size_t *size;
    camera_fps_range_t fps;
    int32_t bit_rate;

    bool configured;
    camera2_muxer_t *muxer;
    int fd;
    size_t track;
    bool has_track;
    bool muxing;
    bool ended;
    GQueue held;
    bool clock_known;
    int64_t audio_offset;
    struct audio_stream audio;
    bool sound;
    GThread *thread;
    atomic_bool ending;
    atomic_bool recording;
    camera_video_func_t func;
    void *user_data;
    char *path;
    GError *error;
};

bool
video_stream_open(struct camera *c,
                  GError **error);

bool
video_stream_add_output(struct camera *c,
                        GError **error);

bool
video_stream_create_request(struct camera *c,
                            GError **error);

void
video_stream_stop(struct camera *c);

void
video_stream_close(struct camera *c);

void
video_stream_free(struct camera *c);

#endif /* VIDEO_STREAM_H */
