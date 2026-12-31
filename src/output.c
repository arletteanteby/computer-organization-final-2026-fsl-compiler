#include "output.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef FSL_OUTPUT_TESTING
int fsl_test_rename(const char *old_path, const char *new_path);
int fsl_test_temporary_failure(const char *role, int allocation);
#define rename fsl_test_rename
#endif

typedef struct {
    char *destination, *staged, *backup;
    int staged_exists, backup_exists, reserved, installed;
} OutputFile;

typedef enum { PATH_OK, PATH_TOO_LONG, PATH_NO_MEMORY, PATH_CREATE_FAILED } PathStatus;

static char *make_path(const char *source, Token name, const char *text, const char *suffix,
                       PathStatus *status)
{
    const char *slash = strrchr(source, '/');
    size_t dir = slash ? (size_t)(slash - source + 1) : 0;
    size_t suffix_len = strlen(suffix), total;
    char *path;
    if (dir == SIZE_MAX || name.length > SIZE_MAX - dir - 1 ||
        suffix_len > SIZE_MAX - dir - name.length - 1) { *status = PATH_TOO_LONG; return NULL; }
    total = dir + name.length + suffix_len + 1;
    path = malloc(total);
    if (!path) { *status = PATH_NO_MEMORY; return NULL; }
    *status = PATH_OK;
    memcpy(path, source, dir);
    memcpy(path + dir, text + name.offset, name.length);
    memcpy(path + dir + name.length, suffix, suffix_len + 1);
    return path;
}

/* Exclusive creation avoids overwriting pre-existing temporary files. */
static FILE *temporary(const char *destination, const char *role, char **path, PathStatus *status)
{
    size_t len = strlen(destination), role_len = strlen(role), attempt;
    FILE *file;
    *path = NULL;
    if (role_len > SIZE_MAX - 32 || len > SIZE_MAX - role_len - 32) {
        *status = PATH_TOO_LONG; return NULL;
    }
#ifdef FSL_OUTPUT_TESTING
    if (fsl_test_temporary_failure(role, 1)) { *status = PATH_NO_MEMORY; return NULL; }
#endif
    *path = malloc(len + role_len + 32);
    if (!*path) { *status = PATH_NO_MEMORY; return NULL; }
#ifdef FSL_OUTPUT_TESTING
    if (fsl_test_temporary_failure(role, 0)) {
        free(*path); *path = NULL; *status = PATH_CREATE_FAILED; return NULL;
    }
#endif
    for (attempt = 0; attempt < 10000; attempt++) {
        snprintf(*path, len + role_len + 32, "%s.%s.%zu", destination, role, attempt);
        file = fopen(*path, "wbx");
        if (file) { *status = PATH_OK; return file; }
    }
    free(*path); *path = NULL; *status = PATH_CREATE_FAILED;
    return NULL;
}

int output_write_value(FILE *file, const SemanticProgram *program, size_t index, int64_t value)
{
    const Register *reg = &program->registers[index];
    if (reg->type == VALUE_BOOLEAN) return fputs(value ? "true" : "false", file) != EOF;
    if (reg->type == VALUE_ENUM) {
        Token member;
        if (value < 0 || (uint64_t)value >= reg->enum_count) return 0;
        member = reg->enum_members[(size_t)value];
        return fwrite(program->source + member.offset, 1, member.length, file) == member.length;
    }
    return fprintf(file, "%" PRId64, value) >= 0;
}

static int values(FILE *file, const SemanticProgram *program, const int64_t *v, const char *separator)
{
    size_t i;
    for (i = 0; i < program->count; i++) {
        Token name = program->registers[i].name;
        if (fputs(separator, file) == EOF ||
            fwrite(program->source + name.offset, 1, name.length, file) != name.length ||
            fputc('=', file) == EOF) return 0;
        if (!output_write_value(file, program, i, v[i])) return 0;
    }
    return 1;
}

