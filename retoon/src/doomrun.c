/*
 * doomrun: runs a program on a Toon until it ends, or until a finger is held
 * on the screen for three seconds. Lists the input devices in the log.
 *
 *   doomrun program arguments...
 */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <linux/input.h>

#define HOLD_MS 3000
#define GAP_MS 250	/* the resistive panel lets go for a moment now and then */
#define MAX_DEV 32
#define BIT_SET(a, n) ((a)[(n) / 8] >> ((n) % 8) & 1)

static volatile sig_atomic_t stop;
static void on_signal(int sig) { (void)sig; stop = 1; }

static long long now_ms(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}

int main(int argc, char **argv)
{
	struct pollfd touch[4];
	int touches = 0, down = 0, status = 0, i;
	long long since = 0, released = 0, kill_at = 0;
	pid_t pid;

	if (argc < 2) {
		fprintf(stderr, "usage: doomrun program arguments...\n");
		return 2;
	}
	for (i = 0; i < MAX_DEV; i++) {
		unsigned char key[KEY_MAX / 8 + 1] = {0}, rel[REL_MAX / 8 + 1] = {0};
		char path[32], name[80] = "?";
		int fd, class = 0;

		snprintf(path, sizeof(path), "/dev/input/event%d", i);
		fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
		if (fd < 0)
			continue;
		ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(key)), key);
		ioctl(fd, EVIOCGBIT(EV_REL, sizeof(rel)), rel);
		ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name);
		if (BIT_SET(key, KEY_A) && BIT_SET(key, KEY_ENTER))
			class |= 2;	/* SDL_UDEV_DEVICE_KEYBOARD */
		if (BIT_SET(rel, REL_X) && BIT_SET(key, BTN_LEFT))
			class |= 1;	/* SDL_UDEV_DEVICE_MOUSE */
		printf("doomrun: %s: %s%s%s\n", path, name,
		       class & 2 ? " [keyboard]" : "", class & 1 ? " [mouse]" : "");
		/* the panel, not the touch pad of a game controller */
		if (strstr(name, "Touchscreen") && BIT_SET(key, BTN_TOUCH) && touches < 4) {
			touch[touches].fd = fd;
			touch[touches++].events = POLLIN;
		} else {
			close(fd);
		}
	}
	fflush(stdout);

	signal(SIGTERM, on_signal);
	signal(SIGINT, on_signal);
	signal(SIGHUP, SIG_IGN);
	/* no game without doom.sh: ReToon then takes the screen back */
	prctl(PR_SET_PDEATHSIG, SIGTERM);
	pid = fork();
	if (pid < 0) {
		perror("doomrun: fork");
		return 1;
	}
	if (pid == 0) {
		prctl(PR_SET_PDEATHSIG, SIGKILL);
		signal(SIGTERM, SIG_DFL);
		signal(SIGINT, SIG_DFL);
		signal(SIGPIPE, SIG_IGN);	/* without its sound program Doom goes on, silent */
		execv(argv[1], argv + 1);
		perror(argv[1]);
		_exit(127);
	}
	for (;;) {
		pid_t w = waitpid(pid, &status, WNOHANG);
		long long now;

		if (w == pid || (w < 0 && errno != EINTR))
			break;
		if (poll(touch, touches, 100) > 0) {
			int seen = 0;

			for (i = 0; i < touches; i++) {
				struct input_event ev;

				while (read(touch[i].fd, &ev, sizeof(ev)) == sizeof(ev)) {
					seen = 1;
					if (ev.type != EV_KEY || ev.code != BTN_TOUCH)
						continue;
					now = now_ms();
					if (ev.value && !down) {
						if (!since || now - released > GAP_MS)
							since = now;
						down = 1;
					} else if (!ev.value && down) {
						down = 0;
						released = now;
					}
				}
			}
			if (!seen)
				usleep(100000);	/* a device that went away */
		}
		now = now_ms();
		if (!kill_at && (stop || (down && now - since >= HOLD_MS))) {
			printf("doomrun: %s\n", stop ? "asked to stop" : "finger held on the screen, stopping");
			fflush(stdout);
			kill(pid, SIGTERM);
			kill_at = now + 3000;
		} else if (kill_at && now > kill_at) {
			kill(pid, SIGKILL);
			kill_at = now + 3000;
		}
	}
	if (WIFSIGNALED(status)) {
		printf("doomrun: ended by signal %d\n", WTERMSIG(status));
		return kill_at ? 0 : 128 + WTERMSIG(status);
	}
	printf("doomrun: ended with %d\n", WEXITSTATUS(status));
	return WEXITSTATUS(status);
}
