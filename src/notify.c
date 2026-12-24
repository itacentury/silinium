#include "notify.h"

#include <netinet/in.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>

#include "defines.h"
#include "offsets.h"
#include "t5.h"
#include "utils.h"

#define WEBMAN_PORT 80
/**
 * webMAN answers over loopback within milliseconds; keep this short, the menu thread
 * that calls notify_popup also handles pad input.
 */
#define WEBMAN_TIMEOUT_MS 250

static bool netResolved;

static bool url_safe(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
           c == '-' || c == '_' || c == '.' || c == '~';
}

/**
 * Percent-encodes text into out (size bytes), cut off where the next character no longer
 * fits.
 */
static void url_encode(const char* text, char* out, size_t size) {
    static const char hex[] = "0123456789ABCDEF";
    size_t length = 0;
    for (; *text; text++) {
        unsigned char c = *text;
        if (url_safe(c)) {
            if (length + 1 >= size) {
                break;
            }
            out[length++] = c;
            continue;
        }
        if (length + 3 >= size) {
            break;
        }
        out[length++] = '%';
        out[length++] = hex[c >> 4];
        out[length++] = hex[c & 0xF];
    }
    out[length] = 0;
}

/** Whether lv2 also bounds connect with SO_SNDTIMEO is unverified. */
static void set_timeouts(int s) {
    struct timeval timeout = {0, WEBMAN_TIMEOUT_MS * 1000};
    Net_setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
    Net_setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
}

/** Connects to webMAN on 127.0.0.1, -1 if it can't be reached. */
static int webman_connect() {
    int s = Net_socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) {
        return -1;
    }
    set_timeouts(s);

    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_len = sizeof(address);
    address.sin_family = AF_INET;
    address.sin_port = htons(WEBMAN_PORT);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    // Reaching the VSH's webMAN over loopback from the game process is unverified.
    if (Net_connect(s, (struct sockaddr*)&address, sizeof(address)) != 0) {
        Net_socketclose(s);
        return -1;
    }
    return s;
}

/** Sets *connected to whether webMAN was reached, see notify_webman_get. */
static bool webman_get(const char* path, NotifyWebmanReader reader, void* context,
                       bool* connected) {
    *connected = false;
    if (!netResolved) {
        return false;
    }
    char request[352];
    int length = snprintf(request, sizeof(request),
                          "GET %s HTTP/1.0\r\nHost: 127.0.0.1\r\n\r\n", path);
    if (length < 0 || length >= (int)sizeof(request)) {
        return false;
    }

    int s = webman_connect();
    if (s < 0) {
        return false;
    }
    *connected = true;

    bool sent = Net_send(s, request, length, 0) == length;
    if (sent) {
        char chunk[NOTIFY_WEBMAN_CHUNK];
        int received;
        while ((received = Net_recv(s, chunk, sizeof(chunk), 0)) > 0) {
            if (!reader(chunk, received, context)) {
                break;
            }
        }
    }
    Net_socketclose(s);
    return sent;
}

bool notify_webman_get(const char* path, NotifyWebmanReader reader, void* context) {
    bool connected;
    return webman_get(path, reader, context, &connected);
}

/**
 * Closing before webMAN answered could reset the connection before it read the
 * request, so the first bytes of the answer are waited for.
 */
static bool first_chunk_only(const char* data, int length, void* context) {
    (void)data;
    (void)length;
    (void)context;
    return false;
}

static bool notify_send(const char* text, NotifyIcon icon, NotifySound sound,
                        bool logFailure) {
    static bool warned;
    char encoded[256];
    url_encode(text, encoded, sizeof(encoded));
    // webMAN cuts the text at "&snd=" before it parses "&icon=", so the sound goes last.
    char soundParameter[8] = "";
    if (sound != NOTIFY_SOUND_NONE) {
        snprintf(soundParameter, sizeof(soundParameter), "&snd=%d", sound);
    }
    char path[300];
    int length = snprintf(path, sizeof(path), "/popup.ps3?%s&icon=%d%s", encoded, icon,
                          soundParameter);
    if (length < 0 || length >= (int)sizeof(path)) {
        return false;
    }

    bool connected;
    bool sent = webman_get(path, first_chunk_only, NULL, &connected);
    if (netResolved && !connected && logFailure && !warned) {
        warned = true;
        printf(T5WARNING
               "No webMAN on 127.0.0.1:%d, notifications only show in the menu.",
               WEBMAN_PORT);
    }
    return sent;
}

bool notify_popup(const char* text, NotifyIcon icon, NotifySound sound) {
    return notify_send(text, icon, sound, true);
}

bool notify_popup_quiet(const char* text, NotifyIcon icon, NotifySound sound) {
    return notify_send(text, icon, sound, false);
}

void notify_init() {
    Net_socket = (Net_socket_t)resolve_import_stub(t5o(Net_socket));
    Net_connect = (Net_connect_t)resolve_import_stub(t5o(Net_connect));
    Net_send = (Net_send_t)resolve_import_stub(t5o(Net_send));
    Net_recv = (Net_recv_t)resolve_import_stub(t5o(Net_recv));
    Net_setsockopt = (Net_setsockopt_t)resolve_import_stub(t5o(Net_setsockopt));
    Net_socketclose = (Net_socketclose_t)resolve_import_stub(t5o(Net_socketclose));
    netResolved = Net_socket && Net_connect && Net_send && Net_recv && Net_setsockopt &&
                  Net_socketclose;
    if (!netResolved) {
        printf(T5WARNING "sys_net imports not resolved, PS3 notifications are disabled.");
    }
}

bool notify_available() { return netResolved; }
