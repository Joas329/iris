/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */
 
#include "camera/camera_parameters.h"

#include <camera2/camera2.h>

#include <gio/gio.h>
#include <stdlib.h>

static const camera_size_t common_ratios[] = {
    { 1, 1 }, { 5, 4 }, { 4, 3 }, { 3, 2 }, { 16, 9 }, { 2, 1 }, { 20, 9 }, { 21, 9 },
};

/* slowest a video size can stream and still count as video: 24 fps. */
#define MAX_VIDEO_FRAME_DURATION (1000000000LL / 24) /* ns */

static GArray *cameras; /* camera_info_t */

static int32_t
gcd(int32_t a,
    int32_t b)
{
    while (b) {
        int32_t t = a % b;
        a = b;
        b = t;
    }
    return a;
}

static bool
same_ratio(int32_t width,
           int32_t height,
           int32_t ratio_w,
           int32_t ratio_h)
{
    int64_t a = (int64_t)width * ratio_h;
    int64_t b = (int64_t)height * ratio_w;

    return llabs(a - b) * 100 <= b;
}

static camera_size_t
ratio_of(int32_t width,
         int32_t height)
{
    for (size_t i = 0; i < G_N_ELEMENTS(common_ratios); i++)
        if (same_ratio(width, height, common_ratios[i].width, common_ratios[i].height))
            return common_ratios[i];

    int32_t d = gcd(width, height);
    return (camera_size_t){ width / d, height / d };
}

static aspect_ratio_t *
find_ratio(GArray *ratios,
           camera_size_t ratio)
{
    for (guint i = 0; i < ratios->len; i++) {
        aspect_ratio_t *r = &g_array_index(ratios, aspect_ratio_t, i);
        if (r->width == ratio.width && r->height == ratio.height)
            return r;
    }

    aspect_ratio_t r = { .width = ratio.width, .height = ratio.height };
    g_array_append_val(ratios, r);
    return &g_array_index(ratios, aspect_ratio_t, ratios->len - 1);
}

static void
add_size(camera_size_t **sizes,
         size_t *count,
         int32_t width,
         int32_t height)
{
    for (size_t i = 0; i < *count; i++)
        if ((*sizes)[i].width == width && (*sizes)[i].height == height)
            return;

    *sizes = g_renew(camera_size_t, *sizes, *count + 1);
    (*sizes)[*count] = (camera_size_t){ width, height };
    (*count)++;
}

static int
compare_sizes(const void *a,
              const void *b)
{
    const camera_size_t *x = a, *y = b;
    int64_t px = (int64_t)x->width * x->height;
    int64_t py = (int64_t)y->width * y->height;

    return px < py ? 1 : px > py ? -1 : 0;
}

static gint
compare_ratios(gconstpointer a,
               gconstpointer b)
{
    const aspect_ratio_t *x = a, *y = b;

    return compare_sizes(x->photo_sizes, y->photo_sizes);
}

static bool
fast_enough(const camera2_metadata_t *characteristics,
            int32_t width,
            int32_t height)
{
    camera2_metadata_entry_t e;

    if (camera2_metadata_get_entry(characteristics, CAMERA2_SCALER_AVAILABLE_MIN_FRAME_DURATIONS, &e) != CAMERA2_OK)
        return false;

    for (uint32_t i = 0; i + 3 < e.count; i += 4) {
        const int64_t *d = &e.data.i64[i];
        if (d[0] == CAMERA2_IMAGE_FORMAT_PRIVATE && d[1] == width && d[2] == height)
            return d[3] <= MAX_VIDEO_FRAME_DURATION;
    }
    return false;
}

static void
read_sizes(camera_info_t *info,
           const camera2_metadata_t *characteristics)
{
    camera2_metadata_entry_t e;
    GArray *ratios = g_array_new(FALSE, FALSE, sizeof(aspect_ratio_t));

    if (camera2_metadata_get_entry(characteristics, CAMERA2_SCALER_AVAILABLE_STREAM_CONFIGURATIONS, &e) == CAMERA2_OK) {
        for (uint32_t i = 0; i + 3 < e.count; i += 4) {
            const int32_t *c = &e.data.i32[i];
            if (c[0] != CAMERA2_IMAGE_FORMAT_JPEG || c[3] != CAMERA2_SCALER_AVAILABLE_STREAM_CONFIGURATIONS_OUTPUT)
                continue;
            aspect_ratio_t *r = find_ratio(ratios, ratio_of(c[1], c[2]));
            add_size(&r->photo_sizes, &r->photo_count, c[1], c[2]);
        }

        for (uint32_t i = 0; i + 3 < e.count; i += 4) {
            const int32_t *c = &e.data.i32[i];
            if (c[3] != CAMERA2_SCALER_AVAILABLE_STREAM_CONFIGURATIONS_OUTPUT)
                continue;

            bool preview = c[0] == CAMERA2_IMAGE_FORMAT_YUV_420_888;
            bool video = c[0] == CAMERA2_IMAGE_FORMAT_PRIVATE && fast_enough(characteristics, c[1], c[2]);
            if (!preview && !video)
                continue;

            camera_size_t ratio = ratio_of(c[1], c[2]);
            for (guint j = 0; j < ratios->len; j++) {
                aspect_ratio_t *r = &g_array_index(ratios, aspect_ratio_t, j);
                if (r->width != ratio.width || r->height != ratio.height)
                    continue;
                if (preview)
                    add_size(&r->preview_sizes, &r->preview_count, c[1], c[2]);
                else
                    add_size(&r->video_sizes, &r->video_count, c[1], c[2]);
            }
        }
    }

    for (guint i = 0; i < ratios->len; i++) {
        aspect_ratio_t *r = &g_array_index(ratios, aspect_ratio_t, i);
        qsort(r->photo_sizes, r->photo_count, sizeof(camera_size_t), compare_sizes);
        qsort(r->preview_sizes, r->preview_count, sizeof(camera_size_t), compare_sizes);
        qsort(r->video_sizes, r->video_count, sizeof(camera_size_t), compare_sizes);
    }
    g_array_sort(ratios, compare_ratios);

    info->ratio_count = ratios->len;
    info->ratios = (aspect_ratio_t *)g_array_free(ratios, FALSE);
}

