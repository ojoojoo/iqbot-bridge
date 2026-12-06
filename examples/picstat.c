/* What is actually stopping the camera?
 *
 * Brain register 5 reads 254, "too many photos", and the archive step only
 * truncated the old files - the 30 directory entries all survived. Two
 * explanations fit: the firmware counts FILES, or /mnt/disk has no room.
 *
 * This separates them without risking a single image. It unlinks only the
 * files whose size is already zero, so no picture data can be lost, and it
 * reports free space before and after. If the camera recovers, the limit is
 * the file count. If it does not, the limit is space.
 *
 * No <dirent.h>: it includes linux/limits.h, which this robot does not ship
 * (the same trap as <errno.h>). The names are predictable, so they are built.
 */
#include "c-like.h"
#include "robot.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/vfs.h>
#include <unistd.h>

#define LOGPATH "/mnt/disk/picstat.log"
#define MAXPIC  60

static void space(FILE *lg, const char *when)
{
    struct statfs sf;
    if (statfs("/mnt/disk", &sf) == 0)
        fprintf(lg, "%s: %ld KB total, %ld KB free (bsize %ld)\n", when,
                (long)(sf.f_blocks * (sf.f_bsize / 1024)),
                (long)(sf.f_bfree * (sf.f_bsize / 1024)),
                (long)sf.f_bsize);
    else
        fprintf(lg, "%s: statfs failed\n", when);
}

define( behavior(Main) )
{
    FILE *lg;
    struct stat st;
    char path[128];
    int i, found = 0, empty = 0, killed = 0, failed = 0;
    long total = 0;

    lg = fopen(LOGPATH, "w");
    if (!lg) return;

    space(lg, "before");

    for (i = 1; i <= MAXPIC; i++) {
        sprintf(path, "/mnt/disk/pictures/pict%04d.jpg", i);
        if (stat(path, &st) != 0) continue;
        found++;
        total += (long)st.st_size;
        if (st.st_size != 0) {
            fprintf(lg, "keep  pict%04d.jpg %ld\n", i, (long)st.st_size);
            continue;
        }
        empty++;
        if (unlink(path) == 0) { killed++; fprintf(lg, "unlink pict%04d.jpg ok\n", i); }
        else                   { failed++; fprintf(lg, "unlink pict%04d.jpg FAILED\n", i); }
    }

    fprintf(lg, "FOUND=%d EMPTY=%d DELETED=%d FAILED=%d KEPTBYTES=%ld\n",
            found, empty, killed, failed, total);
    space(lg, "after");
    fclose(lg);
}
