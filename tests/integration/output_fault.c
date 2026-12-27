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
