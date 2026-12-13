/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */


#include "camera/camera.h"
#include "viewfinder/preview.h"
#include "viewfinder/viewfinder.h"

static GdkColorState *
yuv_color_state(void)
{
    static GdkColorState *state;

    /* Android's YUV is JFIF: BT.601 in the full range. */
    if (!state) {
        GdkCicpParams *params = gdk_cicp_params_new();
        gdk_cicp_params_set_color_primaries(params, 1);
        gdk_cicp_params_set_transfer_function(params, 13);
        gdk_cicp_params_set_matrix_coefficients(params, 6);
        gdk_cicp_params_set_range(params, GDK_CICP_RANGE_FULL);
        state = gdk_cicp_params_build_color_state(params, NULL);
        g_object_unref(params);
    }

    return state;
}

static void
release_frame(gpointer data)
{
    camera_frame_release(data);
}

static GdkTexture *
texture_from_frame(camera_frame_t *frame,
                   GError **error)
{
    camera2_dmabuf_t dmabuf;

    camera2_status_t status = camera2_image_get_dmabuf(camera_frame_get_image(frame), &dmabuf);
    if (status != CAMERA2_OK) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "cannot describe the frame: %s",
                    camera2_status_to_string(status));
        return NULL;
    }

    GdkDmabufTextureBuilder *builder = gdk_dmabuf_texture_builder_new();
    gdk_dmabuf_texture_builder_set_display(builder, gdk_display_get_default());
    gdk_dmabuf_texture_builder_set_width(builder, dmabuf.width);
    gdk_dmabuf_texture_builder_set_height(builder, dmabuf.height);
    gdk_dmabuf_texture_builder_set_fourcc(builder, dmabuf.fourcc);
    gdk_dmabuf_texture_builder_set_modifier(builder, dmabuf.modifier);
    gdk_dmabuf_texture_builder_set_n_planes(builder, dmabuf.n_planes);
    for (unsigned int i = 0; i < dmabuf.n_planes; i++) {
        gdk_dmabuf_texture_builder_set_fd(builder, i, dmabuf.fd);
        gdk_dmabuf_texture_builder_set_offset(builder, i, dmabuf.planes[i].offset);
        gdk_dmabuf_texture_builder_set_stride(builder, i, dmabuf.planes[i].stride);
    }
    if (yuv_color_state())
        gdk_dmabuf_texture_builder_set_color_state(builder, yuv_color_state());

    GdkTexture *texture = gdk_dmabuf_texture_builder_build(builder, release_frame, frame, error);
    g_object_unref(builder);
    return texture;
}

static void
on_frame(camera_frame_t *frame,
         int rotation,
         bool mirror,
         void *user_data)
{
    Preview *preview = user_data;
    GError *error = NULL;

    GdkTexture *texture = texture_from_frame(frame, &error);
    if (!texture) {
        g_warning("%s", error->message);
        g_error_free(error);
        camera_frame_release(frame);
        return;
    }

    preview_set_texture(preview, texture, rotation, mirror);
    g_object_unref(texture);
}

static void
on_realize(GtkWidget *overlay,
           gpointer user_data)
{
    GError *error = NULL;

    if (camera_start(on_frame, user_data, &error))
        return;

    g_warning("%s", error->message);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), gtk_label_new(error->message));
    g_error_free(error);
}

static void
on_unrealize(GtkWidget *overlay,
             gpointer user_data)
{
    (void)overlay;

    preview_set_texture(PREVIEW(user_data), NULL, 0, false);
    camera_close();
    camera_parameters_free();
}

GtkWidget *
viewfinder_new(void)
{
    GtkWidget *preview = preview_new();

    GtkWidget *overlay = gtk_overlay_new();
    gtk_overlay_set_child(GTK_OVERLAY(overlay), preview);

    g_signal_connect(overlay, "realize", G_CALLBACK(on_realize), preview);
    g_signal_connect(overlay, "unrealize", G_CALLBACK(on_unrealize), preview);
    return overlay;
}
