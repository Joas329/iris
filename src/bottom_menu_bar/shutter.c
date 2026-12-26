/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Furi Labs
 * Copyright (C) 2026 Joaquin Philco <joaquin@furilabs.com>
 */

#include "bottom_menu_bar/shutter.h"
#include "camera/camera.h"

#include <adwaita.h>

struct shutter {
    GtkWidget parent_instance;
    AdwAnimation *animation;
    double progress; /* 0 at rest, 1 pressed or recording */
    bool busy;
    bool recording;
};

enum {
    PROP_0,
    PROP_RECORDING,
    N_PROPS,
};

static GParamSpec *props[N_PROPS];

typedef struct {
    GtkWidgetClass parent_class;
} ShutterClass;

G_DEFINE_FINAL_TYPE(Shutter, shutter, GTK_TYPE_WIDGET)

static void
append_circle(GtkSnapshot *snapshot,
              float x,
              float y,
              float radius,
              const GdkRGBA *color)
{
    GskRoundedRect circle;

    gsk_rounded_rect_init_from_rect(&circle, &GRAPHENE_RECT_INIT(x - radius, y - radius, 2 * radius, 2 * radius), radius);
    gtk_snapshot_push_rounded_clip(snapshot, &circle);
    gtk_snapshot_append_color(snapshot, color, &circle.bounds);
    gtk_snapshot_pop(snapshot);
}

static void
append_rounded_square(GtkSnapshot *snapshot,
                      float x,
                      float y,
                      float half,
                      float corner,
                      const GdkRGBA *color)
{
    GskRoundedRect square;

    gsk_rounded_rect_init_from_rect(&square, &GRAPHENE_RECT_INIT(x - half, y - half, 2 * half, 2 * half), corner);
    gtk_snapshot_push_rounded_clip(snapshot, &square);
    gtk_snapshot_append_color(snapshot, color, &square.bounds);
    gtk_snapshot_pop(snapshot);
}

/* A red disc that turns into a rounded square while recording. */
static void
snapshot_video(Shutter *self,
               GtkSnapshot *snapshot,
               float width,
               float height,
               float radius)
{
    double t = self->progress;
    float half = radius * (0.80 + (0.45 - 0.80) * t);
    float corner = half * (1.0 + (0.30 - 1.0) * t);

    GdkRGBA black = { 0, 0, 0, 0.65 };
    GdkRGBA red = { 0.89, 0.11, 0.14, 1 };

    append_circle(snapshot, width / 2, height / 2, radius, &black);
    append_rounded_square(snapshot, width / 2, height / 2, half, corner, &red);
}

static void
shutter_snapshot(GtkWidget *widget,
                 GtkSnapshot *snapshot)
{
    Shutter *self = SHUTTER(widget);
    float width = gtk_widget_get_width(widget);
    float height = gtk_widget_get_height(widget);
    float radius = MIN(width, height) / 2;
    double t = self->progress;

    if (camera_get_mode() == CAMERA_MODE_VIDEO) {
        snapshot_video(self, snapshot, width, height, radius);
        return;
    }

    float inner = radius * (0.90 + (0.65 - 0.90) * t);
    float shade = 1.0 + (0.6 - 1.0) * t;

    GdkRGBA black = { 0, 0, 0, 0.65 };
    GdkRGBA white = { shade, shade, shade, 1 };

    append_circle(snapshot, width / 2, height / 2, radius, &black);
    append_circle(snapshot, width / 2, height / 2, inner, &white);
}

static void
shutter_measure(GtkWidget *widget,
                GtkOrientation orientation,
                int for_size,
                int *minimum,
                int *natural,
                int *minimum_baseline,
                int *natural_baseline)
{
    (void)widget, (void)orientation, (void)for_size;

    *minimum = *natural = 80;
    *minimum_baseline = *natural_baseline = -1;
}

static void
on_animate(double value,
           gpointer user_data)
{
    Shutter *self = user_data;

    self->progress = value;
    gtk_widget_queue_draw(GTK_WIDGET(self));
}


static void
animate_to(Shutter *self,
           double progress)
{
    if (!self->animation)
        return;

    adw_timed_animation_set_value_from(ADW_TIMED_ANIMATION(self->animation), self->progress);
    adw_timed_animation_set_value_to(ADW_TIMED_ANIMATION(self->animation), progress);
    adw_animation_play(self->animation);
}

static void
on_saved(GObject *object,
         GAsyncResult *result,
         gpointer user_data)
{
    (void)user_data;
    GFile *file = G_FILE(object);
    GError *error = NULL;

    if (!g_file_replace_contents_finish(file, result, NULL, &error)) {
        g_warning("cannot save the photo: %s", error->message);
        g_error_free(error);
        return;
    }

    g_autofree char *path = g_file_get_path(file);
    g_debug("photo saved to %s", path);
}

static void
save_photo(GBytes *jpeg)
{
    const char *pictures = g_get_user_special_dir(G_USER_DIRECTORY_PICTURES);
    g_autofree char *folder = g_build_filename(pictures ? pictures : g_get_home_dir(), "Iris", NULL);

    if (g_mkdir_with_parents(folder, 0755) != 0) {
        g_warning("cannot create %s", folder);
        return;
    }

    g_autoptr(GDateTime) now = g_date_time_new_now_local();
    g_autofree char *stamp = g_date_time_format(now, "%Y%m%d_%H%M%S");
    g_autofree char *name = g_strdup_printf("IMG_%s_%03d.jpg", stamp, g_date_time_get_microsecond(now) / 1000);
    g_autofree char *path = g_build_filename(folder, name, NULL);

    g_autoptr(GFile) file = g_file_new_for_path(path);
    g_file_replace_contents_bytes_async(file, jpeg, NULL, FALSE, G_FILE_CREATE_NONE, NULL, on_saved, NULL);
}

