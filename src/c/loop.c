/*
 * The application loop, driven from Lugha (PRP-002). On Lugha v18 a GTK
 * handler can't touch widgets or shared state (its captures must be
 * Sendable), so `gtk.app.run` keeps GTK's main thread in Lugha: a pinned
 * task that runs one blocking iteration of GLib's main context, then hands
 * the messages handlers posted to the code that owns the widgets. These are
 * the pieces of `g_application_run` it needs, done one at a time: register,
 * activate or open, iterate, wake, shut down.
 */
#include <gtk/gtk.h>

/* Registers `app` and starts it: the files in `files` (`n` of them) opened
 * when there are some and it handles opening, else activated. Both emit
 * their signal during this call. 0: it runs here; 1: another instance is
 * the primary one, which got the activation or files (sent and flushed);
 * -1: registering failed (the error is printed, as g_application_run does). */
int lgtk_loop_start(GtkApplication *app, char **files, int n)
{
    GApplication *g = G_APPLICATION(app);
    GError *error = NULL;
    if (!g_application_register(g, NULL, &error)) {
        g_printerr("Failed to register: %s\n", error->message);
        g_error_free(error);
        return -1;
    }
    if (n > 0 && (g_application_get_flags(g) & G_APPLICATION_HANDLES_OPEN)) {
        GFile **opened = g_new(GFile *, n);
        for (int i = 0; i < n; i++)
            opened[i] = g_file_new_for_commandline_arg(files[i]);
        g_application_open(g, opened, n, "");
        for (int i = 0; i < n; i++)
            g_object_unref(opened[i]);
        g_free(opened);
    } else {
        g_application_activate(g);
    }
    if (g_application_get_is_remote(g)) {
        GDBusConnection *bus = g_application_get_dbus_connection(g);
        if (bus != NULL)
            g_dbus_connection_flush_sync(bus, NULL, NULL);
        return 1;
    }
    return 0;
}

/* One iteration of the default main context, waiting until something is
 * ready (an event, a timer, a wake). 1 if it dispatched anything. */
int lgtk_loop_iterate(void)
{
    return g_main_context_iteration(NULL, TRUE);
}

/* Wakes an iteration waiting in lgtk_loop_iterate. GLib allows it from any
 * thread, so a task on another worker calls it after posting a message. */
void lgtk_loop_wake(void)
{
    g_main_context_wakeup(NULL);
}

/* How many windows `app` has: GtkApplication holds itself while it has one. */
int lgtk_application_window_count(GtkApplication *app)
{
    return (int)g_list_length(gtk_application_get_windows(app));
}

/* Shuts a primary instance down as g_application_run does after its loop:
 * `shutdown` (GtkApplication's handler closes its windows), then the bus
 * flushed. */
void lgtk_loop_finish(GtkApplication *app)
{
    GApplication *g = G_APPLICATION(app);
    g_signal_emit_by_name(g, "shutdown");
    GDBusConnection *bus = g_application_get_dbus_connection(g);
    if (bus != NULL)
        g_dbus_connection_flush_sync(bus, NULL, NULL);
}
