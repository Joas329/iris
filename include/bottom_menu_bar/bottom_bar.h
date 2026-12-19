/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */

#ifndef BOTTOM_BAR_H
#define BOTTOM_BAR_H

#include <gtk/gtk.h>

typedef struct bottom_bar BottomBar;

GType
bottom_bar_get_type(void);

#define BOTTOM_BAR_TYPE (bottom_bar_get_type())
#define BOTTOM_BAR(obj) G_TYPE_CHECK_INSTANCE_CAST((obj), BOTTOM_BAR_TYPE, BottomBar)

/**
 * Create the bar at the bottom of the app, holding the shutter. Place it
 * over the bottom of the window.
 *
 * @return The bottom bar
 */
GtkWidget *
bottom_bar_new(void);

#endif /* BOTTOM_BAR_H */

