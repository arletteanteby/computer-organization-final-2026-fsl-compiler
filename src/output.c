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
        } else if (fprintf(file, "%" PRId64, v[i]) < 0) return 0;
    }
    return 1;
}

static int write_file(FILE *file, size_t kind, const SemanticProgram *program,
                      const Fsm *fsm, const RunResult *run)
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

static void cleanup(OutputFile files[4])
{
    size_t i;
    for (i = 0; i < 4; i++) {
        if (files[i].staged_exists) remove(files[i].staged);
        free(files[i].destination); free(files[i].staged); free(files[i].backup);
    }
}

int output_publish(const char *source_path, size_t source_length, const AstNode *tree,
                   const SemanticProgram *program, const Fsm *fsm,
                   const RunResult *run, OutputError *error)
{
    static const char *const suffixes[] = {".fsm", ".inputs", ".map", ".dot"};
    OutputFile files[4] = {{0}};
    size_t i;
    int rollback_failed = 0;
    error->message[0] = '\0';
    for (i = 0; i < 4; i++) {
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
        ok = write_file(file, i, program, fsm, run);
        if (fclose(file) != 0) ok = 0;
        if (!ok) { snprintf(error->message, sizeof(error->message), "cannot write output staging file"); goto rollback; }
    }
    /* Reserve missing destinations and move existing files to unique backups. */
    for (i = 0; i < 4; i++) {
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
    for (i = 0; i < 4; i++) {
        if (rename(files[i].staged, files[i].destination) != 0) {
            snprintf(error->message, sizeof(error->message), "cannot install output file"); goto rollback;
        }
        files[i].staged_exists = 0; files[i].installed = 1; files[i].reserved = 0;
    }
    for (i = 0; i < 4; i++) {
        if (files[i].backup_exists && remove(files[i].backup) != 0) {
            size_t used = strlen(error->message);
            snprintf(error->message + used, sizeof(error->message) - used,
                     "%sbackup retained at %s", used ? "; " : "", files[i].backup);
        }
    }
    cleanup(files); return 1;

rollback:
    for (i = 0; i < 4; i++) {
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
    cleanup(files); return 0;
}
