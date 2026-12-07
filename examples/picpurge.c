/* Free the camera's scratch slots, so look() never runs out.
 *
 * The robot caps the camera at 50 files and reports 254 in brain register 5
 * once they are all taken. The file-transfer protocol has no delete, but a
 * user program runs as root, so this calls unlink directly.
 *
 * SLOT RANGE IS THE WHOLE SAFETY STORY. Slots 1 to PURGE_MAX are scratch:
 * every file there was taken by an automated session and already consumed -
 * the vision model turned it into a sentence and nothing kept the pixels.
 * Slots above PURGE_MAX are the owner's own photographs and are NEVER
 * touched, which is why this loop stops rather than scanning the directory.
 * Do not "improve" this by walking pictures/ and deleting what it finds.
 *
 * Compile once into a program slot; after that one HTTP call runs it, which
 * is what llmdrive.py does when a shot comes back refused.
 */
#include "c-like.h"
#include "robot.h"
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

#define PURGE_MAX 30            /* never raise this without archiving first */
#define LOGPATH "/mnt/disk/picpurge.log"

define( behavior(Main) )
{
    FILE *lg;
    struct stat st;
    char path[128];
    int i, gone = 0, absent = 0, failed = 0;
    long freed = 0;

    lg = fopen(LOGPATH, "w");

    for (i = 1; i <= PURGE_MAX; i++) {
        sprintf(path, "/mnt/disk/pictures/pict%04d.jpg", i);
        if (stat(path, &st) != 0) { absent++; continue; }
        if (unlink(path) == 0) {
            gone++;
            freed += (long)st.st_size;
        } else {
            failed++;
        }
    }

    if (lg) {
        fprintf(lg, "purged slots 1-%d: deleted=%d absent=%d failed=%d freed=%ld\n",
                PURGE_MAX, gone, absent, failed, freed);
        fclose(lg);
    }
}
