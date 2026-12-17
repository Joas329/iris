/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */

#include "top_menu_bar/top_menu_bar.h"
#include "top_menu_bar/aspect_ratio.h"
#include "top_menu_bar/resolution.h"

struct top_menu_bar {
    GtkBox parent_instance;
    GtkRevealer *revealer;
    GtkWidget *notch;
    GtkWidget *menu;
    AspectRatioMenu *ratio;
    ResolutionMenu *resolution;
    GtkEventController *press;
};

typedef struct {
    GtkBoxClass parent_class;
} TopMenuBarClass;

G_DEFINE_FINAL_TYPE(TopMenuBar, top_menu_bar, GTK_TYPE_BOX)

static void
on_ratio_changed(AspectRatioMenu *ratio,
                 TopMenuBar *self)
{
    (void)ratio;

    resolution_menu_fill(self->resolution);
}

static void
on_notch_clicked(GtkButton *notch,
                 TopMenuBar *self)
{
    aspect_ratio_menu_fill(self->ratio);
    resolution_menu_fill(self->resolution);

    gtk_widget_set_visible(GTK_WIDGET(notch), FALSE);
    gtk_revealer_set_reveal_child(self->revealer, TRUE);
}

static int
popup_offset(GtkWidget *widget,
             GtkWidget *menu)
{
    graphene_point_t bottom;

    if (!gtk_widget_compute_point(menu, widget, &GRAPHENE_POINT_INIT(0, gtk_widget_get_height(menu)), &bottom))
        return 0;

    return (int)bottom.y - gtk_widget_get_height(widget) + 7;
}

static void
on_child_revealed(GtkRevealer *revealer,
                  GParamSpec *pspec,
                  TopMenuBar *self)
{
    (void)pspec;

    if (gtk_revealer_get_child_revealed(revealer)) {
        aspect_ratio_menu_set_popup_offset(self->ratio, popup_offset(GTK_WIDGET(self->ratio), self->menu));
        resolution_menu_set_popup_offset(self->resolution, popup_offset(GTK_WIDGET(self->resolution), self->menu));
    }

    if (!gtk_revealer_get_child_revealed(revealer) && !gtk_revealer_get_reveal_child(revealer))
        gtk_widget_set_visible(self->notch, TRUE);
}

static void
on_window_pressed(GtkGestureClick *gesture,
                  int n_press,
                  double x,
                  double y,
                  TopMenuBar *self)
{
    (void)n_press;
    GtkWidget *window = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(gesture));
    GtkWidget *revealer = GTK_WIDGET(self->revealer);
    graphene_point_t point;

    if (!gtk_revealer_get_reveal_child(self->revealer))
        return;

    GdkEvent *event = gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(gesture));
    if (gdk_event_get_surface(event) != gtk_native_get_surface(GTK_NATIVE(window)))
        return;

    if (gtk_widget_compute_point(window, revealer, &GRAPHENE_POINT_INIT(x, y), &point) &&
        gtk_widget_contains(revealer, point.x, point.y))
        return;

    gtk_revealer_set_reveal_child(self->revealer, FALSE);
}

static void
top_menu_bar_root(GtkWidget *widget)
{
    TopMenuBar *self = TOP_MENU_BAR(widget);

    GTK_WIDGET_CLASS(top_menu_bar_parent_class)->root(widget);

    GtkGesture *press = gtk_gesture_click_new();
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(press), GTK_PHASE_CAPTURE);
    g_signal_connect(press, "pressed", G_CALLBACK(on_window_pressed), self);

    self->press = GTK_EVENT_CONTROLLER(press);
    gtk_widget_add_controller(GTK_WIDGET(gtk_widget_get_root(widget)), self->press);
}

static void
top_menu_bar_unroot(GtkWidget *widget)
{
    TopMenuBar *self = TOP_MENU_BAR(widget);

    gtk_widget_remove_controller(GTK_WIDGET(gtk_widget_get_root(widget)), self->press);
    self->press = NULL;

    GTK_WIDGET_CLASS(top_menu_bar_parent_class)->unroot(widget);
}

static void
top_menu_bar_dispose(GObject *object)
{
    gtk_widget_dispose_template(GTK_WIDGET(object), TOP_MENU_BAR_TYPE);
    G_OBJECT_CLASS(top_menu_bar_parent_class)->dispose(object);
}

static void
top_menu_bar_class_init(TopMenuBarClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    GtkWidgetClass *widget_class = GTK_WIDGET_CLASS(klass);

    object_class->dispose = top_menu_bar_dispose;
    widget_class->root = top_menu_bar_root;
    widget_class->unroot = top_menu_bar_unroot;

    g_type_ensure(ASPECT_RATIO_MENU_TYPE);
    g_type_ensure(RESOLUTION_MENU_TYPE);

    gtk_widget_class_set_template_from_resource(widget_class, "/io/furios/Iris/top_menu_bar/top_menu_bar.ui");
    gtk_widget_class_bind_template_child(widget_class, TopMenuBar, revealer);
    gtk_widget_class_bind_template_child(widget_class, TopMenuBar, notch);
    gtk_widget_class_bind_template_child(widget_class, TopMenuBar, menu);
    gtk_widget_class_bind_template_child(widget_class, TopMenuBar, ratio);
    gtk_widget_class_bind_template_child(widget_class, TopMenuBar, resolution);
    gtk_widget_class_bind_template_callback(widget_class, on_notch_clicked);
    gtk_widget_class_bind_template_callback(widget_class, on_child_revealed);
    gtk_widget_class_bind_template_callback(widget_class, on_ratio_changed);
}

static void
top_menu_bar_init(TopMenuBar *self)
{
    gtk_widget_init_template(GTK_WIDGET(self));
}

GtkWidget *
top_menu_bar_new(void)
{
    return g_object_new(TOP_MENU_BAR_TYPE, NULL);
}
