/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */

#include "camera/camera_private.h"

#include <stdlib.h>

#define PREVIEW_AREA (1440 * 1080) /* Ideally, this is the same size as the screen*/
#define MAX_IMAGES 6

struct camera_frame {
    struct camera *camera;
    camera2_image_t *image;
};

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

    atomic_store(&c->preview.pending, false);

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

    if (atomic_load(&c->stopping) || atomic_exchange(&c->preview.pending, true)) {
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
pick_size(struct camera *c)
{
    struct preview_stream *p = &c->preview;
    int64_t best = -1;

    p->width = 640;
    p->height = 480;

    for (size_t i = 0; i < c->ratio->preview_count; i++) {
        const camera_size_t *s = &c->ratio->preview_sizes[i];
        int64_t diff = llabs((int64_t)s->width * s->height - PREVIEW_AREA);
        if (best < 0 || diff < best) {
            best = diff;
            p->width = s->width;
            p->height = s->height;
        }
    }
}

bool
preview_stream_open(struct camera *c,
                    GError **error)
{
    struct preview_stream *p = &c->preview;

    pick_size(c);

    camera2_status_t status = camera2_image_reader_new_with_usage(p->width, p->height, CAMERA2_IMAGE_FORMAT_YUV_420_888, CAMERA2_HARDWARE_BUFFER_USAGE_GPU_SAMPLED_IMAGE | CAMERA2_HARDWARE_BUFFER_USAGE_CPU_READ_RARELY, MAX_IMAGES, &p->reader);
    if (status != CAMERA2_OK) {
        camera_set_error(error, "cannot create the image reader", status);
        return false;
    }

    camera2_image_listener_t listener = {
        .user_data = c,
        .on_image_available = on_image_available,
    };
    camera2_image_reader_set_image_listener(p->reader, &listener);
    camera2_image_reader_get_window(p->reader, &p->window);
    return true;
}

bool
preview_stream_add_output(struct camera *c,
                          GError **error)
{
    struct preview_stream *p = &c->preview;

    camera2_status_t status = camera2_session_output_new(p->window, &p->output);
    if (status == CAMERA2_OK)
        status = camera2_session_output_container_add(c->outputs, p->output);
    if (status != CAMERA2_OK) {
        camera_set_error(error, "cannot set up the preview output", status);
        return false;
    }
    return true;
}

bool
preview_stream_create_request(struct camera *c,
                              GError **error)
{
    struct preview_stream *p = &c->preview;

    camera2_status_t status = camera2_device_create_capture_request(c->device, CAMERA2_TEMPLATE_PREVIEW, &p->request);
    if (status == CAMERA2_OK)
        status = camera2_output_target_new(p->window, &p->target);
    if (status == CAMERA2_OK)
        status = camera2_request_add_target(p->request, p->target);
    if (status != CAMERA2_OK) {
        camera_set_error(error, "cannot create the preview request", status);
        return false;
    }
    return true;
}

void
preview_stream_stop(struct camera *c)
{
    if (c->preview.reader)
        camera2_image_reader_set_image_listener(c->preview.reader, NULL);

    while (atomic_load(&c->preview.pending))
        g_main_context_iteration(NULL, TRUE);
}

void
preview_stream_close(struct camera *c)
{
    camera2_request_destroy(c->preview.request);
    camera2_output_target_destroy(c->preview.target);
    camera2_session_output_destroy(c->preview.output);
}

void
preview_stream_free(struct camera *c)
{
    camera2_image_reader_destroy(c->preview.reader);
}
