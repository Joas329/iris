/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */

#include "camera/camera.h"

#include <camera2/camera2.h>

#include <stdatomic.h>
#include <stdlib.h>

#define PREVIEW_AREA (1440 * 1080)
#define MAX_IMAGES 6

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
    camera2_image_reader_t *reader;
    camera2_window_t *window;
    camera2_session_output_container_t *outputs;
    camera2_session_output_t *output;
    camera2_session_t *session;
    camera2_output_target_t *target;
    camera2_request_t *request;

    int32_t width, height;
    int rotation;
    bool mirror;

    atomic_bool stopping;
    atomic_bool pending;

    GMutex lock;
    GCond cond;
    bool closed;
};

static struct camera *camera;

struct camera_frame {
    struct camera *camera;
    camera2_image_t *image;
};

static void
set_error(GError **error,
          const char *what,
          camera2_status_t status)
{
    g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED, "%s: %s", what, camera2_status_to_string(status));
}

static void
camera_unref(struct camera *c)
{
    if (atomic_fetch_sub(&c->refs, 1) != 1)
        return;

    camera2_image_reader_destroy(c->reader);
    camera2_manager_destroy(c->manager);

    g_mutex_clear(&c->lock);
    g_cond_clear(&c->cond);
    g_free(c->id);
    g_free(c);
}

camera2_image_t *
camera_frame_get_image(const camera_frame_t *frame)
{
    return frame->image;
}

void
camera_frame_release(camera_frame_t *frame)
{
    camera2_image_destroy(frame->image);
    camera_unref(frame->camera);
    g_free(frame);
}

static gboolean
show_frame(gpointer data)
{
    camera_frame_t *frame = data;
    struct camera *c = frame->camera;

    atomic_store(&c->pending, false);

    if (atomic_load(&c->stopping))
        camera_frame_release(frame);
    else
        c->frame_func(frame, c->rotation, c->mirror, c->user_data);

    return G_SOURCE_REMOVE;
}

static void
on_image_available(camera2_image_reader_t *reader,
                   void *user_data)
{
    struct camera *c = user_data;
    camera2_image_t *image = NULL;

    if (camera2_image_reader_acquire_latest_image(reader, &image) != CAMERA2_OK)
        return;

    if (atomic_load(&c->stopping) || atomic_exchange(&c->pending, true)) {
        camera2_image_destroy(image);
        return;
    }

    camera_frame_t *frame = g_new(camera_frame_t, 1);
    frame->camera = c;
    frame->image = image;
    atomic_fetch_add(&c->refs, 1);
    g_idle_add(show_frame, frame);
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

static void
pick_preview_size(struct camera *c,
                  const aspect_ratio_t *ratio)
{
    int64_t best = -1;

    c->width = 640;
    c->height = 480;

    for (size_t i = 0; i < ratio->preview_count; i++) {
        const camera_size_t *s = &ratio->preview_sizes[i];
        int64_t diff = llabs((int64_t)s->width * s->height - PREVIEW_AREA);
        if (best < 0 || diff < best) {
            best = diff;
            c->width = s->width;
            c->height = s->height;
        }
    }
}

bool
camera_open(const camera_info_t *info,
            const aspect_ratio_t *ratio,
            GError **error)
{
    camera2_status_t status;

    camera_close();

    struct camera *c = g_new0(struct camera, 1);
    c->id = g_strdup(info->id);
    c->info = info;
    c->ratio = ratio;
    c->photo_size = &ratio->photo_sizes[0];
    c->rotation = info->orientation;
    c->mirror = info->front;
    pick_preview_size(c, ratio);
    atomic_init(&c->refs, 1);
    g_mutex_init(&c->lock);
    g_cond_init(&c->cond);
    camera = c;

    c->manager = camera2_manager_new();
    if (!c->manager) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED, "cannot connect to the camera service");
        goto fail;
    }

    status = camera2_image_reader_new_with_usage(c->width, c->height, CAMERA2_IMAGE_FORMAT_YUV_420_888, CAMERA2_HARDWARE_BUFFER_USAGE_GPU_SAMPLED_IMAGE | CAMERA2_HARDWARE_BUFFER_USAGE_CPU_READ_RARELY, MAX_IMAGES, &c->reader);

    if (status != CAMERA2_OK) {
        set_error(error, "cannot create the image reader", status);
        goto fail;
    }

    camera2_image_listener_t image_listener = {
        .user_data = c,
        .on_image_available = on_image_available,
    };
    camera2_image_reader_set_image_listener(c->reader, &image_listener);
    camera2_image_reader_get_window(c->reader, &c->window);

    camera2_device_listener_t device_listener = {
        .user_data = c,
        .on_disconnected = on_device_lost,
        .on_error = on_device_error,
    };
    status = camera2_manager_open_camera(c->manager, c->id, &device_listener, &c->device);
    if (status != CAMERA2_OK) {
        set_error(error, "cannot open the camera", status);
        goto fail;
    }

    g_debug("camera %s open, %d:%d, preview %dx%d", c->id, ratio->width, ratio->height, c->width, c->height);
    return true;

fail:
    camera_close();
    return false;
}

bool
camera_start_preview(camera_frame_func_t func,
                     void *user_data,
                     GError **error)
{
    struct camera *c = camera;
    camera2_status_t status;

    if (!c) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_NOT_INITIALIZED, "no camera is open");
        return false;
    }

    c->frame_func = func;
    c->user_data = user_data;

    status = camera2_session_output_container_new(&c->outputs);
    if (status == CAMERA2_OK)
        status = camera2_session_output_new(c->window, &c->output);
    if (status == CAMERA2_OK)
        status = camera2_session_output_container_add(c->outputs, c->output);
    if (status != CAMERA2_OK) {
        set_error(error, "cannot set up the outputs", status);
        return false;
    }

    camera2_session_listener_t session_listener = {
        .user_data = c,
        .on_closed = on_session_closed,
    };
    status = camera2_device_create_capture_session(c->device, c->outputs, &session_listener, &c->session);
    if (status != CAMERA2_OK) {
        set_error(error, "cannot create the capture session", status);
        return false;
    }

    status = camera2_device_create_capture_request(c->device, CAMERA2_TEMPLATE_PREVIEW, &c->request);
    if (status == CAMERA2_OK)
        status = camera2_output_target_new(c->window, &c->target);
    if (status == CAMERA2_OK)
        status = camera2_request_add_target(c->request, c->target);
    if (status != CAMERA2_OK) {
        set_error(error, "cannot create the preview request", status);
        return false;
    }

    status = camera2_session_set_repeating_request(c->session, NULL, 1, &c->request, NULL);
    if (status != CAMERA2_OK) {
        set_error(error, "cannot start the preview", status);
        return false;
    }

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

void
camera_set_photo_size(const camera_size_t *size)
{
    if (!camera)
        return;

    camera->photo_size = size;
    g_debug("camera %s photo size %dx%d", camera->id, size->width, size->height);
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
    if (c->reader)
        camera2_image_reader_set_image_listener(c->reader, NULL);

    while (atomic_load(&c->pending))
        g_main_context_iteration(NULL, TRUE);

    camera2_request_destroy(c->request);
    camera2_output_target_destroy(c->target);
    camera2_session_output_destroy(c->output);
    camera2_session_output_container_destroy(c->outputs);

    camera = NULL;
    camera_unref(c);
}
