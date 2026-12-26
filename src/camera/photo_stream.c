/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */

#include "camera/camera_private.h"

#define MAX_PHOTOS 2
#define JPEG_QUALITY 95

struct photo {
    struct camera *camera;
    GBytes *jpeg;
    GError *error;
};

static gboolean
deliver_photo(gpointer data)
{
    struct photo *photo = data;
    struct camera *c = photo->camera;

    c->photo.func(photo->jpeg, photo->error, c->photo.user_data);

    if (photo->jpeg)
        g_bytes_unref(photo->jpeg);
    if (photo->error)
        g_error_free(photo->error);
    camera_unref(c);
    g_free(photo);
    return G_SOURCE_REMOVE;
}

static void
queue_photo(struct camera *c,
            GBytes *jpeg,
            GError *error)
{
    struct photo *photo = g_new(struct photo, 1);
    photo->camera = c;
    photo->jpeg = jpeg;
    photo->error = error;
    atomic_fetch_add(&c->refs, 1);
    g_idle_add(deliver_photo, photo);
}

static void
on_photo_available(camera2_image_reader_t *reader,
                   void *user_data)
{
    struct camera *c = user_data;
    camera2_image_t *image = NULL;
    GBytes *jpeg = NULL;
    uint8_t *data;
    int length;

    if (camera2_image_reader_acquire_next_image(reader, &image) != CAMERA2_OK)
        return;

    if (camera2_image_get_plane_data(image, 0, &data, &length) == CAMERA2_OK)
        jpeg = g_bytes_new(data, length);
    camera2_image_destroy(image);

    if (!atomic_exchange(&c->photo.taking, false)) {
        if (jpeg)
            g_bytes_unref(jpeg);
        return;
    }

    if (jpeg)
        queue_photo(c, jpeg, NULL);
    else
        queue_photo(c, NULL, g_error_new(G_IO_ERROR, G_IO_ERROR_FAILED, "cannot read the photo"));
}

static void
on_photo_failed(camera2_session_t *session,
                camera2_request_t *request,
                const camera2_capture_failure_t *failure,
                void *user_data)
{
    (void)session, (void)request;
    struct camera *c = user_data;

    if (atomic_exchange(&c->photo.taking, false))
        queue_photo(c, NULL, g_error_new(G_IO_ERROR, G_IO_ERROR_FAILED, "the photo failed, reason %d", failure->reason));
}

bool
photo_stream_open(struct camera *c,
                  GError **error)
{
    struct photo_stream *p = &c->photo;

    camera2_status_t status = camera2_image_reader_new(c->photo_size->width, c->photo_size->height, CAMERA2_IMAGE_FORMAT_JPEG, MAX_PHOTOS, &p->reader);
    if (status != CAMERA2_OK) {
        camera_set_error(error, "cannot create the photo reader", status);
        return false;
    }

    camera2_image_listener_t listener = {
        .user_data = c,
        .on_image_available = on_photo_available,
    };
    camera2_image_reader_set_image_listener(p->reader, &listener);
    camera2_image_reader_get_window(p->reader, &p->window);
    return true;
}

bool
photo_stream_add_output(struct camera *c,
                        GError **error)
{
    struct photo_stream *p = &c->photo;

    camera2_status_t status = camera2_session_output_new(p->window, &p->output);
    if (status == CAMERA2_OK)
        status = camera2_session_output_container_add(c->outputs, p->output);
    if (status != CAMERA2_OK) {
        camera_set_error(error, "cannot set up the photo output", status);
        return false;
    }
    return true;
}

bool
photo_stream_create_request(struct camera *c,
                            GError **error)
{
    struct photo_stream *p = &c->photo;
    uint8_t quality = JPEG_QUALITY;
    int32_t orientation = c->rotation;

    camera2_status_t status = camera2_device_create_capture_request(c->device, CAMERA2_TEMPLATE_STILL_CAPTURE, &p->request);
    if (status == CAMERA2_OK)
        status = camera2_output_target_new(p->window, &p->target);
    if (status == CAMERA2_OK)
        status = camera2_request_add_target(p->request, p->target);
    if (status == CAMERA2_OK)
        status = camera2_request_set_entry_u8(p->request, CAMERA2_JPEG_QUALITY, 1, &quality);
    if (status == CAMERA2_OK)
        status = camera2_request_set_entry_i32(p->request, CAMERA2_JPEG_ORIENTATION, 1, &orientation);
    if (status != CAMERA2_OK) {
        camera_set_error(error, "cannot create the photo request", status);
        return false;
    }
    return true;
}

void
photo_stream_stop(struct camera *c)
{
    if (c->photo.reader)
        camera2_image_reader_set_image_listener(c->photo.reader, NULL);

    if (atomic_exchange(&c->photo.taking, false)) {
        GError *closed = g_error_new(G_IO_ERROR, G_IO_ERROR_CANCELLED, "the camera closed before the photo was taken");
        c->photo.func(NULL, closed, c->photo.user_data);
        g_error_free(closed);
    }
}

void
photo_stream_close(struct camera *c)
{
    camera2_request_destroy(c->photo.request);
    camera2_output_target_destroy(c->photo.target);
    camera2_session_output_destroy(c->photo.output);
}

void
photo_stream_free(struct camera *c)
{
    camera2_image_reader_destroy(c->photo.reader);
}

bool
camera_take_photo(camera_photo_func_t func,
                  void *user_data,
                  GError **error)
{
    struct camera *c = camera_get();

    if (!c || !c->session) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_NOT_INITIALIZED, "no camera is running");
        return false;
    }

    if (c->mode != CAMERA_MODE_PHOTO) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "not in photo mode");
        return false;
    }

    if (atomic_exchange(&c->photo.taking, true)) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_BUSY, "a photo is already being taken");
        return false;
    }

    c->photo.func = func;
    c->photo.user_data = user_data;

    camera2_capture_listener_t listener = {
        .user_data = c,
        .on_failed = on_photo_failed,
    };
    camera2_status_t status = camera2_session_capture(c->session, &listener, 1, &c->photo.request, NULL);
    if (status != CAMERA2_OK) {
        atomic_store(&c->photo.taking, false);
        camera_set_error(error, "cannot take the photo", status);
        return false;
    }

    return true;
}