static void
read_fps_ranges(camera_info_t *info,
                const camera2_metadata_t *characteristics)
{
    camera2_metadata_entry_t e;

    if (camera2_metadata_get_entry(characteristics, CAMERA2_CONTROL_AE_AVAILABLE_TARGET_FPS_RANGES, &e) != CAMERA2_OK)
        return;

    info->fps_count = e.count / 2;
    info->fps_ranges = g_new(camera_fps_range_t, info->fps_count);
    for (size_t i = 0; i < info->fps_count; i++)
        info->fps_ranges[i] = (camera_fps_range_t){ e.data.i32[2 * i], e.data.i32[2 * i + 1] };
}

static void
log_camera(const camera_info_t *info)
{
    g_debug("camera %s: %s, orientation %d", info->id, info->front ? "front" : "back", info->orientation);

    for (size_t i = 0; i < info->ratio_count; i++) {
        const aspect_ratio_t *r = &info->ratios[i];
        g_debug("  %d:%d  photo up to %dx%d (%zu sizes), preview %zu sizes, video %zu sizes", r->width, r->height,
                r->photo_sizes[0].width, r->photo_sizes[0].height, r->photo_count, r->preview_count, r->video_count);
        for (size_t j = 0; j < r->video_count; j++)
            g_debug("    video %dx%d", r->video_sizes[j].width, r->video_sizes[j].height);
    }

    for (size_t i = 0; i < info->fps_count; i++)
        g_debug("  frame rate %d-%d", info->fps_ranges[i].min, info->fps_ranges[i].max);
}

static void
clear_camera(gpointer data)
{
    camera_info_t *info = data;

    for (size_t i = 0; i < info->ratio_count; i++) {
        g_free(info->ratios[i].photo_sizes);
        g_free(info->ratios[i].preview_sizes);
        g_free(info->ratios[i].video_sizes);
    }
    g_free(info->ratios);
    g_free(info->fps_ranges);
    g_free(info->id);
}

bool
camera_parameters_load(GError **error)
{
    camera2_id_list_t *ids = NULL;
    camera2_status_t status;

    camera_parameters_free();

    camera2_manager_t *manager = camera2_manager_new();
    if (!manager) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED, "cannot connect to the camera service");
        return false;
    }

    status = camera2_manager_get_camera_ids(manager, &ids);
    if (status != CAMERA2_OK) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED, "cannot list the cameras: %s",
                    camera2_status_to_string(status));
        camera2_manager_destroy(manager);
        return false;
    }

    cameras = g_array_new(FALSE, TRUE, sizeof(camera_info_t));
    g_array_set_clear_func(cameras, clear_camera);

    for (int i = 0; i < ids->count; i++) {
        camera2_metadata_t *characteristics = NULL;
        camera2_metadata_entry_t e;

        if (camera2_manager_get_characteristics(manager, ids->ids[i], &characteristics) != CAMERA2_OK) {
            g_warning("cannot read camera %s, skipping it", ids->ids[i]);
            continue;
        }

        camera_info_t info = { .id = g_strdup(ids->ids[i]) };
        if (camera2_metadata_get_entry(characteristics, CAMERA2_LENS_FACING, &e) == CAMERA2_OK)
            info.front = e.data.u8[0] == CAMERA2_LENS_FACING_FRONT;
        if (camera2_metadata_get_entry(characteristics, CAMERA2_SENSOR_ORIENTATION, &e) == CAMERA2_OK)
            info.orientation = e.data.i32[0];
        read_sizes(&info, characteristics);
        read_fps_ranges(&info, characteristics);
        camera2_metadata_destroy(characteristics);

        /* A camera that cannot take photos is of no use here. */
        if (!info.ratio_count) {
            clear_camera(&info);
            continue;
        }

        log_camera(&info);
        g_array_append_val(cameras, info);
    }

    camera2_id_list_destroy(ids);
    camera2_manager_destroy(manager);
    return true;
}

void
camera_parameters_free(void)
{
    if (cameras)
        g_array_free(cameras, TRUE);
    cameras = NULL;
}

size_t
camera_parameters_count(void)
{
    return cameras ? cameras->len : 0;
}

const camera_info_t *
camera_parameters_get(size_t index)
{
    if (!cameras || index >= cameras->len)
        return NULL;

    return &g_array_index(cameras, camera_info_t, index);
}
