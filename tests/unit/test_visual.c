/* Include the output implementation to exercise its private classifier with
 * synthetic graphs, including a rejecting cycle not necessarily produced by
 * Thompson construction. No compiler or simulator behavior is changed. */
#include "../../src/output.c"
#include <stdio.h>
#include <string.h>

int main(void)
{
    int64_t values[6] = {1, 0, 0, 0, 1, 0};
    StoredState stored[6] = {{0}};
    VisualState visual[FSM_MAX_TRANSITIONS + 1] = {{0}};
    Fsm fsm = {0};
    FsmTransition edges[] = {
        {0,0,'a'}, {0,1,'b'}, {1,0,'a'}, {1,2,'b'},
        {2,2,'a'}, {2,3,'b'}, {3,3,'a'}, {3,2,'b'},
        {4,4,'a'}, {4,4,'b'}, {5,5,'a'}, {5,5,'b'}
    };
    size_t i;
    for (i = 0; i < 6; i++) stored[i].values = &values[i];
    fsm.states.states = stored; fsm.states.count = 6;
    fsm.alphabet[0] = fsm.alphabet[1] = 1;
    memcpy(fsm.transitions, edges, sizeof(edges));
    fsm.transition_count = sizeof(edges) / sizeof(edges[0]);
    classify_states(&fsm, visual, 1);
    if (!visual[0].accepting || !visual[0].can_accept || visual[0].absorbing ||
        visual[1].accepting || !visual[1].can_accept || visual[1].absorbing ||
        visual[2].can_accept || visual[2].absorbing ||
        visual[3].can_accept || visual[3].absorbing ||
        !visual[4].accepting || !visual[4].absorbing || !visual[4].can_accept ||
        visual[5].accepting || !visual[5].absorbing || visual[5].can_accept) {
        fputs("FAIL: visual classification\n", stderr); return 1;
    }
    memset(visual, 0, sizeof(visual));
    memset(fsm.alphabet, 0, sizeof(fsm.alphabet));
    fsm.states.count = 1; fsm.transition_count = 0;
    classify_states(&fsm, visual, 1);
    if (visual[0].absorbing || !visual[0].accepting || !visual[0].can_accept) {
        fputs("FAIL: empty alphabet classification\n", stderr); return 1;
    }
    puts("PASS: pretty state classification");
    return 0;
}
