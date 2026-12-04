/* FM power-up/tune/RSSI/power-down check against the stock MediaTek FM
 * ioctls (fmradio/inc/fm_ioctl.h; the stock numbers encode a pointer size). */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
struct fm_tune_parm { uint8_t err, band, space, hilo; uint16_t freq; };
#define M 0xf5
#define POWERUP   _IOWR(M, 0, struct fm_tune_parm*)
#define POWERDOWN _IOWR(M, 1, int32_t*)
#define TUNE      _IOWR(M, 2, struct fm_tune_parm*)
#define GETRSSI   _IOWR(M, 7, int32_t*)
#define GETCHIPID _IOWR(M, 10, uint16_t*)
int main(int argc, char **argv)
{
	int n = argc - 1, i, fd = open("/dev/fm", O_RDWR);
	struct fm_tune_parm p = { 0, 1, 1, 0, 9800 };
	int32_t rssi = 0, type = 0; uint16_t id = 0; int r;
	if (fd < 0) { perror("open /dev/fm"); return 1; }
	if (n > 0) p.freq = atoi(argv[1]);
	r = ioctl(fd, POWERUP, &p); printf("powerup rc=%d err=%u freq=%u\n", r, p.err, p.freq);
	if (r == 0) {
		r = ioctl(fd, GETCHIPID, &id); printf("chipid rc=%d 0x%04x\n", r, id);
		for (i = 1; i < argc; i++) {
			p.freq = atoi(argv[i]); r = ioctl(fd, TUNE, &p);
			usleep(200000); ioctl(fd, GETRSSI, &rssi);
			printf("tune %u rc=%d rssi=%d\n", p.freq, r, rssi);
		}
		r = ioctl(fd, POWERDOWN, &type); printf("powerdown rc=%d\n", r);
	}
	close(fd);
	return 0;
}
