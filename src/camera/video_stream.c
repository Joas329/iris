/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */

#include "camera/camera_private.h"

#include <errno.h>
#include <string.h>
#include <time.h>
#include <fcntl.h>
#include <stdlib.h>
#include <unistd.h>

/* What is recorded unless chosen otherwise: the common 1080p at 30 fps. */
#define VIDEO_AREA (1920 * 1080)
#define VIDEO_FPS 30
#define KEY_FRAME_INTERVAL 1 /* seconds */

#define BITS_PER_PIXEL (20000000.0 / (1920 * 1080 * 30))
#define MIN_BIT_RATE 2000000
#define MAX_BIT_RATE 48000000

#define DRAIN_TIMEOUT 10000
#define END_TIMEOUT (3 * G_TIME_SPAN_SECOND)
#define HOLD_LIMIT 150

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

static const camera_video_profile_t *
pick_profile(const camera_info_t *info,
             const camera_video_size_t *size)
{
    const camera_video_profile_t *profile = NULL;
    int64_t area = (int64_t)size->width * size->height;
    int64_t best = -1;

    for (size_t i = 0; i < info->profile_count; i++) {
        const camera_video_profile_t *p = &info->profiles[i];
        int64_t diff = llabs((int64_t)p->width * p->height - area);
        if (best < 0 || diff < best) {
            best = diff;
            profile = p;
        }
    }
    return profile;
}

static int32_t
highest_bit_rate(const camera_info_t *info)
{
    int32_t rate = 0;

    for (size_t i = 0; i < info->profile_count; i++) {
        if (info->profiles[i].bit_rate > rate)
            rate = info->profiles[i].bit_rate;
    }
    return rate;
}

