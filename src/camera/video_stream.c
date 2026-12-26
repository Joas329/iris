/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */

#include "camera/camera_private.h"
#include <stdlib.h>

/* What is recorded unless chosen otherwise: the common 1080p at 30 fps. */
#define VIDEO_AREA (1920 * 1080)
#define VIDEO_FPS 30
#define KEY_FRAME_INTERVAL 1 /* seconds */

/* Bit rate per pixel of a 30 fps frame, from 20 Mbit/s at 1080p. */
#define BITS_PER_PIXEL (20000000.0 / (1920 * 1080))
#define MIN_BIT_RATE 2000000
#define MAX_BIT_RATE 48000000

static const camera_video_size_t *
pick_size(const aspect_ratio_t *ratio)
{
    const camera_video_size_t *size = NULL;
    int64_t best = -1;

    for (size_t i = 0; i < ratio->video_count; i++) {
        const camera_video_size_t *s = &ratio->video_sizes[i];
        int64_t diff = llabs((int64_t)s->width * s->height - VIDEO_AREA);
        if (best < 0 || diff < best) {
            best = diff;
            size = s;
        }
    }
    return size;
}

static camera_fps_range_t
pick_fps(const camera_info_t *info,
         const camera_video_size_t *size)
{
    int32_t cap = VIDEO_FPS;
    camera_fps_range_t fixed = {0,0};
    camera_fps_range_t any = {0,0};

    if (size->max_fps && size->max_fps < cap)
        cap = size->max_fps;

    for (size_t i = 0; i < info->fps_count; i++) {
        const camera_fps_range_t *r = &info->fps_ranges[i];
        if (r->max > cap)
            continue;
        if (r->min == r->max && r->max > fixed.max)
            fixed = *r;
        if (r->max > any.max || (r->max == any.max && r->min > any.min))
            any = *r;
    }

    if (fixed.max)
        return fixed;
    if (any.max)
        return any;
    return (camera_fps_range_t){cap,cap};
}

static int32_t
pick_bit_rate(const camera_video_size_t *size,
              const camera_fps_range_t *fps)
{
    double rate = BITS_PER_PIXEL * size->width * size->height * fps->max / 30.0;

    return CLAMP((int32_t)rate, MIN_BIT_RATE, MAX_BIT_RATE);
}

bool
video_stream_open(struct camera *c,
                  GError **error)
{
    struct video_stream *v = &c->video;
    camera2_status_t status;

    v->size = pick_size(c->ratio);
    if (!v->size) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "the camera cannot record video in %d:%d", c->ratio->width, c->ratio->height);
        return false;
    }
    v->fps = pick_fps(c->info, v->size);
    v->bit_rate = pick_bit_rate(v->size, &v->fps);

    status = camera2_media_format_new(&v->format);
    if (status != CAMERA2_OK) {
        camera_set_error(error, "cannot create the video format", status);
        return false;
    }
    camera2_media_format_set_string(v->format, CAMERA2_FORMAT_KEY_MIME, CAMERA2_MIME_VIDEO_AVC);
    camera2_media_format_set_int32(v->format, CAMERA2_FORMAT_KEY_WIDTH, v->size->width);
    camera2_media_format_set_int32(v->format, CAMERA2_FORMAT_KEY_HEIGHT, v->size->height);
    camera2_media_format_set_int32(v->format, CAMERA2_FORMAT_KEY_BIT_RATE, v->bit_rate);
    camera2_media_format_set_int32(v->format, CAMERA2_FORMAT_KEY_FRAME_RATE, v->fps.max);
    camera2_media_format_set_int32(v->format, CAMERA2_FORMAT_KEY_I_FRAME_INTERVAL, KEY_FRAME_INTERVAL);
    camera2_media_format_set_int32(v->format, CAMERA2_FORMAT_KEY_COLOR_FORMAT, CAMERA2_CODEC_COLOR_FORMAT_SURFACE);

    status = camera2_codec_create_persistent_input_surface(&v->surface);
    if (status == CAMERA2_OK)
        status = camera2_codec_new_encoder(CAMERA2_MIME_VIDEO_AVC, &v->codec);
    if (status == CAMERA2_OK)
        status = camera2_codec_configure(v->codec, v->format, NULL, CAMERA2_CODEC_CONFIGURE_FLAG_ENCODE);
    if (status == CAMERA2_OK)
        status = camera2_codec_set_input_surface(v->codec, v->surface);
    if (status != CAMERA2_OK) {
        camera_set_error(error, "cannot set up the video encoder", status);
        return false;
    }

    g_debug("video %dx%d, %d-%d fps, %d Mbit/s", v->size->width, v->size->height, v->fps.min, v->fps.max, v->bit_rate / 1000000);
    return true;
}

bool
video_stream_add_output(struct camera *c,
                        GError **error)
{
    struct video_stream *v = &c->video;

    camera2_status_t status = camera2_session_output_new(v->surface, &v->output);
    if (status == CAMERA2_OK)
        status = camera2_session_output_container_add(c->outputs, v->output);
    if (status != CAMERA2_OK) {
        camera_set_error(error, "cannot set up the video output", status);
        return false;
    }
    return true;
}

bool
video_stream_create_request(struct camera *c,
                            GError **error)
{
    struct video_stream *v = &c->video;
    int32_t fps[2] = { v->fps.min, v->fps.max };

    camera2_status_t status = camera2_device_create_capture_request(c->device, CAMERA2_TEMPLATE_RECORD, &v->request);
    if (status == CAMERA2_OK)
        status = camera2_output_target_new(c->preview.window, &v->preview_target);
    if (status == CAMERA2_OK)
        status = camera2_request_add_target(v->request, v->preview_target);
    if (status == CAMERA2_OK)
        status = camera2_output_target_new(v->surface, &v->target);
    if (status == CAMERA2_OK)
        status = camera2_request_add_target(v->request, v->target);
    if (status == CAMERA2_OK)
        status = camera2_request_set_entry_i32(v->request, CAMERA2_CONTROL_AE_TARGET_FPS_RANGE, 2, fps);
    if (status != CAMERA2_OK) {
        camera_set_error(error, "cannot create the video request", status);
        return false;
    }
    return true;
}

void
video_stream_stop(struct camera *c)
{
    (void)c;
}

void
video_stream_close(struct camera *c)
{
    struct video_stream *v = &c->video;

    camera2_request_destroy(v->request);
    camera2_output_target_destroy(v->target);
    camera2_output_target_destroy(v->preview_target);
    camera2_session_output_destroy(v->output);
}

void
video_stream_free(struct camera *c)
{
    struct video_stream *v = &c->video;

    camera2_codec_destroy(v->codec);
    camera2_window_release(v->surface);
    camera2_media_format_destroy(v->format);
}