/* The number of groups cannot exceed the generated transition count. */
typedef struct {
    size_t from, to;
    size_t letters[26];
    int executed;
} TransitionGroup;

typedef struct {
    unsigned char absorbing, accepting, can_accept;
} VisualState;

#define COLOR_ORDINARY "#EFF6FF"
#define COLOR_INITIAL "#DCFCE7"
#define COLOR_ACCEPTING "#F3E8FF"
#define COLOR_DEAD "#FEE2E2"

/* HTML-label text is length-aware. Wrap long descriptions to avoid allowing
 * a single annotation to make the legend arbitrarily wide. */
static int html_text(FILE *file, const char *text, size_t length)
{
    size_t i, column = 0;
    for (i = 0; i < length; i++) {
        unsigned char c = (unsigned char)text[i];
        const char *escaped = NULL;
        if (column >= 42 && (c & 0xc0) != 0x80) {
            if (fputs("<BR ALIGN=\"LEFT\"/>", file) == EOF) return 0;
            column = 0;
        }
        switch (c) {
        case '&': escaped = "&amp;"; break;
        case '<': escaped = "&lt;"; break;
        case '>': escaped = "&gt;"; break;
        case '"': escaped = "&quot;"; break;
        case '\'': escaped = "&#39;"; break;
        /* Graphviz decodes entities before substituting its own escapes. */
        case '\\': escaped = "&#92;&#92;"; break;
        default: break;
        }
        if (escaped) { if (fputs(escaped, file) == EOF) return 0; }
        else if (fputc(c < 32 || c == 127 ? ' ' : c, file) == EOF) return 0;
        column++;
    }
    return 1;
}

