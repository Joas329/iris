/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */

#ifndef PREVIEW_H
#define PREVIEW_H

#include <gtk/gtk.h>
#include <stdbool.h>

typedef struct preview Preview;

GType
preview_get_type(void);

#define PREVIEW_TYPE (preview_get_type())
#define PREVIEW(obj) G_TYPE_CHECK_INSTANCE_CAST((obj), PREVIEW_TYPE, Preview)

/**
 * Create a preview: a widget that draws a texture rotated, mirrored and
 * fitted into its space, like a picture that can turn.
 *
 * @return The preview widget
 */
GtkWidget *
preview_new(void);

/**
 * Show a texture.
 *
 * @param self Preview
 * @param texture Texture to show, or NULL to show nothing
 * @param rotation Clockwise rotation in degrees to show it upright
 * @param mirror Whether to mirror it after rotating it
 */
void
preview_set_texture(Preview *self,
                    GdkTexture *texture,
                    int rotation,
                    bool mirror);

#endif /* PREVIEW_H */
