/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */

#include "bottom_menu_bar/bottom_bar.h"
#include "top_menu_bar/top_menu_bar.h"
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
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), top_menu_bar_new());
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), bottom_bar_new());

    adw_application_window_set_content(ADW_APPLICATION_WINDOW(window), overlay);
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
