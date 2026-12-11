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

struct camera {
    char *id;
    GtkPicture *picture;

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

struct frame {
    struct camera *camera;
    GBytes *pixels;
    int width, height, stride;
};

static void
set_error(GError **error,
          const char *what,
          camera2_status_t status)
{
    g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED, "%s: %s", what, camera2_status_to_string(status));
}

static uint8_t
clamp_u8(int v)
{
    return v < 0 ? 0 : v > 255 ? 255 : v;
}

static struct frame *
convert(struct camera *c,
        const camera2_image_t *image)
{
    int32_t w, h, y_row, u_row, v_row, u_pixel, v_pixel;
    uint8_t *y_data, *u_data, *v_data;
    int y_len, u_len, v_len;

    if (camera2_image_get_width(image, &w) != CAMERA2_OK ||
        camera2_image_get_height(image, &h) != CAMERA2_OK ||
        camera2_image_get_plane_row_stride(image, 0, &y_row) != CAMERA2_OK ||
        camera2_image_get_plane_row_stride(image, 1, &u_row) != CAMERA2_OK ||
        camera2_image_get_plane_row_stride(image, 2, &v_row) != CAMERA2_OK ||
        camera2_image_get_plane_pixel_stride(image, 1, &u_pixel) != CAMERA2_OK ||
        camera2_image_get_plane_pixel_stride(image, 2, &v_pixel) != CAMERA2_OK ||
        camera2_image_get_plane_data(image, 0, &y_data, &y_len) != CAMERA2_OK ||
        camera2_image_get_plane_data(image, 1, &u_data, &u_len) != CAMERA2_OK ||
        camera2_image_get_plane_data(image, 2, &v_data, &v_len) != CAMERA2_OK)
        return NULL;

    bool swap = c->rotation == 90 || c->rotation == 270;
    int out_w = swap ? h : w;
    int out_h = swap ? w : h;
    int stride = out_w * 3;
    uint8_t *rgb = g_malloc((size_t)stride * out_h);

    for (int y = 0; y < h; y++) {
        const uint8_t *y_line = y_data + (size_t)y * y_row;
        const uint8_t *u_line = u_data + (size_t)(y / 2) * u_row;
        const uint8_t *v_line = v_data + (size_t)(y / 2) * v_row;

        for (int x = 0; x < w; x++) {
            int luma = y_line[x];
            int u = u_line[(x / 2) * u_pixel] - 128;
            int v = v_line[(x / 2) * v_pixel] - 128;

            /* BT.601, in fixed point with 8 fractional bits. */
            uint8_t r = clamp_u8(luma + ((359 * v) >> 8));
            uint8_t g = clamp_u8(luma - ((88 * u + 183 * v) >> 8));
            uint8_t b = clamp_u8(luma + ((454 * u) >> 8));

            int dx, dy;
            switch (c->rotation) {
            case 90:  dx = h - 1 - y; dy = x;         break;
            case 180: dx = w - 1 - x; dy = h - 1 - y; break;
            case 270: dx = y;         dy = w - 1 - x; break;
            default:  dx = x;         dy = y;         break;
            }
            if (c->mirror)
                dx = out_w - 1 - dx;

            uint8_t *p = rgb + (size_t)dy * stride + (size_t)dx * 3;
            p[0] = r;
            p[1] = g;
            p[2] = b;
        }
    }

    struct frame *f = g_new(struct frame, 1);
    f->camera = c;
    f->pixels = g_bytes_new_take(rgb, (size_t)stride * out_h);
    f->width = out_w;
    f->height = out_h;
    f->stride = stride;
    return f;
}

static gboolean
show_frame(gpointer data)
{
    struct frame *f = data;
    struct camera *c = f->camera;

    if (!atomic_load(&c->stopping)) {
        GdkTexture *texture = gdk_memory_texture_new(f->width, f->height, GDK_MEMORY_R8G8B8,
                                                     f->pixels, f->stride);
        gtk_picture_set_paintable(c->picture, GDK_PAINTABLE(texture));
        g_object_unref(texture);
    }

    g_bytes_unref(f->pixels);
    g_free(f);
    atomic_store(&c->pending, false);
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

    struct frame *f = convert(c, image);
    camera2_image_destroy(image);

    if (f)
        g_idle_add(show_frame, f);
    else
        atomic_store(&c->pending, false);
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
    c->rotation = info->orientation;
    c->mirror = info->front;
    pick_preview_size(c, ratio);
    g_mutex_init(&c->lock);
    g_cond_init(&c->cond);
    camera = c;

    c->manager = camera2_manager_new();
    if (!c->manager) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED, "cannot connect to the camera service");
        goto fail;
    }

    status = camera2_image_reader_new(c->width, c->height, CAMERA2_IMAGE_FORMAT_YUV_420_888, 4, &c->reader);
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
camera_start_preview(GtkPicture *picture,
                     GError **error)
{
    struct camera *c = camera;
    camera2_status_t status;

    if (!c) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_NOT_INITIALIZED, "no camera is open");
        return false;
    }

    c->picture = picture;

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

bool
camera_start(GtkPicture *picture,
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

    return camera_open(info, &info->ratios[0], error) && camera_start_preview(picture, error);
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
    camera2_image_reader_destroy(c->reader);
    camera2_manager_destroy(c->manager);

    g_mutex_clear(&c->lock);
    g_cond_clear(&c->cond);
    g_free(c->id);
    g_free(c);
    camera = NULL;
}

