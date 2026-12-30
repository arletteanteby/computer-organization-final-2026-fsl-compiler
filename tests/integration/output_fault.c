#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The test binary fails exactly one rename; recovery uses real renames. */
int fsl_test_rename(const char *old_path, const char *new_path)
{
    static unsigned count;
    const char *setting = getenv("FSL_TEST_FAIL_RENAME");
    count++;
    if (setting) {
        const char *next = strchr(setting, ',');
        if (count == strtoul(setting, NULL, 10) ||
            (next && count == strtoul(next + 1, NULL, 10))) return -1;
    }
    return rename(old_path, new_path);
}

/* Independent failure points for each temporary-file role. */
int fsl_test_temporary_failure(const char *role, int allocation)
{
    static unsigned stage_alloc, backup_alloc, stage_create, backup_create;
    unsigned *count;
    const char *setting = getenv(allocation ? "FSL_TEST_TEMP_ALLOC" : "FSL_TEST_TEMP_CREATE");
    const char *kind = strcmp(role, "fslc-stage") == 0 ? "stage" : "backup";
    size_t len = strlen(kind);
    count = allocation ? (kind[0] == 's' ? &stage_alloc : &backup_alloc) :
                         (kind[0] == 's' ? &stage_create : &backup_create);
    ++*count;
    return setting && strncmp(setting, kind, len) == 0 && setting[len] == ':' &&
           strtoul(setting + len + 1, NULL, 10) == *count;
}
