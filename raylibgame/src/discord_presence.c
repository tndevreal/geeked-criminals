#include "discord_presence.h"

#include "raylib.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/un.h>
#include <unistd.h>

static bool SendAll(int socketFd, const void *data, size_t length)
{
    const unsigned char *bytes = data;
    while (length > 0) {
        const ssize_t sent = send(socketFd, bytes, length, MSG_NOSIGNAL);
        if (sent <= 0) {
            if (sent < 0 && errno == EINTR) continue;
            return false;
        }
        bytes += (size_t)sent;
        length -= (size_t)sent;
    }
    return true;
}

static bool ReceiveAll(int socketFd, void *data, size_t length)
{
    unsigned char *bytes = data;
    while (length > 0) {
        const ssize_t received = recv(socketFd, bytes, length, 0);
        if (received <= 0) {
            if (received < 0 && errno == EINTR) continue;
            return false;
        }
        bytes += (size_t)received;
        length -= (size_t)received;
    }
    return true;
}

static bool SendFrame(int socketFd, uint32_t opcode, const char *payload)
{
    const uint32_t length = (uint32_t)strlen(payload);
    const unsigned char header[8] = {
        (unsigned char)(opcode & 0xffu),
        (unsigned char)((opcode >> 8) & 0xffu),
        (unsigned char)((opcode >> 16) & 0xffu),
        (unsigned char)((opcode >> 24) & 0xffu),
        (unsigned char)(length & 0xffu),
        (unsigned char)((length >> 8) & 0xffu),
        (unsigned char)((length >> 16) & 0xffu),
        (unsigned char)((length >> 24) & 0xffu)
    };
    return SendAll(socketFd, header, sizeof(header)) &&
           SendAll(socketFd, payload, length);
}

static int ConnectIpc(const char *clientId)
{
    const char *runtimeDirectory = getenv("XDG_RUNTIME_DIR");
    const uid_t userId = getuid();
    for (int index = 0; index < 10; index++) {
        char path[sizeof(((struct sockaddr_un *)0)->sun_path)];
        if (runtimeDirectory != NULL && runtimeDirectory[0] != '\0') {
            snprintf(path, sizeof(path), "%s/discord-ipc-%d",
                     runtimeDirectory, index);
        } else {
            snprintf(path, sizeof(path), "/run/user/%u/discord-ipc-%d",
                     (unsigned int)userId, index);
        }

        const int socketFd = socket(AF_UNIX, SOCK_STREAM, 0);
        if (socketFd < 0) continue;
        struct timeval timeout = { 0, 250000 };
        setsockopt(socketFd, SOL_SOCKET, SO_RCVTIMEO, &timeout,
                   sizeof(timeout));
        setsockopt(socketFd, SOL_SOCKET, SO_SNDTIMEO, &timeout,
                   sizeof(timeout));
        struct sockaddr_un address = { 0 };
        address.sun_family = AF_UNIX;
        snprintf(address.sun_path, sizeof(address.sun_path), "%s", path);
        if (connect(socketFd, (struct sockaddr *)&address,
                    sizeof(address)) != 0) {
            close(socketFd);
            continue;
        }

        char hello[128];
        snprintf(hello, sizeof(hello),
                 "{\"v\":1,\"client_id\":\"%s\"}", clientId);
        if (!SendFrame(socketFd, 0, hello)) {
            close(socketFd);
            continue;
        }

        unsigned char header[8];
        if (!ReceiveAll(socketFd, header, sizeof(header))) {
            close(socketFd);
            continue;
        }
        const uint32_t length = (uint32_t)header[4] |
                                ((uint32_t)header[5] << 8) |
                                ((uint32_t)header[6] << 16) |
                                ((uint32_t)header[7] << 24);
        if (length == 0 || length >= 4096) {
            close(socketFd);
            continue;
        }
        char response[4096];
        if (!ReceiveAll(socketFd, response, length)) {
            close(socketFd);
            continue;
        }
        response[length] = '\0';
        if (strstr(response, "\"READY\"") == NULL) {
            close(socketFd);
            continue;
        }
        return socketFd;
    }
    return -1;
}

static bool SendActivity(DiscordPresence *presence)
{
    if (presence->socketFd < 0) return false;
    char payload[512];
    snprintf(payload, sizeof(payload),
             "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":%u,"
             "\"activity\":{\"details\":\"%s\",\"state\":\"%s\","
             "\"timestamps\":{\"start\":%lld}}},\"nonce\":\"%u\"}",
             (unsigned int)getpid(), presence->details, presence->state,
             (long long)presence->startedAt, presence->nonce++);
    if (!SendFrame(presence->socketFd, 1, payload)) {
        close(presence->socketFd);
        presence->socketFd = -1;
        presence->retryAt = GetTime() + 10.0;
        TraceLog(LOG_WARNING, "Discord Rich Presence connection lost.");
        return false;
    }
    snprintf(presence->sentDetails, sizeof(presence->sentDetails), "%s",
             presence->details);
    snprintf(presence->sentState, sizeof(presence->sentState), "%s",
             presence->state);
    return true;
}

void DiscordPresenceInit(DiscordPresence *presence)
{
    if (presence == NULL) return;
    memset(presence, 0, sizeof(*presence));
    presence->socketFd = -1;
    presence->startedAt = time(NULL);
    const char *clientId = getenv("GEEKED_CRIMINALS_DISCORD_CLIENT_ID");
    if (clientId == NULL || clientId[0] == '\0') {
        TraceLog(LOG_INFO,
                 "Discord Rich Presence is off; set GEEKED_CRIMINALS_DISCORD_CLIENT_ID to enable it.");
        return;
    }
    const size_t length = strlen(clientId);
    if (length >= sizeof(presence->clientId)) {
        TraceLog(LOG_WARNING, "Discord application ID is too long.");
        return;
    }
    for (size_t index = 0; index < length; index++) {
        if (clientId[index] < '0' || clientId[index] > '9') {
            TraceLog(LOG_WARNING, "Discord application ID must contain digits only.");
            return;
        }
    }
    memcpy(presence->clientId, clientId, length + 1);
    presence->configured = true;
}

void DiscordPresenceUpdate(DiscordPresence *presence,
                           const char *details, const char *state)
{
    if (presence == NULL || !presence->configured) return;
    const bool changed = strcmp(presence->details, details) != 0 ||
                         strcmp(presence->state, state) != 0;
    snprintf(presence->details, sizeof(presence->details), "%s", details);
    snprintf(presence->state, sizeof(presence->state), "%s", state);
    if (presence->socketFd < 0) {
        if (GetTime() < presence->retryAt) return;
        presence->socketFd = ConnectIpc(presence->clientId);
        if (presence->socketFd < 0) {
            presence->retryAt = GetTime() + 10.0;
            return;
        }
        presence->sentDetails[0] = '\0';
        presence->sentState[0] = '\0';
    }
    if (!changed && strcmp(presence->sentDetails, presence->details) == 0 &&
        strcmp(presence->sentState, presence->state) == 0) return;
    SendActivity(presence);
}

void DiscordPresenceClose(DiscordPresence *presence)
{
    if (presence == NULL || presence->socketFd < 0) return;
    char payload[64];
    snprintf(payload, sizeof(payload), "{\"cmd\":\"CLEAR_ACTIVITY\","
             "\"args\":{},\"nonce\":\"%u\"}", presence->nonce++);
    SendFrame(presence->socketFd, 1, payload);
    close(presence->socketFd);
    presence->socketFd = -1;
}
