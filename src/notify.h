#ifndef COPYSEND_NOTIFY_H
#define COPYSEND_NOTIFY_H

int notify_message(const char *summary, const char *body, int expire_timeout);
int notify_clipboard_recovering(void);
int notify_pending_item(const char *item);
char *notify_pending_body_text(const char *item);

#endif