/* Graph-level HTML labels are separate from FSM nodes and transitions. */
static int write_legend(FILE *file, const SemanticProgram *program,
                        const Fsm *fsm, const VisualState *states, int regex_only,
                        const ExecutionStats *highlight)
{
    const InputAnnotations *inputs = &program->inputs;
    unsigned char letters[26]; size_t count = 0, i, cols, longest = 0;
    int ordinary = 0, accepting = 0, dead = 0, absorbing = 0;
    for (i = 0; i < inputs->count; i++) {
        size_t letter = inputs->order[i];
        if (fsm->alphabet[letter]) {
            letters[count++] = (unsigned char)letter;
            if (inputs->descriptions[letter].length > longest)
                longest = inputs->descriptions[letter].length;
        }
    }
    for (i = 0; i < fsm->states.count; i++) {
        if (states[i].accepting) accepting = 1;
        else if (regex_only && !states[i].can_accept) dead = 1;
        else if (i != 0 && !states[i].absorbing) ordinary = 1;
        if (states[i].absorbing) absorbing = 1;
    }
    if (fputs("  graph [label=<<TABLE BORDER=\"1\" COLOR=\"#CBD5E1\" BGCOLOR=\"#F8FAFC\" CELLBORDER=\"0\" CELLSPACING=\"0\" CELLPADDING=\"5\">\n", file) == EOF) return 0;
#ifdef FSL_OUTPUT_TESTING
    if (getenv("FSL_TEST_FAIL_LEGEND_WRITE")) return 0;
#endif
    if (count) {
        cols = count <= 4 ? count : count <= 12 ? 2 : 3;
        if (longest > 60) cols = 1;
        else if (longest > 30 && cols > 2) cols = 2;
        if (fputs("<TR><TD><B>Input Legend</B></TD></TR>\n<TR><TD><TABLE BORDER=\"0\" CELLBORDER=\"0\" CELLSPACING=\"2\">\n", file) == EOF) return 0;
        for (i = 0; i < count; i++) {
            size_t index = letters[i]; Token d = inputs->descriptions[index];
            if (i % cols == 0 && fputs("<TR>", file) == EOF) return 0;
            if (fprintf(file, "<TD ALIGN=\"LEFT\"><B>%c</B>&#160; ", (int)('a' + index)) < 0 ||
                !html_text(file, program->source + d.offset, d.length) || fputs("</TD>", file) == EOF) return 0;
            if (i % cols == cols - 1 || i + 1 == count) {
                size_t remaining = cols - 1 - i % cols;
                while (remaining--) if (fputs("<TD></TD>", file) == EOF) return 0;
                if (fputs("</TR>\n", file) == EOF) return 0;
            }
        }
        if (fputs("</TABLE></TD></TR>\n", file) == EOF) return 0;
    }
    if (fputs("<TR><TD><B>State Key</B></TD></TR>\n<TR><TD><TABLE BORDER=\"0\" CELLBORDER=\"1\" COLOR=\"#CBD5E1\" CELLSPACING=\"3\" CELLPADDING=\"4\"><TR>"
              "<TD>Initial: start arrow</TD>", file) == EOF) return 0;
    if (ordinary && fputs("<TD BGCOLOR=\"" COLOR_ORDINARY "\">Ordinary</TD>", file) == EOF) return 0;
    if (accepting && fputs("<TD BGCOLOR=\"" COLOR_ACCEPTING "\">Regex accepting: double border</TD>", file) == EOF) return 0;
    if (dead && fputs("<TD BGCOLOR=\"" COLOR_DEAD "\">Rejecting dead: dashed border</TD>", file) == EOF) return 0;
    if (absorbing && fputs(highlight ? "<TD>Absorbing: hexagonal shape</TD>" :
                                       "<TD>Absorbing: heavy border</TD>", file) == EOF) return 0;
    if (fputs("</TR></TABLE></TD></TR>\n", file) == EOF) return 0;
    if (highlight) {
        size_t visited = 0, used = 0;
        for (i = 0; i < fsm->states.count; i++) if (highlight->visited[i]) visited++;
        for (i = 0; i < fsm->transition_count; i++) if (highlight->transitions[i]) used++;
        if (fputs("<TR><TD><B>Execution Summary</B></TD></TR>\n", file) == EOF) return 0;
        if (!highlight->has_run) {
            if (fputs("<TR><TD>No run provided</TD></TR>\n", file) == EOF) return 0;
        } else {
            double state_pct = fsm->states.count ? 100.0 * (double)visited / (double)fsm->states.count : 0.0;
            double edge_pct = fsm->transition_count ? 100.0 * (double)used / (double)fsm->transition_count : 0.0;
            if (fprintf(file, "<TR><TD>Inputs processed: %zu | States visited: %zu / %zu (%.1f%%) | Distinct transitions executed: %zu / %zu (%.1f%%) | Final state: %zu</TD></TR>\n",
                        highlight->steps, visited, fsm->states.count, state_pct, used, fsm->transition_count, edge_pct, highlight->final_state) < 0 ||
                fputs("<TR><TD>Visited: blue outline | Unvisited: gray outline | Final: gold outline | Executed: orange bold, xN count | Unexecuted: gray dashed</TD></TR>\n", file) == EOF) return 0;
        }
    }
    return fputs("</TABLE>>];\n", file) != EOF;
}

/* Nonempty alphabets have at least one transition per reachable state, so
 * the configured transition limit bounds their state count. An empty alphabet has
 * exactly the initial state. Reverse scans include nonabsorbing dead cycles. */
static void classify_states(const Fsm *fsm, VisualState *states, int regex_only)
{
    size_t i;
    int has_input = 0, changed;
    for (i = 0; i < 26; i++) if (fsm->alphabet[i]) has_input = 1;
    for (i = 0; i < fsm->states.count; i++) {
        states[i].absorbing = (unsigned char)has_input;
        states[i].accepting = (unsigned char)(regex_only && fsm->states.states[i].values[0] != 0);
        states[i].can_accept = states[i].accepting;
    }
    for (i = 0; i < fsm->transition_count; i++) {
        FsmTransition t = fsm->transitions[i];
        if (t.from != t.to) states[t.from].absorbing = 0;
    }
    if (!regex_only) return;
    do {
        changed = 0;
        for (i = 0; i < fsm->transition_count; i++) {
            FsmTransition t = fsm->transitions[i];
            if (states[t.to].can_accept && !states[t.from].can_accept) {
                states[t.from].can_accept = 1;
                changed = 1;
            }
        }
    } while (changed);
}

