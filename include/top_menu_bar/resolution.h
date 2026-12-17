/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */

#ifndef RESOLUTION_MENU_H
#define RESOLUTION_MENU_H

#include <gtk/gtk.h>

typedef struct resolution_menu ResolutionMenu;

GType
resolution_menu_get_type(void);

#define RESOLUTION_MENU_TYPE (resolution_menu_get_type())
#define RESOLUTION_MENU(obj) G_TYPE_CHECK_INSTANCE_CAST((obj), RESOLUTION_MENU_TYPE, ResolutionMenu)

/**
 * List the photo sizes of the open camera's aspect ratio, in megapixels,
 * and show the one photos will be taken at.
 *
 * @param self Resolution menu
 */
void
resolution_menu_fill(ResolutionMenu *self);

/**
 * Move the list of sizes down from where it would pop up.
 *
 * @param self Resolution menu
 * @param offset Pixels to move the list down by
 */
void
resolution_menu_set_popup_offset(ResolutionMenu *self,
                                 int offset);

#endif /* RESOLUTION_MENU_H */
