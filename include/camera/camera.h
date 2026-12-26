/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */
 
#ifndef CAMERA_H
#define CAMERA_H

#include "camera/camera_parameters.h"

#include <camera2/camera2.h>
#include <gtk/gtk.h>
#include <stdbool.h>

typedef enum camera_mode {
    CAMERA_MODE_PHOTO,
    CAMERA_MODE_VIDEO,
} camera_mode_t;

/* A preview frame from the open camera. */
typedef struct camera_frame camera_frame_t;

/**
 * Called on the GTK main thread with every preview frame. The frame is in
 * the sensor's orientation, the receiver rotates and mirrors it when drawing.
 * The receiver owns the frame and gives it back with camera_frame_release().
 *
 * @param frame The frame
 * @param rotation Clockwise rotation in degrees to show the frame upright
 * @param mirror Whether to mirror the frame after rotating it
 * @param user_data Data passed to camera_start_preview()
 */
typedef void (*camera_frame_func_t)(camera_frame_t *frame,
                                    int rotation,
                                    bool mirror,
                                    void *user_data);

/**
 * Called on the GTK main thread with a photo from camera_take_photo().
 *
 * @param jpeg The photo as a JPEG file, or NULL if it could not be taken;
 *             valid during the call, take a reference to keep it
 * @param error Why there is no photo, or NULL
 * @param user_data Data passed to camera_take_photo()
 */
typedef void (*camera_photo_func_t)(GBytes *jpeg,
                                    const GError *error,
                                    void *user_data);

/**
 * Called on the GTK main thread once a recording from
 * camera_start_recording() is over, with its file or why it failed.
 *
 * @param path The video file, or NULL if the recording failed
 * @param error Why it failed, or NULL
 * @param user_data Data passed to camera_start_recording()
 */
typedef void (*camera_video_func_t)(const char *path,
                                    const GError *error,
                                    void *user_data);

/**
 * Get a frame's image, a YUV_420_888 image that camera2_image_get_dmabuf()
 * can describe.
 *
 * @param frame Frame
 * @return The image, valid until the frame is released
 */
camera2_image_t *
camera_frame_get_image(const camera_frame_t *frame);

/**
 * Give a frame back. Can be called from any thread, also after the camera
 * has been closed.
 *
 * @param frame Frame from a camera_frame_func_t
 */
void
camera_frame_release(camera_frame_t *frame);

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
 * Start the open camera's preview. Frames are handed to func on the GTK main
 * thread, without being copied.
 *
 * @param func Function to call with every frame
 * @param user_data Data to pass to func
 * @param error Return location for an error, or NULL
 * @return true on success
 */
bool
camera_start_preview(camera_frame_func_t func,
                     void *user_data,
                     GError **error);

/**
 * Get the open camera.
 *
 * @return The open camera's parameters, or NULL if none is open
 */
const camera_info_t *
camera_get_info(void);

/**
 * Get the open camera's aspect ratio.
 *
 * @return One of the open camera's ratios, or NULL if none is open
 */
const aspect_ratio_t *
camera_get_ratio(void);

/**
 * Switch to the first camera facing the other way:
 * It opens in its largest aspect ratio and its preview goes on to the same function.
 *
 * @param error Return location for an error, or NULL
 * @return true on success
 */
bool
camera_flip(GError **error);

/**
 * Switch the open camera to another aspect ratio. The camera is opened again
 * and its preview goes on to the same function. The photo size goes back to
 * the ratio's largest.
 *
 * @param ratio One of the open camera's aspect ratios
 * @param error Return location for an error, or NULL
 * @return true on success
 */
bool
camera_set_ratio(const aspect_ratio_t *ratio,
                 GError **error);

/**
 * Get the size photos will be taken at.
 *
 * @return One of the open ratio's photo sizes, or NULL if no camera is open
 */
const camera_size_t *
camera_get_photo_size(void);

/**
 * Choose the size photos will be taken at. The camera is opened again and
 * its preview goes on to the same function.
 *
 * @param size One of the open ratio's photo sizes
 * @param error Return location for an error, or NULL
 * @return true on success
 */
bool
camera_set_photo_size(const camera_size_t *size,
                      GError **error);

/**
 * Take a photo at the chosen size while the preview keeps running. One
 * photo at a time: func is called exactly once, with the photo or an error,
 * before another can be taken.
 *
 * @param func Function to call with the photo
 * @param user_data Data to pass to func
 * @param error Return location for an error, or NULL
 * @return true if the photo is on its way
 */
bool
camera_take_photo(camera_photo_func_t func,
                  void *user_data,
                  GError **error);

/**
 * Get what the camera is set up for.
 *
 * @return The mode, kept across opening cameras
 */
camera_mode_t
camera_get_mode(void);

/**
 * Set the camera up for photos or for video. The open camera is opened again
 * and its preview goes on to the same function. Photos can only be taken in
 * photo mode.
 *
 * @param mode The mode
 * @param error Return location for an error, or NULL
 * @return true on success
 */
bool
camera_set_mode(camera_mode_t mode,
                GError **error);

/**
 * Get the size video will be recorded at.
 *
 * @return One of the open ratio's video sizes, or NULL if no camera is open
 *         in video mode
 */
const camera_video_size_t *
camera_get_video_size(void);

/**
 * Start recording video into a file, in video mode. The preview keeps
 * running. func is called exactly once, when the recording is over: after
 * camera_stop_recording(), or when the camera closes.
 *
 * @param path File to write, an MP4
 * @param func Function to call when the recording is over
 * @param user_data Data to pass to func
 * @param error Return location for an error, or NULL
 * @return true if recording started
 */
bool
camera_start_recording(const char *path,
                       camera_video_func_t func,
                       void *user_data,
                       GError **error);

/**
 * Stop recording. The file is finished in the background, then the
 * function given to camera_start_recording() is called.
 */
void
camera_stop_recording(void);

/**
 * Get whether a recording is going on.
 *
 * @return true from camera_start_recording() until its function is called
 */
bool
camera_is_recording(void);

/**
 * Read the camera parameters, open the first back camera in its largest
 * aspect ratio and start its preview. Call once at startup.
 *
 * @param func Function to call with every frame
 * @param user_data Data to pass to func
 * @param error Return location for an error, or NULL
 * @return true on success
 */
bool
camera_start(camera_frame_func_t func,
             void *user_data,
             GError **error);

/**
 * Stop the preview and close the open camera, if any. Call from the GTK
 * main thread. Frames still held stay valid until they are released.
 */
void
camera_close(void);

#endif /* CAMERA_H */
