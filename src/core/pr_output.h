// Plays a pr_engine through the current iOS audio route (headphone jack, speaker).
#ifndef PR_OUTPUT_H
#define PR_OUTPUT_H
#include "pr_engine.h"
#ifdef __cplusplus
extern "C" {
#endif
// Starts (or re-starts at a new rate) RemoteIO output. Returns 0 or an OSStatus.
int  pr_output_start(pr_engine *engine, double sample_rate);
void pr_output_stop(void);
bool pr_output_running(void);
float pr_output_volume(void);   // the phone's own volume, 0..1
// Route such as "Headphones" or "Speaker", hardware rate, and total output latency.
void pr_output_route(char *name, int name_len, double *hw_rate, double *latency_ms);
enum { PR_OUTPUT_LOST, PR_OUTPUT_BACK, PR_OUTPUT_UNPLUGGED };
void pr_output_watch(void (*event)(int));   // called on the main thread, which must run its run loop
#ifdef __cplusplus
}
#endif
#endif
