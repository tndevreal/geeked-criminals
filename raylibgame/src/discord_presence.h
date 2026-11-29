#ifndef DISCORD_PRESENCE_H
#define DISCORD_PRESENCE_H

#include <stdbool.h>
#include <time.h>

typedef struct DiscordPresence {
    int socketFd;
    char clientId[64];
    char details[128];
    char state[128];
    char sentDetails[128];
    char sentState[128];
    time_t startedAt;
    double retryAt;
    unsigned int nonce;
    bool configured;
} DiscordPresence;

void DiscordPresenceInit(DiscordPresence *presence);
void DiscordPresenceUpdate(DiscordPresence *presence,
                           const char *details, const char *state);
void DiscordPresenceClose(DiscordPresence *presence);

#endif
