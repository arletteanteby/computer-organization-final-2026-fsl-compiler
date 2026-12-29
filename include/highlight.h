#ifndef FSL_HIGHLIGHT_H
#define FSL_HIGHLIGHT_H

#include "run.h"

/* Fixed bounds follow the simulator's transition limit. The caller owns this
 * value; no history or dynamic allocation is retained. */
typedef struct {
    unsigned char visited[FSM_MAX_TRANSITIONS + 1];
    size_t transitions[FSM_MAX_TRANSITIONS];
    size_t steps, final_state;
    int has_run;
} ExecutionStats;

void execution_stats_init(ExecutionStats *stats);
int execution_stats_observe(void *context, const RunEvent *event);

#endif
