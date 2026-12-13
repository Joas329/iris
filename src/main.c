/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */

#include "viewfinder/viewfinder.h"

#include <adwaita.h>

static void
activate(GtkApplication *app,
         gpointer user_data)
{
    (void)user_data;

    GtkWidget *window = adw_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(window), "Iris");
    gtk_window_set_default_size(GTK_WINDOW(window), 360, 720);

    GtkWidget *overlay = gtk_overlay_new();
    gtk_overlay_set_child(GTK_OVERLAY(overlay), viewfinder_new());

    GtkWidget *toolbar = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(toolbar), adw_header_bar_new());
    adw_toolbar_view_set_top_bar_style(ADW_TOOLBAR_VIEW(toolbar), ADW_TOOLBAR_FLAT);
    adw_toolbar_view_set_extend_content_to_top_edge(ADW_TOOLBAR_VIEW(toolbar), TRUE);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(toolbar), overlay);

    adw_application_window_set_content(ADW_APPLICATION_WINDOW(window), toolbar);
    gtk_window_present(GTK_WINDOW(window));
}

int
main(int argc,
     char **argv)
{
    g_setenv("GSK_RENDERER", "vulkan", FALSE);

    AdwApplication *app = adw_application_new("io.furios.Iris", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);

    int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return status;
}