static int write_pretty_contents(FILE *file, const SemanticProgram *program,
                                 const Fsm *fsm, Token machine, const ExecutionStats *highlight,
                                 TransitionGroup *groups, VisualState *states)
{
    int regex_only = program->count == 1 && program->registers[0].readonly;
    size_t group_count = 0, i, j, letter;
    classify_states(fsm, states, regex_only);
    if (fputs("digraph fsm {\n"
              "  graph [rankdir=LR, nodesep=0.6, ranksep=1.0, splines=true, bgcolor=\"white\", pad=0.3, labelloc=b, fontname=\"Helvetica\", fontsize=11];\n"
              "  node [shape=box, style=\"rounded,filled\", fontname=\"Helvetica\", fontsize=12, fillcolor=\"" COLOR_ORDINARY "\", color=\"#475569\", fontcolor=\"#0F172A\", margin=\"0.18,0.12\"];\n"
              "  edge [fontname=\"Helvetica\", fontsize=11, color=\"#64748B\", fontcolor=\"#334155\", arrowsize=0.8];\n"
              "  subgraph cluster_machine {\n"
              "  graph [label=\"Machine: ", file) == EOF ||
        fwrite(program->source + machine.offset, 1, machine.length, file) != machine.length ||
        fputs("\", labelloc=t, fontname=\"Helvetica\", fontsize=16, color=\"transparent\"];\n"
              "  start [shape=point, label=\"\", width=0.12, color=\"#166534\"];\n"
              "  start -> 0;\n", file) == EOF)
        return 0;
#ifdef FSL_OUTPUT_TESTING
    /* Exercise cleanup of a partially written optional staging file. */
    if (getenv("FSL_TEST_FAIL_PRETTY_WRITE")) return 0;
    if (highlight && getenv("FSL_TEST_FAIL_HIGHLIGHT_WRITE")) return 0;
#endif
    for (i = 0; i < fsm->states.count; i++) {
        int dead = regex_only && !states[i].can_accept;
        if (fprintf(file, "  %zu [label=\"State %zu", i, i) < 0 ||
            !values(file, program, fsm->states.states[i].values, "\\n")) return 0;
        if (dead || states[i].accepting || states[i].absorbing) {
            if (fputs("\\n[", file) == EOF ||
                (dead && fputs("rejecting dead", file) == EOF) ||
                (states[i].accepting && fputs("regex accepting", file) == EOF) ||
                (states[i].absorbing && fputs(dead || states[i].accepting ? ", absorbing" : "absorbing", file) == EOF) ||
                fputc(']', file) == EOF) return 0;
        }
        if (highlight && highlight->has_run &&
            fprintf(file, "\\n[%s%s]", highlight->visited[i] ? "visited" : "unvisited",
                    i == highlight->final_state ? ", final" : "") < 0) return 0;
        if (fputc('"', file) == EOF) return 0;
        if (dead) {
            if (fputs(", fillcolor=\"" COLOR_DEAD "\", color=\"#991B1B\", style=\"rounded,filled,dashed\"", file) == EOF) return 0;
        } else if (states[i].accepting) {
            if (fputs(", fillcolor=\"" COLOR_ACCEPTING "\", color=\"#6B21A8\", peripheries=2", file) == EOF) return 0;
        } else if (i == 0 && fputs(", fillcolor=\"" COLOR_INITIAL "\", color=\"#166534\"", file) == EOF) return 0;
        if (states[i].absorbing &&
            fputs(highlight ? ", shape=hexagon" : ", penwidth=2", file) == EOF) return 0;
        if (highlight && highlight->has_run) {
            if (!highlight->visited[i] && !dead && !states[i].accepting &&
                fputs(", fillcolor=\"#F1F5F9\"", file) == EOF) return 0;
            if (i == highlight->final_state) {
                if (fputs(", color=\"#B45309\", penwidth=3", file) == EOF) return 0;
            } else if (highlight->visited[i]) {
                if (fputs(", color=\"#1D4ED8\", penwidth=2", file) == EOF) return 0;
            } else if (fputs(", color=\"#94A3B8\"", file) == EOF) return 0;
        }
        if (fputs("];\n", file) == EOF)
            return 0;
    }
    for (i = 0; i < fsm->transition_count; i++) {
        FsmTransition t = fsm->transitions[i];
        int executed = highlight && highlight->has_run && highlight->transitions[i] != 0;
        for (j = 0; j < group_count; j++)
            if (groups[j].from == t.from && groups[j].to == t.to && groups[j].executed == executed) break;
        if (j == group_count) {
            groups[j].from = t.from; groups[j].to = t.to; groups[j].executed = executed; group_count++;
        }
        groups[j].letters[(size_t)(t.input - 'a')] = executed ? highlight->transitions[i] : 1;
    }
    for (i = 0; i < group_count; i++) {
        int first = 1;
        if (fprintf(file, "  %zu -> %zu [label=\"", groups[i].from, groups[i].to) < 0) return 0;
        for (letter = 0; letter < 26; letter++) if (groups[i].letters[letter]) {
            if ((!first && fputs(", ", file) == EOF) || fputc((int)('a' + letter), file) == EOF) return 0;
            if (groups[i].executed && fprintf(file, " x%zu", groups[i].letters[letter]) < 0) return 0;
            first = 0;
        }
        if (groups[i].executed) {
            if (fputs("\", color=\"#C2410C\", fontcolor=\"#9A3412\", penwidth=2.5];\n", file) == EOF) return 0;
        } else if (highlight && highlight->has_run) {
            if (fputs("\", color=\"#94A3B8\", fontcolor=\"#64748B\", style=dashed];\n", file) == EOF) return 0;
        } else if (fputs("\"];\n", file) == EOF) return 0;
    }
    return fputs("  }\n", file) != EOF && write_legend(file, program, fsm, states, regex_only, highlight) &&
           fputs("}\n", file) != EOF && !ferror(file);
}

