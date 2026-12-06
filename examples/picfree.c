/* Free camera slots, by deleting only pictures we provably already hold.
 *
 * The robot caps the camera at 50 files. All 50 were occupied, so brain
 * register 5 returned 254 and every shot was refused. The file-transfer
 * capability has no delete, but a user program runs as root and can unlink.
 *
 * The list below is a whitelist, not a pattern. Each index named here was
 * checked byte-for-byte against the local camera-roll archive and matched
 * exactly. Slots 9 and 10 hold photos taken today that are NOT in the
 * archive, and slots 31-50 were never archived at all because the bridge's
 * directory listing truncates at 30 entries. None of those are listed, so
 * none of them can be removed by this program.
 */
#include "c-like.h"
#include "robot.h"
#include <stdio.h>
#include <sys/stat.h>
#include <sys/vfs.h>
#include <unistd.h>

#define LOGPATH "/mnt/disk/picfree.log"

/* verified byte-identical to camera-roll/ - safe to remove */
static const int SAFE[] = {
    1, 2, 3, 4, 5, 6, 7, 8,
    11, 12, 13, 14, 15, 16, 17, 18, 19, 20,
    21, 22, 23, 24, 25, 26, 27, 28,
    0
};

define( behavior(Main) )
{
    FILE *lg;
    struct stat st;
    struct statfs sf;
    char path[128];
    int i, idx, gone = 0, missing = 0, failed = 0, left = 0;
    long freed = 0;

    lg = fopen(LOGPATH, "w");
    if (!lg) return;

    for (i = 0; SAFE[i]; i++) {
        idx = SAFE[i];
        sprintf(path, "/mnt/disk/pictures/pict%04d.jpg", idx);
        if (stat(path, &st) != 0) { missing++; continue; }
        if (unlink(path) == 0) {
            gone++;
            freed += (long)st.st_size;
            fprintf(lg, "deleted pict%04d.jpg %ld\n", idx, (long)st.st_size);
        } else {
            failed++;
            fprintf(lg, "FAILED  pict%04d.jpg\n", idx);
        }
    }

    /* what survives, so the count can be checked against the 50-file cap */
    for (idx = 1; idx <= 60; idx++) {
        sprintf(path, "/mnt/disk/pictures/pict%04d.jpg", idx);
        if (stat(path, &st) == 0) left++;
    }

    fprintf(lg, "DELETED=%d MISSING=%d FAILED=%d FREEDBYTES=%ld REMAINING=%d\n",
            gone, missing, failed, freed, left);
    if (statfs("/mnt/disk", &sf) == 0)
        fprintf(lg, "disk now: %ld KB free of %ld KB\n",
                (long)(sf.f_bfree * (sf.f_bsize / 1024)),
                (long)(sf.f_blocks * (sf.f_bsize / 1024)));
    fclose(lg);
}
