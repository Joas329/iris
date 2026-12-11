/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */

#include "viewfinder.h"

#include "camera/camera.h"

static void
on_realize(GtkWidget *overlay,
           gpointer user_data)
{
    GtkPicture *picture = user_data;
    GError *error = NULL;

    if (camera_start(picture, &error))
        return;

    g_warning("%s", error->message);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), gtk_label_new(error->message));
    g_error_free(error);
}

static void
on_unrealize(GtkWidget *overlay,
             gpointer user_data)
{
    (void)overlay, (void)user_data;

    camera_close();
    camera_parameters_free();
}

GtkWidget *
viewfinder_new(void)
{
    GtkWidget *picture = gtk_picture_new();
    gtk_picture_set_content_fit(GTK_PICTURE(picture), GTK_CONTENT_FIT_CONTAIN);

    GtkWidget *overlay = gtk_overlay_new();
    gtk_overlay_set_child(GTK_OVERLAY(overlay), picture);

    g_signal_connect(overlay, "realize", G_CALLBACK(on_realize), picture);
    g_signal_connect(overlay, "unrealize", G_CALLBACK(on_unrealize), NULL);
    return overlay;
}