/* The writer owns its machine-sized scratch space, including on write failure. */
static int write_pretty(FILE *file, const SemanticProgram *program,
                        const Fsm *fsm, Token machine, const ExecutionStats *highlight,
                        int *memory_error)
{
    TransitionGroup *groups = NULL;
    VisualState *states = NULL;
    int ok = 0;
#ifdef FSL_OUTPUT_TESTING
    const char *fault = getenv("FSL_TEST_FAIL_GRAPH_ALLOC");
#endif
    if (fsm->transition_count > SIZE_MAX / sizeof(*groups) ||
        fsm->states.count > SIZE_MAX / sizeof(*states)) goto memory_failure;
#ifdef FSL_OUTPUT_TESTING
    if (fsm->states.count && fault && strcmp(fault, "states") == 0) goto memory_failure;
#endif
    if (fsm->states.count && !(states = calloc(fsm->states.count, sizeof(*states)))) goto memory_failure;
#ifdef FSL_OUTPUT_TESTING
    if (fsm->transition_count && fault && strcmp(fault, "groups") == 0) goto memory_failure;
#endif
    if (fsm->transition_count && !(groups = calloc(fsm->transition_count, sizeof(*groups)))) goto memory_failure;
    ok = write_pretty_contents(file, program, fsm, machine, highlight, groups, states);
    free(groups);
    free(states);
    return ok;
memory_failure:
    *memory_error = 1;
    free(groups);
    free(states);
    return 0;
}

