// AirPlay 1 (RAOP) receiver, built on AirFloat's libairfloat.
#ifndef PR_AIRPLAY_H
#define PR_AIRPLAY_H
#include <stdbool.h>
typedef struct {
    bool advertised, playing;
    char title[128], artist[128], album[128];
    float volume;                    // as sent by the source
} pr_airplay_info;
bool pr_airplay_start(const char *name);
void pr_airplay_stop(void);
void pr_airplay_get_info(pr_airplay_info *out);
#endif
