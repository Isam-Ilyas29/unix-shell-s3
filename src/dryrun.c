#include "dryrun.h"

#include <string.h>


bool dryrun(const char* cmd, char* impact)
{
    if (strncmp(cmd, "rm ", 3) == 0)
    {
        strcpy(impact, "this will remove files");
        return true;
    }
    if (strncmp(cmd, "mv ", 3) == 0)
    {
        strcpy(impact, "this will move files");
        return true;
    }
    return false;
}