static int32_t
pick_bit_rate(const camera_info_t *info,
              const camera_video_size_t *size,
              const camera_fps_range_t *fps)
{
    const camera_video_profile_t *profile = pick_profile(info, size);
    double bits_per_pixel = BITS_PER_PIXEL;
    int32_t max = MAX_BIT_RATE;
    double rate;

    if (profile) {
        bits_per_pixel = (double)profile->bit_rate / ((double)profile->width * profile->height * profile->frame_rate);
        max = highest_bit_rate(info);
    }

    rate = bits_per_pixel * size->width * size->height * fps->max;
    return CLAMP((int32_t)rate, MIN_BIT_RATE, max);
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
    v->bit_rate = pick_bit_rate(c->info, v->size, &v->fps);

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

    v->configured = true;
    v->fd = -1;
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

static void
finish(struct camera *c)
{
    struct video_stream *v = &c->video;

    if (v->thread) {
        g_thread_join(v->thread);
        v->thread = NULL;
        camera2_codec_stop(v->codec);
        v->configured = false;
        audio_stream_finish(&v->audio);
        v->sound = false;
    }

    if (atomic_exchange(&v->recording, false)) {
        g_debug("recording %s: %s", v->path, v->error ? v->error->message : "saved");
        v->func(v->error ? NULL : v->path, v->error, v->user_data);
    }

    g_clear_error(&v->error);
    g_clear_pointer(&v->path, g_free);
}

static gboolean
finish_recording(gpointer data)
{
    struct camera *c = data;

    finish(c);
    camera_unref(c);
    return G_SOURCE_REMOVE;
}

struct held {
    bool audio;
    GBytes *data;
    camera2_codec_buffer_info_t info;
};

static void
write_sample(struct video_stream *v,
             bool audio,
             const uint8_t *data,
             const camera2_codec_buffer_info_t *info)
{
    camera2_codec_buffer_info_t shifted = *info;
    size_t track = v->track;

    if (!v->muxing) {
        struct held *held = g_new(struct held, 1);
        held->audio = audio;
        held->data = g_bytes_new(data + info->offset, info->size);
        held->info = *info;
        held->info.offset = 0;
        g_queue_push_tail(&v->held, held);
        return;
    }

    if (audio) {
        track = v->audio.track;
        shifted.presentation_time_us += v->audio_offset;
    }
    camera2_muxer_write_sample_data(v->muxer, track, data, &shifted);
}

static void
free_held(gpointer data)
{
    struct held *held = data;

    g_bytes_unref(held->data);
    g_free(held);
}

static void
try_start(struct video_stream *v)
{
    struct held *held;

    if (v->muxing || !v->has_track || !v->clock_known)
        return;
    if (v->sound && !v->audio.has_track && g_queue_get_length(&v->held) > HOLD_LIMIT) {
        g_warning("the sound did not start, recording without it");
        v->audio.ended = true;
    }
    if (v->sound && !v->audio.has_track && !v->audio.ended)
        return;

    if (camera2_muxer_start(v->muxer) != CAMERA2_OK)
        return;
    v->muxing = true;

    while ((held = g_queue_pop_head(&v->held))) {
        if (!held->audio || v->audio.has_track)
            write_sample(v, held->audio, g_bytes_get_data(held->data, NULL), &held->info);
        free_held(held);
    }
}

static int64_t
clock_us(clockid_t id)
{
    struct timespec now;

    clock_gettime(id, &now);
    return (int64_t)now.tv_sec * G_USEC_PER_SEC + now.tv_nsec / 1000;
}

static void
find_clock(struct video_stream *v,
           int64_t pts)
{
    int64_t monotonic = clock_us(CLOCK_MONOTONIC);
    int64_t boottime = clock_us(CLOCK_BOOTTIME);

    v->audio_offset = 0;
    if (llabs(pts - boottime) < llabs(pts - monotonic))
        v->audio_offset = boottime - monotonic;

    v->clock_known = true;
    g_debug("first frame at %" G_GINT64_FORMAT " us, monotonic %" G_GINT64_FORMAT ", boottime %" G_GINT64_FORMAT, pts, monotonic, boottime);
}

static void
add_track(struct video_stream *v,
          camera2_codec_t *codec,
          size_t *track,
          bool *has_track)
{
    camera2_media_format_t *format = NULL;

    if (camera2_codec_get_output_format(codec, &format) == CAMERA2_OK &&
        camera2_muxer_add_track(v->muxer, format, track) == CAMERA2_OK)
        *has_track = true;
    camera2_media_format_destroy(format);
    try_start(v);
}

enum taken {
    TAKEN_NONE,
    TAKEN_BUFFER,
    TAKEN_LAST,
};

static enum taken
take(struct video_stream *v,
     bool audio,
     int64_t timeout)
{
    camera2_codec_t *codec = v->codec;
    camera2_codec_buffer_info_t info;

    if (audio)
        codec = v->audio.codec;

    ssize_t index = camera2_codec_dequeue_output_buffer(codec, &info, timeout);

    if (index == CAMERA2_CODEC_INFO_OUTPUT_FORMAT_CHANGED) {
        if (audio)
            add_track(v, codec, &v->audio.track, &v->audio.has_track);
        else
            add_track(v, codec, &v->track, &v->has_track);
        return TAKEN_BUFFER;
    }
    if (index < 0)
        return TAKEN_NONE;

    uint8_t *buffer = camera2_codec_get_output_buffer(codec, index, NULL);

    if (buffer && info.size > 0 && !(info.flags & CAMERA2_CODEC_BUFFER_FLAG_CODEC_CONFIG)) {
        if (!audio && !v->clock_known)
            find_clock(v, info.presentation_time_us);
        write_sample(v, audio, buffer, &info);
        try_start(v);
    }

    camera2_codec_release_output_buffer(codec, index);
    if (info.flags & CAMERA2_CODEC_BUFFER_FLAG_END_OF_STREAM)
        return TAKEN_LAST;
    return TAKEN_BUFFER;
}

static gpointer
drain(gpointer data)
{
    struct camera *c = data;
    struct video_stream *v = &c->video;
    gint64 deadline = 0;

    for (;;) {
        int64_t audio_timeout = 0;

        if (!v->ended && take(v, false, DRAIN_TIMEOUT) == TAKEN_LAST)
            v->ended = true;
        if (v->ended)
            audio_timeout = DRAIN_TIMEOUT;

        while (v->sound && !v->audio.ended) {
            enum taken taken = take(v, true, audio_timeout);
            if (taken == TAKEN_NONE)
                break;
            if (taken == TAKEN_LAST) {
                v->audio.ended = true;
                try_start(v);
            }
        }

        if (v->ended && (!v->sound || v->audio.ended))
            break;

        if (atomic_load(&v->ending)) {
            if (!deadline)
                deadline = g_get_monotonic_time() + END_TIMEOUT;
            else if (g_get_monotonic_time() > deadline)
                break;
        }
    }

    if (!v->muxing)
        v->error = g_error_new(G_IO_ERROR, G_IO_ERROR_FAILED, "nothing was recorded");
    else if (camera2_muxer_stop(v->muxer) != CAMERA2_OK)
        v->error = g_error_new(G_IO_ERROR, G_IO_ERROR_FAILED, "cannot finish %s", v->path);

    g_queue_clear_full(&v->held, free_held);
    camera2_muxer_destroy(v->muxer);
    v->muxer = NULL;
    close(v->fd);
    v->fd = -1;

    g_idle_add(finish_recording, c);
    return NULL;
}

void
video_stream_stop(struct camera *c)
{
    struct video_stream *v = &c->video;

    if (v->thread && !atomic_exchange(&v->ending, true)) {
        camera2_codec_signal_end_of_input_stream(v->codec);
        audio_stream_stop(&v->audio);
    }
    finish(c);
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

bool
camera_start_recording(const char *path,
                       camera_video_func_t func,
                       void *user_data,
                       GError **error)
{
    struct camera *c = camera_get();
    camera2_status_t status;

    if (!c || !c->session) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_NOT_INITIALIZED, "no camera is running");
        return false;
    }

    if (c->mode != CAMERA_MODE_VIDEO) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "camera not in video mode");
        return false;
    }

    struct video_stream *v = &c->video;
    if (atomic_load(&v->recording)) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_BUSY, "a video is already being recorded");
        return false;
    }

    v->fd = open(path, O_CREAT | O_WRONLY | O_TRUNC, 0644);
    if (v->fd < 0) {
        g_set_error(error, G_IO_ERROR, g_io_error_from_errno(errno), "cannot open %s: %s", path, g_strerror(errno));
        return false;
    }

    status = camera2_muxer_new(v->fd, CAMERA2_MUXER_OUTPUT_FORMAT_MPEG_4, &v->muxer);

    if (status == CAMERA2_OK)
        status = camera2_muxer_set_orientation_hint(v->muxer, c->rotation);

    if (status == CAMERA2_OK && !v->configured)
        status = camera2_codec_configure(v->codec, v->format, NULL, CAMERA2_CODEC_CONFIGURE_FLAG_ENCODE);
    if (status == CAMERA2_OK && !v->configured)
        status = camera2_codec_set_input_surface(v->codec, v->surface);
    if (status == CAMERA2_OK)
        v->configured = true;
    if (status == CAMERA2_OK)
        status = camera2_codec_start(v->codec);

    if (status == CAMERA2_OK)
        status = camera2_session_set_repeating_request(c->session, NULL, 1, &v->request, NULL);

    if (status != CAMERA2_OK) {
        camera_set_error(error, "cannot start recording", status);
        if (v->configured) {
            camera2_codec_stop(v->codec);
            v->configured = false;
        }
        camera2_muxer_destroy(v->muxer);
        v->muxer = NULL;
        close(v->fd);
        v->fd = -1;
        return false;
    }

    GError *audio_error = NULL;
    v->sound = audio_stream_start(&v->audio, &audio_error);
    if (!v->sound) {
        g_warning("recording without sound: %s", audio_error->message);
        g_error_free(audio_error);
    }

    v->path = g_strdup(path);
    v->func = func;
    v->user_data = user_data;
    v->has_track = false;
    v->muxing = false;
    v->ended = false;
    v->clock_known = false;
    v->audio_offset = 0;
    g_queue_init(&v->held);
    atomic_store(&v->ending, false);
    atomic_store(&v->recording, true);

    atomic_fetch_add(&c->refs, 1);
    v->thread = g_thread_new("video", drain, c);

    g_debug("recording %s", path);
    return true;
}

void
camera_stop_recording(void)
{
    struct camera *c = camera_get();

    if (!c || !c->video.thread || atomic_exchange(&c->video.ending, true))
        return;

    camera2_session_set_repeating_request(c->session, NULL, 1, &c->preview.request, NULL);
    camera2_codec_signal_end_of_input_stream(c->video.codec);
    audio_stream_stop(&c->video.audio);
}

bool
camera_is_recording(void)
{
    struct camera *c = camera_get();

    return c && atomic_load(&c->video.recording);
}

void
video_stream_free(struct camera *c)
{
    struct video_stream *v = &c->video;

    camera2_codec_destroy(v->codec);
    camera2_window_release(v->surface);
    camera2_media_format_destroy(v->format);
}
