#include "highlight.h"
#include <stdint.h>
#include <string.h>

void execution_stats_init(ExecutionStats *stats)
{
    memset(stats, 0, sizeof(*stats));
}

int execution_stats_observe(void *context, const RunEvent *event)
{
    ExecutionStats *stats = context;
    if (event->kind == RUN_START) {
        stats->has_run = event->has_run;
        if (event->has_run) stats->visited[0] = 1;
    } else if (event->kind == RUN_STEP) {
        if (event->from > FSM_MAX_TRANSITIONS || event->to > FSM_MAX_TRANSITIONS ||
            event->transition >= FSM_MAX_TRANSITIONS || stats->steps == SIZE_MAX ||
            stats->transitions[event->transition] == SIZE_MAX) return 0;
        stats->visited[event->from] = stats->visited[event->to] = 1;
        stats->transitions[event->transition]++;
        stats->steps++;
    } else if (event->kind == RUN_END && stats->has_run) {
        stats->final_state = event->to;
    }
    return 1;
}
