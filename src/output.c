#include "output.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef FSL_OUTPUT_TESTING
int fsl_test_rename(const char *old_path, const char *new_path);
#define rename fsl_test_rename
#endif

typedef struct {
    char *destination, *staged, *backup;
    int staged_exists, backup_exists, reserved, installed;
} OutputFile;

static char *make_path(const char *source, Token name, const char *text, const char *suffix)
{
    const char *slash = strrchr(source, '/');
    size_t dir = slash ? (size_t)(slash - source + 1) : 0;
    size_t suffix_len = strlen(suffix), total;
    char *path;
    if (dir == SIZE_MAX || name.length > SIZE_MAX - dir - 1 ||
        suffix_len > SIZE_MAX - dir - name.length - 1) return NULL;
    total = dir + name.length + suffix_len + 1;
    path = malloc(total);
    if (!path) return NULL;
    memcpy(path, source, dir);
    memcpy(path + dir, text + name.offset, name.length);
    memcpy(path + dir + name.length, suffix, suffix_len + 1);
    return path;
}

/* Exclusive creation avoids overwriting pre-existing temporary files. */
static FILE *temporary(const char *destination, const char *role, char **path)
{
    size_t len = strlen(destination), role_len = strlen(role), attempt;
    FILE *file;
    if (len > SIZE_MAX - role_len - 32) return NULL;
    *path = malloc(len + role_len + 32);
    if (!*path) return NULL;
    for (attempt = 0; attempt < 10000; attempt++) {
        snprintf(*path, len + role_len + 32, "%s.%s.%zu", destination, role, attempt);
        file = fopen(*path, "wbx");
        if (file) return file;
    }
    free(*path); *path = NULL;
    return NULL;
}

static int values(FILE *file, const SemanticProgram *program, const int64_t *v, const char *separator)
{
    size_t i;
    for (i = 0; i < program->count; i++) {
        Token name = program->registers[i].name;
        if (fputs(separator, file) == EOF ||
            fwrite(program->source + name.offset, 1, name.length, file) != name.length ||
            fputc('=', file) == EOF) return 0;
        if (program->registers[i].type == VALUE_BOOLEAN) {
            if (fputs(v[i] ? "true" : "false", file) == EOF) return 0;
        } else if (program->registers[i].type == VALUE_ENUM) {
            const Register *reg = &program->registers[i];
            Token member;
            if (v[i] < 0 || (uint64_t)v[i] >= reg->enum_count) return 0;
            member = reg->enum_members[(size_t)v[i]];
            if (fwrite(program->source + member.offset, 1, member.length, file) != member.length) return 0;
        } else if (fprintf(file, "%" PRId64, v[i]) < 0) return 0;
    }
    return 1;
}

/* Formatting is independent of state generation. Groups live on the stack;
 * their count cannot exceed the fixed maximum number of FSM transitions. */
typedef struct {
    size_t from, to;
    unsigned char letters[26];
} TransitionGroup;

static int write_pretty(FILE *file, const SemanticProgram *program,
                        const Fsm *fsm, Token machine)
{
    TransitionGroup groups[FSM_MAX_TRANSITIONS] = {{0}};
    size_t group_count = 0, i, j, letter;
    if (fputs("digraph fsm {\n"
              "  graph [rankdir=LR, nodesep=0.6, ranksep=1.0, splines=true, bgcolor=\"white\", pad=0.3, labelloc=t, fontname=\"Helvetica\", fontsize=16, label=\"Machine: ", file) == EOF ||
        fwrite(program->source + machine.offset, 1, machine.length, file) != machine.length ||
        fputs("\"];\n"
              "  node [shape=box, style=\"rounded,filled\", fontname=\"Helvetica\", fontsize=12, fillcolor=\"#EFF6FF\", color=\"#475569\", fontcolor=\"#0F172A\", margin=\"0.18,0.12\"];\n"
              "  edge [fontname=\"Helvetica\", fontsize=11, color=\"#64748B\", fontcolor=\"#334155\", arrowsize=0.8];\n", file) == EOF)
        return 0;
#ifdef FSL_OUTPUT_TESTING
    /* Exercise cleanup of a partially written optional staging file. */
    if (getenv("FSL_TEST_FAIL_PRETTY_WRITE")) return 0;
#endif
    for (i = 0; i < fsm->states.count; i++) {
        if (fprintf(file, "  %zu [label=\"State %zu", i, i) < 0 ||
            !values(file, program, fsm->states.states[i].values, "\\n") ||
            fputs(i == 0 ? "\", fillcolor=\"#DCFCE7\", color=\"#166534\"];\n" : "\"];\n", file) == EOF)
            return 0;
    }
    for (i = 0; i < fsm->transition_count; i++) {
        FsmTransition t = fsm->transitions[i];
        for (j = 0; j < group_count; j++)
            if (groups[j].from == t.from && groups[j].to == t.to) break;
        if (j == group_count) {
            groups[j].from = t.from; groups[j].to = t.to; group_count++;
        }
        groups[j].letters[(size_t)(t.input - 'a')] = 1;
    }
    for (i = 0; i < group_count; i++) {
        int first = 1;
        if (fprintf(file, "  %zu -> %zu [label=\"", groups[i].from, groups[i].to) < 0) return 0;
        for (letter = 0; letter < 26; letter++) if (groups[i].letters[letter]) {
            if ((!first && fputs(", ", file) == EOF) || fputc((int)('a' + letter), file) == EOF) return 0;
            first = 0;
        }
        if (fputs("\"];\n", file) == EOF) return 0;
    }
    return fputs("}\n", file) != EOF && !ferror(file);
}

static int write_file(FILE *file, size_t kind, const SemanticProgram *program,
                      const Fsm *fsm, const RunResult *run, Token machine)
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
        return write_pretty(file, program, fsm, machine);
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
        free(files[i].destination); free(files[i].staged); free(files[i].backup);
    }
}

int output_publish(const char *source_path, size_t source_length, const AstNode *tree,
                   const SemanticProgram *program, const Fsm *fsm,
                   const RunResult *run, int pretty, OutputError *error)
{
    static const char *const suffixes[] = {".fsm", ".inputs", ".map", ".dot", ".pretty.dot"};
    OutputFile files[5] = {{0}};
    size_t i, count = pretty ? 5 : 4;
    int rollback_failed = 0;
    error->message[0] = '\0';
    for (i = 0; i < count; i++) {
        FILE *file;
        int ok;
        files[i].destination = make_path(source_path, tree->first_child->as.text, program->source, suffixes[i]);
        if (!files[i].destination) { snprintf(error->message, sizeof(error->message), "out of memory building output paths"); goto rollback; }
        if (strcmp(files[i].destination, source_path) == 0) {
            snprintf(error->message, sizeof(error->message), "output path would overwrite the source file"); goto rollback;
        }
        file = temporary(files[i].destination, "fslc-stage", &files[i].staged);
        if (!file) { snprintf(error->message, sizeof(error->message), "cannot create output staging file"); goto rollback; }
        files[i].staged_exists = 1;
        ok = write_file(file, i, program, fsm, run, tree->first_child->as.text);
        if (fclose(file) != 0) ok = 0;
        if (!ok) { snprintf(error->message, sizeof(error->message), "cannot write output staging file"); goto rollback; }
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
            backup = temporary(files[i].destination, "fslc-backup", &files[i].backup);
            if (!backup) { snprintf(error->message, sizeof(error->message), "cannot create output backup"); goto rollback; }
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
