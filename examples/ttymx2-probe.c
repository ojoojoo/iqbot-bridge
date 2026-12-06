/**
 * Is /dev/ttyMX2 the RJ12 port?
 *
 * The kernel reports three UARTs. ttyMX0 is the console (transmits
 * only), ttyMX1 is the Bluetooth module, and ttyMX2 has never moved a
 * byte in either direction. If the RJ12 goes anywhere, it is ttyMX2.
 *
 * Opens it, sets 115200 8N1, sends 0x55 for thirty seconds. 0x55 is
 * deliberate: with start and stop bits it is as close to a square wave
 * as a UART produces, so the narrowest pulse on a scope is one bit
 * time - 8.68 us at 115200.
 *
 * Results go to /mnt/disk/ttytest.log, on the writable jffs2 partition,
 * so there is an answer even if the scope shows nothing and even if the
 * robot has to be power-cycled afterwards.
 *
 * Two things learned the hard way, recorded so they are not repeated:
 *
 *   1. This must be a behavior, not main(). The runtime looks up the
 *      symbol __behavior__Main - a __behavior_t struct that
 *      define(behavior(Main)) generates - and starts its entrypoint as
 *      a thread. A program carrying only main() links with a warning
 *      about that undefined symbol and then silently never runs.
 *
 *   2. No <errno.h>. There are no kernel headers on this robot and
 *      /usr/include/bits/errno.h needs linux/errno.h, so including it
 *      fails the build. Return codes are logged as plain numbers.
 *
 * ttyMX1 is deliberately absent from the candidate list: writing to it
 * would corrupt the Bluetooth link these results come back through.
 * Nothing here touches the read-only root filesystem.
 *
 * @version 1.0
 */

#include "c-like.h"
#include "robot.h"

#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <termios.h>
#include <time.h>
#include <sys/types.h>
#include <sys/stat.h>

/*
 * /proc/tty/drivers lists ttyMX at major 4, minors 64 to 66, so ttyMX2
 * is 4,66 - but DeAgostini never created the node, and /dev sits on the
 * read-only cramfs so one cannot be added there. /tmp is tmpfs, which
 * holds device nodes perfectly well, and we run as root. Make the node
 * in RAM instead. It disappears at the next reboot and nothing
 * persistent is touched.
 */
#define MX_MAJOR 4
#define MX2_MINOR 66
#define MKNODE "/tmp/mx2"

#define LOGPATH "/mnt/disk/ttytest.log"
#define SECONDS 30

define( behavior(Main) )
{
	FILE *lg;
	int fd = -1, i, n;
	const char *used = 0;
	struct termios t;
	char buf[64];
	long total = 0, fails = 0;
	time_t end;

	static const char *cands[] = {
		MKNODE,
		"/dev/ttyMX2",
		"/dev/cuamx2",
		0
	};

	lg = fopen(LOGPATH, "w");
	if (!lg)
		return;
	setvbuf(lg, (char *)0, _IONBF, 0);
	fprintf(lg, "ttyMX2 probe running as a behavior\n");

	lcd_clear();
	lcd_write_string(1, 1, "ttyMX2 probe");

	unlink(MKNODE);
	n = mknod(MKNODE, S_IFCHR | 0600, (MX_MAJOR << 8) | MX2_MINOR);
	fprintf(lg, "mknod %s c %d %d -> %d\n",
		MKNODE, MX_MAJOR, MX2_MINOR, n);

	for (i = 0; cands[i]; i++) {
		fd = open(cands[i], O_RDWR | O_NOCTTY | O_NONBLOCK);
		fprintf(lg, "open %-14s -> fd %d\n", cands[i], fd);
		if (fd >= 0) {
			used = cands[i];
			break;
		}
	}

	if (fd < 0) {
		fprintf(lg, "RESULT: no device node could be opened.\n");
		lcd_write_string(2, 1, "no node");
		fclose(lg);
		return;
	}

	memset(&t, 0, sizeof t);
	t.c_cflag = B115200 | CS8 | CLOCAL | CREAD;
	t.c_iflag = 0;
	t.c_oflag = 0;
	t.c_lflag = 0;
	t.c_cc[VMIN] = 0;
	t.c_cc[VTIME] = 0;
	fprintf(lg, "tcsetattr 115200 8N1 -> %d\n", tcsetattr(fd, TCSANOW, &t));

	memset(buf, 0x55, sizeof buf);
	fprintf(lg, "sending 0x55 on %s for %d seconds\n", used, SECONDS);
	lcd_write_string(2, 1, "sending 0x55");

	end = time((time_t *)0) + SECONDS;
	while (time((time_t *)0) < end) {
		n = write(fd, buf, sizeof buf);
		if (n > 0)
			total += n;
		else
			fails++;
		msleep(20);
	}

	fprintf(lg, "RESULT: wrote %ld bytes, %ld refused, on %s\n",
		total, fails, used);
	fprintf(lg, "A flat scope now means this UART is not the RJ12.\n");
	close(fd);
	fclose(lg);

	lcd_clear();
	lcd_write_string(1, 1, "probe done");
}
