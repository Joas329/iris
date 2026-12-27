/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */

#include "camera/camera_private.h"

static struct camera *camera;
static camera_mode_t mode = CAMERA_MODE_PHOTO;

struct camera *
camera_get(void)
{
    return camera;
}

void
camera_set_error(GError **error,
                 const char *what,
                 camera2_status_t status)
{
    g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED, "%s: %s", what, camera2_status_to_string(status));
}

void
camera_unref(struct camera *c)
{
    if (atomic_fetch_sub(&c->refs, 1) != 1)
        return;

    preview_stream_free(c);
    photo_stream_free(c);
    video_stream_free(c);
    camera2_manager_destroy(c->manager);

    g_mutex_clear(&c->lock);
    g_cond_clear(&c->cond);
    g_free(c->id);
    g_free(c);
}

static void
on_session_closed(camera2_session_t *session,
                  void *user_data)
{
    (void)session;
    struct camera *c = user_data;

    g_mutex_lock(&c->lock);
    c->closed = true;
    g_cond_signal(&c->cond);
    g_mutex_unlock(&c->lock);
}

static void
on_device_lost(camera2_device_t *device,
               void *user_data)
{
    (void)device;
    struct camera *c = user_data;

    g_warning("camera %s disconnected", c->id);
    atomic_store(&c->stopping, true);
}

static void
on_device_error(camera2_device_t *device,
                camera2_device_error_t error,
                void *user_data)
{
    (void)device;
    struct camera *c = user_data;

    g_warning("camera %s error %d", c->id, error);
    atomic_store(&c->stopping, true);
}

bool
camera_open(const camera_info_t *info,
            const aspect_ratio_t *ratio,
            GError **error)
{
    camera_close();

    struct camera *c = g_new0(struct camera, 1);
    c->id = g_strdup(info->id);
    c->info = info;
    c->ratio = ratio;
    c->photo_size = &ratio->photo_sizes[0];
    c->rotation = info->orientation;
    c->mirror = info->front;
    c->mode = mode;
    atomic_init(&c->refs, 1);
    g_mutex_init(&c->lock);
    g_cond_init(&c->cond);
    camera = c;

    c->manager = camera2_manager_new();
    if (!c->manager) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED, "cannot connect to the camera service");
        goto fail;
    }

    if (!preview_stream_open(c, error))
        goto fail;

    camera2_device_listener_t device_listener = {
        .user_data = c,
        .on_disconnected = on_device_lost,
        .on_error = on_device_error,
    };
    camera2_status_t status = camera2_manager_open_camera(c->manager, c->id, &device_listener, &c->device);
    if (status != CAMERA2_OK) {
        camera_set_error(error, "cannot open the camera", status);
        goto fail;
    }

    g_debug("camera %s open, %d:%d, preview %dx%d", c->id, ratio->width, ratio->height, c->preview.width, c->preview.height);
    return true;

fail:
    camera_close();
    return false;
}

static bool
create_session(struct camera *c,
               bool photo,
               bool video,
               GError **error)
{
    camera2_session_listener_t session_listener = {
        .user_data = c,
        .on_closed = on_session_closed,
    };

    camera2_session_output_container_destroy(c->outputs);
    c->outputs = NULL;

    camera2_status_t status = camera2_session_output_container_new(&c->outputs);
    if (status == CAMERA2_OK)
        status = camera2_session_output_container_add(c->outputs, c->preview.output);
    if (status == CAMERA2_OK && photo)
        status = camera2_session_output_container_add(c->outputs, c->photo.output);
    if (status == CAMERA2_OK && video)
        status = camera2_session_output_container_add(c->outputs, c->video.output);
    if (status != CAMERA2_OK) {
        camera_set_error(error, "cannot set up the outputs", status);
        return false;
    }

    status = camera2_device_create_capture_session(c->device, c->outputs, &session_listener, &c->session);
    if (status != CAMERA2_OK) {
        camera_set_error(error, "cannot create the capture session", status);
        return false;
    }

    c->has_photo = photo;
    c->has_video = video;
    return true;
}

bool
camera_start_preview(camera_frame_func_t func,
                     void *user_data,
                     GError **error)
{
    struct camera *c = camera;
    GError *video_error = NULL;
    bool video;

    if (!c) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_NOT_INITIALIZED, "no camera is open");
        return false;
    }

    c->frame_func = func;
    c->user_data = user_data;

    if (!photo_stream_open(c, error))
        return false;

    video = video_stream_open(c, &video_error);
    if (!video && c->mode == CAMERA_MODE_VIDEO) {
        g_propagate_error(error, video_error);
        return false;
    }
    if (!video) {
        g_debug("no video in this session: %s", video_error->message);
        g_clear_error(&video_error);
    }

    camera2_status_t status = camera2_session_output_container_new(&c->outputs);
    if (status != CAMERA2_OK) {
        camera_set_error(error, "cannot set up the outputs", status);
        return false;
    }

    if (!preview_stream_add_output(c, error))
        return false;
    if (!photo_stream_add_output(c, error))
        return false;
    if (video && !video_stream_add_output(c, error))
        return false;

    if (!video || !create_session(c, true, true, NULL)) {
        if (video)
            g_debug("camera %s cannot stream photos and video at once", c->id);
        if (!create_session(c, c->mode == CAMERA_MODE_PHOTO, c->mode == CAMERA_MODE_VIDEO, error))
            return false;
    }

    if (!preview_stream_create_request(c, error))
        return false;
    if (c->has_photo && !photo_stream_create_request(c, error))
        return false;
    if (c->has_video && !video_stream_create_request(c, error))
        return false;

    status = camera2_session_set_repeating_request(c->session, NULL, 1, &c->preview.request, NULL);
    if (status != CAMERA2_OK) {
        camera_set_error(error, "cannot start the preview", status);
        return false;
    }

    g_debug("camera %s session: photos %d, video %d", c->id, c->has_photo, c->has_video);
    return true;
}

