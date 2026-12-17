/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */

#include "top_menu_bar/top_menu_bar.h"

#define SLIDE_DURATION_MS 250
#define MARGIN_PX 7
#define NOTCH_SIZE_PX 30
#define MENU_HEIGHT_PX 55

static void
on_notch_clicked(GtkButton *notch,
                 gpointer user_data)
{
    GtkRevealer *revealer = user_data;

    gtk_widget_set_visible(GTK_WIDGET(notch), FALSE);
    gtk_revealer_set_reveal_child(revealer, TRUE);
}

static void
on_child_revealed(GObject *object,
                  GParamSpec *pspec,
                  gpointer user_data)
{
    (void)pspec;
    GtkRevealer *revealer = GTK_REVEALER(object);
    GtkWidget *notch = user_data;

    if (!gtk_revealer_get_child_revealed(revealer) && !gtk_revealer_get_reveal_child(revealer))
        gtk_widget_set_visible(notch, TRUE);
}

static void
on_window_pressed(GtkGestureClick *gesture,
                  int n_press,
                  double x,
                  double y,
                  gpointer user_data)
{
    (void)n_press;
    GtkWidget *revealer = user_data;
    GtkWidget *window = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(gesture));
    graphene_point_t point;

    if (!gtk_revealer_get_reveal_child(GTK_REVEALER(revealer)))
        return;

    if (gtk_widget_compute_point(window, revealer, &GRAPHENE_POINT_INIT(x, y), &point) &&
        gtk_widget_contains(revealer, point.x, point.y))
        return;

    gtk_revealer_set_reveal_child(GTK_REVEALER(revealer), FALSE);
}

static void
on_realize(GtkWidget *bar,
           gpointer user_data)
{
    GtkWidget *revealer = user_data;
    GtkWidget *window = GTK_WIDGET(gtk_widget_get_root(bar));
    GtkGesture *press = gtk_gesture_click_new();

    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(press), GTK_PHASE_CAPTURE);
    g_signal_connect(press, "pressed", G_CALLBACK(on_window_pressed), revealer);
    gtk_widget_add_controller(window, GTK_EVENT_CONTROLLER(press));
}

GtkWidget *
top_menu_bar_new(void)
{
    GtkWidget *menu = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_set_size_request(menu, -1, MENU_HEIGHT_PX);
    gtk_widget_set_margin_start(menu, MARGIN_PX);
    gtk_widget_set_margin_end(menu, MARGIN_PX);
    gtk_widget_set_margin_top(menu, MARGIN_PX);
    gtk_widget_add_css_class(menu, "osd");
    gtk_widget_add_css_class(menu, "toolbar");

    GtkWidget *revealer = gtk_revealer_new();
    gtk_revealer_set_transition_type(GTK_REVEALER(revealer), GTK_REVEALER_TRANSITION_TYPE_SLIDE_DOWN);
    gtk_revealer_set_transition_duration(GTK_REVEALER(revealer), SLIDE_DURATION_MS);
    gtk_revealer_set_child(GTK_REVEALER(revealer), menu);

    GtkWidget *icon = gtk_image_new_from_icon_name("pan-down-symbolic");
    gtk_image_set_pixel_size(GTK_IMAGE(icon), NOTCH_SIZE_PX);

    GtkWidget *notch = gtk_button_new();
    gtk_button_set_child(GTK_BUTTON(notch), icon);
    gtk_widget_set_halign(notch, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_top(notch, MARGIN_PX);
    gtk_widget_add_css_class(notch, "flat");
    g_signal_connect(notch, "clicked", G_CALLBACK(on_notch_clicked), revealer);
    g_signal_connect(revealer, "notify::child-revealed", G_CALLBACK(on_child_revealed), notch);

    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_valign(bar, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(bar), revealer);
    gtk_box_append(GTK_BOX(bar), notch);
    g_signal_connect(bar, "realize", G_CALLBACK(on_realize), revealer);
    return bar;
}
