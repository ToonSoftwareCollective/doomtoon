/*
 * doomsnd: Doom's sound on a Toon 2, which has no sound card. Reads what SDL
 * writes to a pipe (16 bit stereo, 16 kHz) and hands it to the co-processor
 * that drives the buzzer, the way ReToon's toon-sound does (same mailbox,
 * same lock).
 *
 *   doomsnd PIPE VOLUME(0..100)
 */
#define _GNU_SOURCE
#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <sys/file.h>
#include <sys/prctl.h>
#include <sys/mman.h>
#include <unistd.h>

#define M4_A9ADDR 0x00800000
#define M4_MAPLEN 0x2000
#define M4_MAGIC 0xB007C0DEu
#define MAGIC 0x00
#define FW 0x04
#define SND_WR 0xb4
#define SND_RD 0xb8
#define SND_RATE 0xc0
#define RING_OFF 0x400
#define RING 4096u
#define RATE 16000
#define AHEAD 1024u		/* samples waiting in the ring: 64 ms */
#define QUIET (RATE / 4)	/* after this much silence the buzzer rests */
#define RAMP 256

static volatile uint32_t *mb;
static volatile uint8_t *ring;
static uint32_t wr;
static volatile sig_atomic_t stop;
static void on_signal(int s) { (void)s; stop = 1; }

static void put(uint8_t v)
{
	int tries = 0;

	while (wr - mb[SND_RD / 4] >= AHEAD) {
		mb[SND_WR / 4] = wr;
		usleep(5000);
		if (++tries > 200)	/* a second without progress */
			exit(1);
	}
	ring[wr % RING] = v;
	wr++;
}

int main(int argc, char **argv)
{
	int fd, lock, volume, level = 0, silent = QUIET;
	int16_t buf[512];
	void *p;

	if (argc != 3)
		return 2;
	volume = atoi(argv[2]);
	if (volume < 0) volume = 0;
	if (volume > 100) volume = 100;
	struct sigaction sa = { .sa_handler = on_signal };	/* no SA_RESTART: it ends the read */
	sigaction(SIGTERM, &sa, NULL);
	sigaction(SIGINT, &sa, NULL);
	prctl(PR_SET_PDEATHSIG, SIGTERM);	/* not without doom.sh: this holds the sound lock */
	fd = open(argv[1], O_RDWR | O_CLOEXEC);	/* also writing: never at its end */
	if (fd < 0) { perror(argv[1]); return 1; }
	fcntl(fd, F_SETPIPE_SZ, 4096);
	lock = open("/run/toon/sound.lock", O_RDWR | O_CREAT | O_CLOEXEC, 0644);
	if (lock >= 0) flock(lock, LOCK_EX);
	int m = open("/dev/mem", O_RDWR | O_SYNC | O_CLOEXEC);
	p = m < 0 ? MAP_FAILED : mmap(NULL, M4_MAPLEN, PROT_READ | PROT_WRITE, MAP_SHARED, m, M4_A9ADDR);
	if (p == MAP_FAILED) { perror("doomsnd: /dev/mem"); return 1; }
	mb = p;
	if (mb[MAGIC / 4] != M4_MAGIC || mb[FW / 4] < 0x00020400u || mb[SND_RATE / 4] != RATE) {
		fprintf(stderr, "doomsnd: the co-processor does not run sound\n");
		return 1;
	}
	ring = (volatile uint8_t *)p + RING_OFF;
	wr = mb[SND_RD / 4];
	while (!stop) {
		struct pollfd in = { .fd = fd, .events = POLLIN };
		ssize_t n;
		int i, idle = 0;

		if (poll(&in, 1, 200) <= 0 || (n = read(fd, buf, sizeof(buf))) <= 0)
			continue;
		for (i = 0; i + 1 < n / 2; i += 2) {
			int v = (buf[i] + buf[i + 1]) / 2 * volume / 100;

			silent = v ? 0 : silent + (silent < QUIET);
			/* the buzzer rests at 0: go to and from the middle slowly */
			if (silent < QUIET) { if (level < RAMP) level++; }
			else if (level) level--;
			if (level) put((uint8_t)(level * (128 + v / 258) / RAMP));
			else idle++;
		}
		mb[SND_WR / 4] = wr;
		if (idle)	/* nothing to wait for: keep the time ourselves */
			usleep(idle * (1000000 / RATE));
	}
	while (level) put((uint8_t)(--level * 128 / RAMP));
	mb[SND_WR / 4] = wr;
	return 0;
}