const camera_info_t *
camera_get_info(void)
{
    return camera ? camera->info : NULL;
}

const aspect_ratio_t *
camera_get_ratio(void)
{
    return camera ? camera->ratio : NULL;
}

bool
camera_flip(GError **error)
{
    struct camera *c = camera;

    if (!c) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_NOT_INITIALIZED, "no camera is open");
        return false;
    }

    const camera_info_t *info = NULL;
    for (size_t i = 0; i < camera_parameters_count(); i++) {
        const camera_info_t *other = camera_parameters_get(i);
        if (other->front != c->info->front) {
            info = other;
            break;
        }
    }

    if (!info) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "no camera faces the other way");
        return false;
    }

    camera_frame_func_t func = c->frame_func;
    void *user_data = c->user_data;

    return camera_open(info, &info->ratios[0], error) && camera_start_preview(func, user_data, error);
}

bool
camera_set_ratio(const aspect_ratio_t *ratio,
                 GError **error)
{
    struct camera *c = camera;

    if (!c) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_NOT_INITIALIZED, "no camera is open");
        return false;
    }

    const camera_info_t *info = c->info;
    camera_frame_func_t func = c->frame_func;
    void *user_data = c->user_data;

    return camera_open(info, ratio, error) && camera_start_preview(func, user_data, error);
}

const camera_size_t *
camera_get_photo_size(void)
{
    return camera ? camera->photo_size : NULL;
}

bool
camera_set_photo_size(const camera_size_t *size,
                      GError **error)
{
    struct camera *c = camera;

    if (!c) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_NOT_INITIALIZED, "no camera is open");
        return false;
    }

    const camera_info_t *info = c->info;
    const aspect_ratio_t *ratio = c->ratio;
    camera_frame_func_t func = c->frame_func;
    void *user_data = c->user_data;

    if (!camera_open(info, ratio, error))
        return false;

    camera->photo_size = size;
    g_debug("camera %s photo size %dx%d", camera->id, size->width, size->height);

    return camera_start_preview(func, user_data, error);
}

camera_mode_t
camera_get_mode(void)
{
    return mode;
}

bool
camera_set_mode(camera_mode_t new_mode,
                GError **error)
{
    struct camera *c = camera;

    if (new_mode == mode)
        return true;

    if (c && atomic_load(&c->video.recording)) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_BUSY, "a video is being recorded");
        return false;
    }

    mode = new_mode;

    if (!c)
        return true;

    if ((mode == CAMERA_MODE_PHOTO && c->has_photo) || (mode == CAMERA_MODE_VIDEO && c->has_video)) {
        c->mode = mode;
        return true;
    }

    const camera_info_t *info = c->info;
    const aspect_ratio_t *ratio = c->ratio;
    camera_frame_func_t func = c->frame_func;
    void *user_data = c->user_data;

    return camera_open(info, ratio, error) && camera_start_preview(func, user_data, error);
}

const camera_video_size_t *
camera_get_video_size(void)
{
    return camera && camera->mode == CAMERA_MODE_VIDEO ? camera->video.size : NULL;
}

bool
camera_start(camera_frame_func_t func,
             void *user_data,
             GError **error)
{
    if (!camera_parameters_load(error))
        return false;

    if (!camera_parameters_count()) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "no camera found");
        return false;
    }

    const camera_info_t *info = camera_parameters_get(0);
    for (size_t i = 0; i < camera_parameters_count(); i++) {
        const camera_info_t *c = camera_parameters_get(i);
        if (!c->front) {
            info = c;
            break;
        }
    }

    return camera_open(info, &info->ratios[0], error) && camera_start_preview(func, user_data, error);
}

void
camera_close(void)
{
    struct camera *c = camera;

    if (!c)
        return;

    atomic_store(&c->stopping, true);

    if (c->session) {
        camera2_session_stop_repeating(c->session);
        camera2_session_close(c->session);

        gint64 deadline = g_get_monotonic_time() + 2 * G_TIME_SPAN_SECOND;
        g_mutex_lock(&c->lock);
        while (!c->closed)
            if (!g_cond_wait_until(&c->cond, &c->lock, deadline))
                break;
        g_mutex_unlock(&c->lock);
    }

    if (c->device)
        camera2_device_close(c->device);

    preview_stream_stop(c);
    photo_stream_stop(c);
    video_stream_stop(c);

    preview_stream_close(c);
    photo_stream_close(c);
    video_stream_close(c);
    camera2_session_output_container_destroy(c->outputs);

    camera = NULL;
    camera_unref(c);
}
