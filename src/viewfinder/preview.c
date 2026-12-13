/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */

#include "viewfinder/preview.h"

#include <math.h>

struct preview {
    GtkWidget parent_instance;
    GdkTexture *texture;
    int rotation;
    bool mirror;
    double logged_scale;
};

typedef struct {
    GtkWidgetClass parent_class;
} PreviewClass;

G_DEFINE_FINAL_TYPE(Preview, preview, GTK_TYPE_WIDGET)

static void
preview_snapshot(GtkWidget *widget,
                 GtkSnapshot *snapshot)
{
    Preview *self = PREVIEW(widget);

    if (!self->texture)
        return;

    float width = gtk_widget_get_width(widget);
    float height = gtk_widget_get_height(widget);
    float texture_w = gdk_texture_get_width(self->texture);
    float texture_h = gdk_texture_get_height(self->texture);

    bool swap = self->rotation == 90 || self->rotation == 270;
    float shown_w = swap ? texture_h : texture_w;
    float shown_h = swap ? texture_w : texture_h;
    float scale = MIN(width / shown_w, height / shown_h);

    GdkSurface *surface = gtk_native_get_surface(gtk_widget_get_native(widget));

    double pixels = 1;
    if (surface)
        pixels = gdk_surface_get_scale(surface);

    float centre_x = roundf(width / 2 * pixels) / pixels;
    float centre_y = roundf(height / 2 * pixels) / pixels;

    if (scale * pixels != self->logged_scale) {
        g_debug("preview %gx%g at %.4f screen pixels per pixel, widget %gx%g, surface scale %.3f", texture_w, texture_h, scale * pixels, width, height, pixels);
        self->logged_scale = scale * pixels;
    }

    gtk_snapshot_save(snapshot);
    gtk_snapshot_translate(snapshot, &GRAPHENE_POINT_INIT(centre_x, centre_y));
    if (self->mirror)
        gtk_snapshot_scale(snapshot, -1, 1);
    gtk_snapshot_rotate(snapshot, self->rotation);

    /* Not append_scaled_texture: asking for a filter turns straight lines in YUV dmabufs into step artfacts. */
    gtk_snapshot_append_texture(snapshot, self->texture, &GRAPHENE_RECT_INIT(-texture_w * scale / 2, -texture_h * scale / 2, texture_w * scale, texture_h * scale));
    gtk_snapshot_restore(snapshot);
}

static void
preview_dispose(GObject *object)
{
    Preview *self = PREVIEW(object);

    g_clear_object(&self->texture);
    G_OBJECT_CLASS(preview_parent_class)->dispose(object);
}

static void
preview_class_init(PreviewClass *klass)
{
    G_OBJECT_CLASS(klass)->dispose = preview_dispose;
    GTK_WIDGET_CLASS(klass)->snapshot = preview_snapshot;
}

static void
preview_init(Preview *self)
{
    gtk_widget_set_hexpand(GTK_WIDGET(self), TRUE);
    gtk_widget_set_vexpand(GTK_WIDGET(self), TRUE);
}

GtkWidget *
preview_new(void)
{
    return g_object_new(PREVIEW_TYPE, NULL);
}

void
preview_set_texture(Preview *self,
                    GdkTexture *texture,
                    int rotation,
                    bool mirror)
{
    g_set_object(&self->texture, texture);
    self->rotation = rotation;
    self->mirror = mirror;
    gtk_widget_queue_draw(GTK_WIDGET(self));
}
