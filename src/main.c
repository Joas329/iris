/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */
 
#include "camera/camera.h"

#include <adwaita.h>

static void
activate(GtkApplication *app,
         gpointer user_data)
{
    (void)user_data;

    GtkWidget *window = adw_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(window), "Iris");
    gtk_window_set_default_size(GTK_WINDOW(window), 360, 720);

    GtkWidget *picture = gtk_picture_new();
    gtk_picture_set_content_fit(GTK_PICTURE(picture), GTK_CONTENT_FIT_CONTAIN);

    GtkWidget *overlay = gtk_overlay_new();
    gtk_overlay_set_child(GTK_OVERLAY(overlay), picture);

    GtkWidget *toolbar = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(toolbar), adw_header_bar_new());
    adw_toolbar_view_set_top_bar_style(ADW_TOOLBAR_VIEW(toolbar), ADW_TOOLBAR_FLAT);
    adw_toolbar_view_set_extend_content_to_top_edge(ADW_TOOLBAR_VIEW(toolbar), TRUE);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(toolbar), overlay);

    adw_application_window_set_content(ADW_APPLICATION_WINDOW(window), toolbar);
    gtk_window_present(GTK_WINDOW(window));

    GError *error = NULL;
    if (camera_start(GTK_PICTURE(picture), &error))
        return;

    g_warning("%s", error->message);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), gtk_label_new(error->message));
    g_error_free(error);
}

static void
on_shutdown(GApplication *app,
            gpointer user_data)
{
    (void)app, (void)user_data;

    camera_close();
    camera_parameters_free();
}

int
main(int argc,
     char **argv)
{
    AdwApplication *app = adw_application_new("io.furios.Iris", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);
    g_signal_connect(app, "shutdown", G_CALLBACK(on_shutdown), NULL);

    int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return status;
}