static int write_file(FILE *file, size_t kind, const SemanticProgram *program,
                      const Fsm *fsm, const RunResult *run, Token machine,
                      const ExecutionStats *highlight, int *memory_error)
{
    size_t i;
    if (kind == 0) {
        for (i = 0; i < fsm->transition_count; i++) {
            FsmTransition t = fsm->transitions[i];
            if (fprintf(file, "%zu:%c>%zu\n", t.from, t.input, t.to) < 0) return 0;
        }
    } else if (kind == 1) {
        for (i = 0; i < run->length; i++) if (fprintf(file, "%c\n", run->inputs[i]) < 0) return 0;
    } else if (kind == 2) {
        for (i = 0; i < fsm->states.count; i++) {
            if (fprintf(file, "%zu", i) < 0 || !values(file, program, fsm->states.states[i].values, " ") ||
                fputc('\n', file) == EOF) return 0;
        }
    } else if (kind == 4) {
        return write_pretty(file, program, fsm, machine, NULL, memory_error);
    } else if (kind == 5) {
        return write_pretty(file, program, fsm, machine, highlight, memory_error);
    } else {
        if (fputs("digraph fsm {\n", file) == EOF) return 0;
        for (i = 0; i < fsm->states.count; i++) {
            if (fprintf(file, "  %zu [label=\"%zu", i, i) < 0 ||
                !values(file, program, fsm->states.states[i].values, "\\n") ||
                fputs("\"];\n", file) == EOF) return 0;
        }
        for (i = 0; i < fsm->transition_count; i++) {
            FsmTransition t = fsm->transitions[i];
            if (fprintf(file, "  %zu -> %zu [label=\"%c\"];\n", t.from, t.to, t.input) < 0) return 0;
        }
        if (fputs("}\n", file) == EOF) return 0;
    }
    return !ferror(file);
}

static void cleanup(OutputFile *files, size_t count)
{
    size_t i;
    for (i = 0; i < count; i++) {
        if (files[i].staged_exists) remove(files[i].staged);
        free(files[i].destination);
        free(files[i].staged);
        free(files[i].backup);
    }
}

