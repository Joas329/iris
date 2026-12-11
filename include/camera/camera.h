/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */
 
#ifndef CAMERA_H
#define CAMERA_H

#include "camera/camera_parameters.h"

#include <gtk/gtk.h>
#include <stdbool.h>

/**
 * Open a camera. The app has one camera open at a time: opening another
 * closes the current one first.
 *
 * @param info Camera from camera_parameters_get()
 * @param ratio One of the camera's aspect ratios
 * @param error Return location for an error, or NULL
 * @return true on success
 */
bool
camera_open(const camera_info_t *info,
            const aspect_ratio_t *ratio,
            GError **error);

/**
 * Start showing the open camera's frames in a picture. Frames are converted
 * on the camera's threads and shown on the GTK main thread.
 *
 * @param picture Picture to show the frames in
 * @param error Return location for an error, or NULL
 * @return true on success
 */
bool
camera_start_preview(GtkPicture *picture,
                     GError **error);

/**
 * Read the camera parameters, open the first back camera in its largest
 * aspect ratio and start its preview. Call once at startup.
 *
 * @param picture Picture to show the frames in
 * @param error Return location for an error, or NULL
 * @return true on success
 */
bool
camera_start(GtkPicture *picture,
             GError **error);

/**
 * Stop the preview and close the open camera, if any. Call from the GTK
 * main thread.
 */
void
camera_close(void);

#endif /* CAMERA_H */
