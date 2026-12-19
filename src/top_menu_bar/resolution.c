/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */

#include "top_menu_bar/resolution.h"
#include "camera/camera.h"

struct resolution_menu {
    GtkWidget parent_instance;
    GtkDropDown *dropdown;
    bool filling;
};

typedef struct {
    GtkWidgetClass parent_class;
} ResolutionMenuClass;

G_DEFINE_FINAL_TYPE(ResolutionMenu, resolution_menu, GTK_TYPE_WIDGET)

static void
on_selected(GtkDropDown *dropdown,
            GParamSpec *pspec,
            ResolutionMenu *self)
{
    (void)pspec;
    const aspect_ratio_t *ratio = camera_get_ratio();
    guint selected = gtk_drop_down_get_selected(dropdown);

    if (self->filling || !ratio || selected >= ratio->photo_count)
        return;

    GError *error = NULL;
    if (!camera_set_photo_size(&ratio->photo_sizes[selected], &error)) {
        g_warning("%s", error->message);
        g_error_free(error);
    }
}

void
resolution_menu_fill(ResolutionMenu *self)
{
    const aspect_ratio_t *ratio = camera_get_ratio();
    GtkStringList *list = gtk_string_list_new(NULL);
    guint selected = 0;

    for (size_t i = 0; ratio && i < ratio->photo_count; i++) {
        const camera_size_t *size = &ratio->photo_sizes[i];
        g_autofree char *label = g_strdup_printf("%.1f MP", (double)size->width * size->height / 1e6);

        gtk_string_list_append(list, label);
        if (size == camera_get_photo_size())
            selected = i;
    }

    self->filling = true;
    gtk_drop_down_set_model(self->dropdown, G_LIST_MODEL(list));
    gtk_drop_down_set_selected(self->dropdown, selected);
    self->filling = false;

    g_object_unref(list);
}

void
resolution_menu_set_popup_offset(ResolutionMenu *self,
                                 int offset)
{
    GtkWidget *dropdown = GTK_WIDGET(self->dropdown);

    for (GtkWidget *child = gtk_widget_get_first_child(dropdown); child; child = gtk_widget_get_next_sibling(child))
        if (GTK_IS_POPOVER(child))
            gtk_popover_set_offset(GTK_POPOVER(child), 0, offset);
}

static void
resolution_menu_dispose(GObject *object)
{
    gtk_widget_dispose_template(GTK_WIDGET(object), RESOLUTION_MENU_TYPE);
    G_OBJECT_CLASS(resolution_menu_parent_class)->dispose(object);
}

static void
resolution_menu_class_init(ResolutionMenuClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    GtkWidgetClass *widget_class = GTK_WIDGET_CLASS(klass);

    object_class->dispose = resolution_menu_dispose;

    gtk_widget_class_set_layout_manager_type(widget_class, GTK_TYPE_BIN_LAYOUT);
    gtk_widget_class_set_template_from_resource(widget_class, "/io/furios/Iris/top_menu_bar/resolution.ui");
    gtk_widget_class_bind_template_child(widget_class, ResolutionMenu, dropdown);
    gtk_widget_class_bind_template_callback(widget_class, on_selected);
}

static void
resolution_menu_init(ResolutionMenu *self)
{
    gtk_widget_init_template(GTK_WIDGET(self));
}