int output_publish(const char *source_path, size_t source_length, const AstNode *tree,
                   const SemanticProgram *program, const Fsm *fsm,
                   const RunResult *run, int pretty, const ExecutionStats *highlight, OutputError *error)
{
    static const char *const suffixes[] = {".fsm", ".inputs", ".map", ".dot", ".pretty.dot", ".highlight.dot"};
    OutputFile files[6] = {{0}};
    size_t i, count = 4 + (pretty ? 1 : 0) + (highlight ? 1 : 0);
    int rollback_failed = 0;
    PathStatus path_status;
    error->message[0] = '\0'; error->category = DIAG_OUTPUT;
    for (i = 0; i < count; i++) {
        FILE *file;
        int ok, memory_error = 0;
        size_t kind = i == 4 && !pretty ? 5 : i;
        files[i].destination = make_path(source_path, tree->first_child->as.text, program->source, suffixes[kind], &path_status);
        if (!files[i].destination) {
            error->category = path_status == PATH_NO_MEMORY ? DIAG_MEMORY : DIAG_OUTPUT;
            snprintf(error->message, sizeof(error->message), "%s", path_status == PATH_NO_MEMORY ?
                     "out of memory building output paths" : "output path is too long"); goto rollback;
        }
        if (strcmp(files[i].destination, source_path) == 0) {
            snprintf(error->message, sizeof(error->message), "output path would overwrite the source file"); goto rollback;
        }
        file = temporary(files[i].destination, "fslc-stage", &files[i].staged, &path_status);
        if (!file) {
            error->category = path_status == PATH_NO_MEMORY ? DIAG_MEMORY : DIAG_OUTPUT;
            snprintf(error->message, sizeof(error->message), "%s", path_status == PATH_NO_MEMORY ?
                     "out of memory building output staging path" : path_status == PATH_TOO_LONG ?
                     "output staging path is too long" : "cannot create output staging file"); goto rollback;
        }
        files[i].staged_exists = 1;
        ok = write_file(file, kind, program, fsm, run, tree->first_child->as.text, highlight, &memory_error);
        if (fclose(file) != 0) ok = 0;
        if (!ok) {
            if (memory_error) error->category = DIAG_MEMORY;
            snprintf(error->message, sizeof(error->message), "%s", memory_error ?
                     "out of memory preparing Graphviz output" : "cannot write output staging file");
            goto rollback;
        }
    }
    /* Reserve missing destinations and move existing files to unique backups. */
    for (i = 0; i < count; i++) {
        FILE *probe = fopen(files[i].destination, "rb");
        if (probe) {
            FILE *backup;
            size_t matched = 0;
            int ch, same = 1, read_error;
            /* Conservatively reject a possible source alias, including a source
             * symlink pointing at an output. C11 has no file-identity API. */
            while ((ch = fgetc(probe)) != EOF) {
                if (matched == source_length || (unsigned char)ch != (unsigned char)program->source[matched]) {
                    same = 0; break;
                }
                matched++;
            }
            read_error = ferror(probe);
            if (fclose(probe) != 0 || read_error) { snprintf(error->message, sizeof(error->message), "cannot safely inspect existing output"); goto rollback; }
            if (same && matched == source_length) {
                snprintf(error->message, sizeof(error->message), "existing output matches source contents; refusing possible source alias"); goto rollback;
            }
            backup = temporary(files[i].destination, "fslc-backup", &files[i].backup, &path_status);
            if (!backup) {
                error->category = path_status == PATH_NO_MEMORY ? DIAG_MEMORY : DIAG_OUTPUT;
                snprintf(error->message, sizeof(error->message), "%s", path_status == PATH_NO_MEMORY ?
                         "out of memory building output backup path" : path_status == PATH_TOO_LONG ?
                         "output backup path is too long" : "cannot create output backup"); goto rollback;
            }
            if (fclose(backup) != 0) { remove(files[i].backup); snprintf(error->message, sizeof(error->message), "cannot close output backup"); goto rollback; }
            if (rename(files[i].destination, files[i].backup) != 0) {
                remove(files[i].backup); snprintf(error->message, sizeof(error->message), "cannot back up existing output"); goto rollback;
            }
            files[i].backup_exists = 1;
        } else {
            FILE *reserved = fopen(files[i].destination, "wbx");
            if (!reserved) { snprintf(error->message, sizeof(error->message), "cannot safely reserve output path"); goto rollback; }
            files[i].reserved = 1;
            if (fclose(reserved) != 0) { snprintf(error->message, sizeof(error->message), "cannot close reserved output"); goto rollback; }
        }
    }
    for (i = 0; i < count; i++) {
        if (rename(files[i].staged, files[i].destination) != 0) {
            snprintf(error->message, sizeof(error->message), "cannot install output file"); goto rollback;
        }
        files[i].staged_exists = 0; files[i].installed = 1; files[i].reserved = 0;
    }
    for (i = 0; i < count; i++) {
        if (files[i].backup_exists && remove(files[i].backup) != 0) {
            size_t used = strlen(error->message);
            snprintf(error->message + used, sizeof(error->message) - used,
                     "%sbackup retained at %s", used ? "; " : "", files[i].backup);
        }
    }
    cleanup(files, count); return 1;

rollback:
    for (i = 0; i < count; i++) {
        if ((files[i].installed || files[i].reserved) && remove(files[i].destination) != 0) rollback_failed = 1;
        if (files[i].backup_exists && rename(files[i].backup, files[i].destination) != 0) {
            size_t used = strlen(error->message);
            snprintf(error->message + used, sizeof(error->message) - used,
                     "; recovery copy retained at %s", files[i].backup);
            rollback_failed = 1;
        }
    }
    if (rollback_failed && strlen(error->message) < sizeof(error->message) - 25)
        strcat(error->message, "; recovery incomplete");
    cleanup(files, count); return 0;
}