static void
on_photo(GBytes *jpeg,
         const GError *error,
         void *user_data)
{
    Shutter *self = user_data;

    self->busy = false;
    animate_to(self, 0);

    if (jpeg)
        save_photo(jpeg);
    else
        g_warning("%s", error->message);

    g_object_unref(self);
}

static void
set_recording(Shutter *self,
              bool recording)
{
    self->recording = recording;
    g_object_notify_by_pspec(G_OBJECT(self), props[PROP_RECORDING]);

    if (recording)
        animate_to(self, 1);
    else
        animate_to(self, 0);
}

static void
on_video(const char *path,
         const GError *error,
         void *user_data)
{
    Shutter *self = user_data;

    set_recording(self, false);

    if (path)
        g_debug("video saved to %s", path);
    else
        g_warning("%s", error->message);

    g_object_unref(self);
}

static char *
video_path(void)
{
    const char *videos = g_get_user_special_dir(G_USER_DIRECTORY_VIDEOS);
    g_autofree char *folder = g_build_filename(videos ? videos : g_get_home_dir(), "Iris", NULL);

    if (g_mkdir_with_parents(folder, 0755) != 0) {
        g_warning("cannot create %s", folder);
        return NULL;
    }

    g_autoptr(GDateTime) now = g_date_time_new_now_local();
    g_autofree char *stamp = g_date_time_format(now, "%Y%m%d_%H%M%S");
    g_autofree char *name = g_strdup_printf("VID_%s.mp4", stamp);
    return g_build_filename(folder, name, NULL);
}

/* The first press starts recording, the next one stops it; the file is
 * finished in the background and on_video() comes after. */
static void
toggle_recording(Shutter *self)
{
    GError *error = NULL;

    if (self->recording) {
        camera_stop_recording();
        return;
    }

    g_autofree char *path = video_path();
    if (!path)
        return;

    if (!camera_start_recording(path, on_video, g_object_ref(self), &error)) {
        g_warning("%s", error->message);
        g_error_free(error);
        g_object_unref(self);
        return;
    }

    set_recording(self, true);
}

static void
on_pressed(GtkGestureClick *gesture,
           int n_press,
           double x,
           double y,
           Shutter *self)
{
    (void)gesture, (void)n_press, (void)x, (void)y;
    GError *error = NULL;

    if (camera_get_mode() == CAMERA_MODE_VIDEO) {
        toggle_recording(self);
        return;
    }

    if (self->busy)
        return;

    animate_to(self, 1);

    if (!camera_take_photo(on_photo, g_object_ref(self), &error)) {
        g_warning("%s", error->message);
        g_error_free(error);
        g_object_unref(self);
        animate_to(self, 0);
        return;
    }

    self->busy = true;
}

static void
shutter_get_property(GObject *object,
                     guint id,
                     GValue *value,
                     GParamSpec *pspec)
{
    Shutter *self = SHUTTER(object);

    switch (id) {
    case PROP_RECORDING:
        g_value_set_boolean(value, self->recording);
        break;
    default:
        G_OBJECT_WARN_INVALID_PROPERTY_ID(object, id, pspec);
    }
}

static void
shutter_dispose(GObject *object)
{
    Shutter *self = SHUTTER(object);

    g_clear_object(&self->animation);
    G_OBJECT_CLASS(shutter_parent_class)->dispose(object);
}

static void
shutter_class_init(ShutterClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    GtkWidgetClass *widget_class = GTK_WIDGET_CLASS(klass);

    object_class->get_property = shutter_get_property;
    object_class->dispose = shutter_dispose;
    widget_class->snapshot = shutter_snapshot;
    widget_class->measure = shutter_measure;

    props[PROP_RECORDING] = g_param_spec_boolean("recording", NULL, NULL, false, G_PARAM_READABLE | G_PARAM_STATIC_STRINGS);
    g_object_class_install_properties(object_class, N_PROPS, props);

    gtk_widget_class_set_accessible_role(widget_class, GTK_ACCESSIBLE_ROLE_BUTTON);
}

static void
shutter_init(Shutter *self)
{
    GtkGesture *press = gtk_gesture_click_new();
    g_signal_connect(press, "pressed", G_CALLBACK(on_pressed), self);
    gtk_widget_add_controller(GTK_WIDGET(self), GTK_EVENT_CONTROLLER(press));

    AdwAnimationTarget *target = adw_callback_animation_target_new(on_animate, self, NULL);
    self->animation = adw_timed_animation_new(GTK_WIDGET(self), 0, 1, 150, target);
    adw_timed_animation_set_easing(ADW_TIMED_ANIMATION(self->animation), ADW_EASE_OUT_CUBIC);

    gtk_accessible_update_property(GTK_ACCESSIBLE(self), GTK_ACCESSIBLE_PROPERTY_LABEL, "Take a photo", -1);
}
