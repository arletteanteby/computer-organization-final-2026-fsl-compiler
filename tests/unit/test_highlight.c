#include "highlight.h"
#include <stdint.h>
#include <stdio.h>

int main(void)
{
    ExecutionStats s; RunEvent e = {0};
    execution_stats_init(&s);
    e.kind = RUN_START; e.has_run = 1;
    if (!execution_stats_observe(&s, &e) || !s.has_run || !s.visited[0]) return 1;
    e.kind = RUN_STEP; e.from = 0; e.to = 2; e.transition = 3;
    if (!execution_stats_observe(&s, &e) || !execution_stats_observe(&s, &e) ||
        s.steps != 2 || s.transitions[3] != 2 || !s.visited[2]) return 1;
    e.kind = RUN_END; e.to = 2;
    if (!execution_stats_observe(&s, &e) || s.final_state != 2) return 1;
    e.kind = RUN_STEP; s.transitions[3] = SIZE_MAX;
    if (execution_stats_observe(&s, &e)) return 1;
    execution_stats_init(&s); e.kind = RUN_START; e.has_run = 0;
    if (!execution_stats_observe(&s, &e) || s.visited[0] || s.has_run) return 1;
    puts("PASS: execution statistics collector"); return 0;
}
