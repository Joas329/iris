/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */

#ifndef VIEWFINDER_H
#define VIEWFINDER_H

#include <gtk/gtk.h>

/**
 * Create the viewfinder: the camera's live preview, fitted into the space it
 * is given. The camera starts when the widget is shown on screen and closes
 * when it is removed, so the window only has to place it.
 *
 * @return The viewfinder widget
 */
GtkWidget *
viewfinder_new(void);

#endif /* VIEWFINDER_H */
