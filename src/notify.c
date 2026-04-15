#include "notify.h"

#include <gio/gio.h>
#include <libintl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define _(s) gettext(s)

#define NOTIFY_BUS_NAME "org.freedesktop.Notifications"
#define NOTIFY_OBJECT_PATH "/org/freedesktop/Notifications"
#define NOTIFY_INTERFACE "org.freedesktop.Notifications"
#define NOTIFY_METHOD "Notify"
#define PENDING_PREVIEW_MAX 100
#define PENDING_TRUNC_SUFFIX " ...(more)"

int notify_message(const char *summary, const char *body, int expire_timeout) {
    GError *error = NULL;
    GDBusConnection *conn = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, &error);
    if (conn == NULL) {
        if (error != NULL) {
            fprintf(stderr, _("copysend: notify unavailable: %s\n"), error->message);
            g_error_free(error);
        }
        return FALSE;
    }

    const char *app_name = "copysend";
    const guint32 replaces_id = 0U;
    const char *app_icon = "";
    const char *actions = NULL;
    const char *hints = NULL;
    GVariant *parameters = g_variant_new("(susssasa{sv}i)", app_name, replaces_id, app_icon,
                                         summary, body, actions, hints, expire_timeout);

    g_dbus_connection_call_sync(conn, NOTIFY_BUS_NAME, NOTIFY_OBJECT_PATH, NOTIFY_INTERFACE,
                                NOTIFY_METHOD, parameters, NULL, G_DBUS_CALL_FLAGS_NONE, -1, NULL,
                                &error);
    g_object_unref(conn);

    if (error != NULL) {
        fprintf(stderr, _("copysend: notify failed: %s\n"), error->message);
        g_error_free(error);
        return FALSE;
    }
    return TRUE;
}

int notify_clipboard_recovering(void) {
    return notify_message(_("Recovering Clipboard"),
                          _("Clipboard ownership lost before paste; re-copying current item."),
                          1000);
}

char *notify_pending_body_text(const char *item) {
    size_t n = strlen(item);
    size_t prefix_len = strlen("Pending: ");
    size_t suffix_len = strlen(PENDING_TRUNC_SUFFIX);
    size_t take = n;
    char *out;

    if (take > PENDING_PREVIEW_MAX) {
        take = PENDING_PREVIEW_MAX;
        out = malloc(prefix_len + take + suffix_len + 1);
        if (out == NULL) {
            return NULL;
        }
        memcpy(out, "Pending: ", prefix_len);
        memcpy(out + prefix_len, item, take);
        memcpy(out + prefix_len + take, PENDING_TRUNC_SUFFIX, suffix_len);
        out[prefix_len + take + suffix_len] = '\0';
        return out;
    }

    out = malloc(prefix_len + take + 1);
    if (out == NULL) {
        return NULL;
    }
    memcpy(out, "Pending: ", prefix_len);
    memcpy(out + prefix_len, item, take);
    out[prefix_len + take] = '\0';
    return out;
}

int notify_pending_item(const char *item) {
    char *body = notify_pending_body_text(item);
    int ok;

    if (body == NULL) {
        return FALSE;
    }
    ok = notify_message("copysend", body, 1500);
    free(body);
    return ok;
}
