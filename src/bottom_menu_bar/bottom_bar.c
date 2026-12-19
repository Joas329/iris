/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */

#include "bottom_menu_bar/bottom_bar.h"
#include "bottom_menu_bar/shutter.h"
#include "camera/camera.h"

struct bottom_bar {
    GtkBox parent_instance;
};

typedef struct {
    GtkBoxClass parent_class;
} BottomBarClass;

G_DEFINE_FINAL_TYPE(BottomBar, bottom_bar, GTK_TYPE_BOX)

static void
on_flip_clicked(GtkButton *button,
                BottomBar *self)
{
    (void)button, (void)self;
    GError *error = NULL;

    if (!camera_flip(&error)) {
        g_warning("%s", error->message);
        g_error_free(error);
    }
}

static void
bottom_bar_dispose(GObject *object)
{
    gtk_widget_dispose_template(GTK_WIDGET(object), BOTTOM_BAR_TYPE);
    G_OBJECT_CLASS(bottom_bar_parent_class)->dispose(object);
}

static void
bottom_bar_class_init(BottomBarClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    GtkWidgetClass *widget_class = GTK_WIDGET_CLASS(klass);

    object_class->dispose = bottom_bar_dispose;

    g_type_ensure(SHUTTER_TYPE);

    gtk_widget_class_set_template_from_resource(widget_class, "/io/furios/Iris/bottom_menu_bar/bottom_bar.ui");
    gtk_widget_class_bind_template_callback(widget_class, on_flip_clicked);
}

static void
bottom_bar_init(BottomBar *self)
{
    gtk_widget_init_template(GTK_WIDGET(self));
}

GtkWidget *
bottom_bar_new(void)
{
    return g_object_new(BOTTOM_BAR_TYPE, NULL);
}
