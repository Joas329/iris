/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */

#ifndef SHUTTER_H
#define SHUTTER_H

#include <gtk/gtk.h>

typedef struct shutter Shutter;

GType
shutter_get_type(void);

#define SHUTTER_TYPE (shutter_get_type())
#define SHUTTER(obj) G_TYPE_CHECK_INSTANCE_CAST((obj), SHUTTER_TYPE, Shutter)

#endif /* SHUTTER_H */
