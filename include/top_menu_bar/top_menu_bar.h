/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */

#ifndef TOP_MENU_BAR_H
#define TOP_MENU_BAR_H

#include <gtk/gtk.h>

/**
 * Create the bar at the top of the app: a small notch that, when pressed,
 * disappears and pulls a menu down. Pressing anywhere outside the menu
 * pushes it back up and brings the notch back. Place it over the top of the
 * window.
 *
 * @return The top menu bar
 */
GtkWidget *
top_menu_bar_new(void);

#endif /* TOP_MENU_BAR_H */
