/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */

#ifndef ASPECT_RATIO_MENU_H
#define ASPECT_RATIO_MENU_H

#include <gtk/gtk.h>

typedef struct aspect_ratio_menu AspectRatioMenu;

GType
aspect_ratio_menu_get_type(void);

#define ASPECT_RATIO_MENU_TYPE (aspect_ratio_menu_get_type())
#define ASPECT_RATIO_MENU(obj) G_TYPE_CHECK_INSTANCE_CAST((obj), ASPECT_RATIO_MENU_TYPE, AspectRatioMenu)

/**
 * List the open camera's aspect ratios and show the one it is open in.
 * Picking another opens the camera again in it and emits "changed".
 *
 * @param self Aspect ratio menu
 */
void
aspect_ratio_menu_fill(AspectRatioMenu *self);

/**
 * Move the list of ratios down from where it would pop up.
 *
 * @param self Aspect ratio menu
 * @param offset Pixels to move the list down by
 */
void
aspect_ratio_menu_set_popup_offset(AspectRatioMenu *self,
                                   int offset);

#endif /* ASPECT_RATIO_MENU_H */

