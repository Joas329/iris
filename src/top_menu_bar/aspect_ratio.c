/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */

#include "top_menu_bar/aspect_ratio.h"
#include "camera/camera.h"

struct aspect_ratio_menu {
    GtkWidget parent_instance;
    GtkDropDown *dropdown;
    bool filling;
};

typedef struct {
    GtkWidgetClass parent_class;
} AspectRatioMenuClass;

G_DEFINE_FINAL_TYPE(AspectRatioMenu, aspect_ratio_menu, GTK_TYPE_WIDGET)

static guint changed_signal;

static void
on_selected(GtkDropDown *dropdown,
            GParamSpec *pspec,
            AspectRatioMenu *self)
{
    (void)pspec;
    const camera_info_t *info = camera_get_info();
    guint selected = gtk_drop_down_get_selected(dropdown);
    GError *error = NULL;

    if (self->filling || !info || selected >= info->ratio_count)
        return;

    if (&info->ratios[selected] == camera_get_ratio())
        return;

    if (!camera_set_ratio(&info->ratios[selected], &error)) {
        g_warning("%s", error->message);
        g_error_free(error);
    }

    g_signal_emit(self, changed_signal, 0);
}

void
aspect_ratio_menu_fill(AspectRatioMenu *self)
{
    const camera_info_t *info = camera_get_info();
    GtkStringList *list = gtk_string_list_new(NULL);
    guint selected = 0;

    for (size_t i = 0; info && i < info->ratio_count; i++) {
        const aspect_ratio_t *ratio = &info->ratios[i];
        g_autofree char *label = g_strdup_printf("%d:%d", ratio->width, ratio->height);

        gtk_string_list_append(list, label);
        if (ratio == camera_get_ratio())
            selected = i;
    }

    self->filling = true;
    gtk_drop_down_set_model(self->dropdown, G_LIST_MODEL(list));
    gtk_drop_down_set_selected(self->dropdown, selected);
    self->filling = false;

    g_object_unref(list);
}

void
aspect_ratio_menu_set_popup_offset(AspectRatioMenu *self,
                                   int offset)
{
    GtkWidget *dropdown = GTK_WIDGET(self->dropdown);

    for (GtkWidget *child = gtk_widget_get_first_child(dropdown); child; child = gtk_widget_get_next_sibling(child))
        if (GTK_IS_POPOVER(child))
            gtk_popover_set_offset(GTK_POPOVER(child), 0, offset);
}

static void
aspect_ratio_menu_dispose(GObject *object)
{
    gtk_widget_dispose_template(GTK_WIDGET(object), ASPECT_RATIO_MENU_TYPE);
    G_OBJECT_CLASS(aspect_ratio_menu_parent_class)->dispose(object);
}

static void
aspect_ratio_menu_class_init(AspectRatioMenuClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    GtkWidgetClass *widget_class = GTK_WIDGET_CLASS(klass);

    object_class->dispose = aspect_ratio_menu_dispose;

    changed_signal = g_signal_new("changed", G_TYPE_FROM_CLASS(klass), G_SIGNAL_RUN_LAST, 0, NULL, NULL, NULL, G_TYPE_NONE, 0);

    gtk_widget_class_set_layout_manager_type(widget_class, GTK_TYPE_BIN_LAYOUT);
    gtk_widget_class_set_template_from_resource(widget_class, "/io/furios/Iris/top_menu_bar/aspect_ratio.ui");
    gtk_widget_class_bind_template_child(widget_class, AspectRatioMenu, dropdown);
    gtk_widget_class_bind_template_callback(widget_class, on_selected);
}

static void
aspect_ratio_menu_init(AspectRatioMenu *self)
{
    gtk_widget_init_template(GTK_WIDGET(self));
}
