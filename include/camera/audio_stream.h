/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */

#ifndef AUDIO_STREAM_H
#define AUDIO_STREAM_H

#include <camera2/camera2.h>
#include <glib.h>
#include <pulse/simple.h>
#include <stdatomic.h>
#include <stdbool.h>

struct audio_stream {
    pa_simple *pulse;
    camera2_codec_t *codec;
    GThread *thread;
    atomic_bool ending;

    size_t track;
    bool has_track;
    bool ended;
};

bool
audio_stream_start(struct audio_stream *audio,
                   GError **error);

void
audio_stream_stop(struct audio_stream *audio);

void
audio_stream_finish(struct audio_stream *audio);

#endif /* AUDIO_STREAM_H */
