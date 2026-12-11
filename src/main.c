#include "camera/camera_parameters.h"

#include <adwaita.h>

static void
activate(GtkApplication *app,
         gpointer user_data)
{
    (void)user_data;

    GtkWidget *window = adw_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(window), "Iris");
    gtk_window_set_default_size(GTK_WINDOW(window), 360, 720);

    GtkWidget *toolbar = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(toolbar), adw_header_bar_new());
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(toolbar), gtk_label_new("No camera yet"));

    adw_application_window_set_content(ADW_APPLICATION_WINDOW(window), toolbar);
    gtk_window_present(GTK_WINDOW(window));

    GError *error = NULL;
    if (!camera_parameters_load(&error)) {
        g_warning("%s", error->message);
        g_error_free(error);
    }
}

static void
on_shutdown(GApplication *app,
            gpointer user_data)
{
    (void)app, (void)user_data;

    camera_parameters_free();
}

int
main(int argc,
     char **argv)
{
    AdwApplication *app = adw_application_new("io.furios.Iris", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);
    g_signal_connect(app, "shutdown", G_CALLBACK(on_shutdown), NULL);

    int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return status;
}
