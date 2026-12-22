#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <jni.h>
#include <linux/capability.h>
#include <poll.h>
#include <stdlib.h>
#include <sched.h>
#include <signal.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

static void readonly_bind(const char *source, const char *target, int error) {
    if (mount(source, target, NULL, MS_BIND, NULL) ||
        mount(NULL, target, NULL, MS_BIND | MS_REMOUNT | MS_RDONLY | MS_NOSUID | MS_NOEXEC | MS_NODEV, NULL))
        _exit(error);
}

#define LINKS 5

static void launch(const char *root, int control, int preview, const char *model, int gpu,
                   char *const *link, pid_t parent) {
    if (prctl(PR_SET_PDEATHSIG, SIGKILL) || getppid() != parent) _exit(30);
    int check = control < 0;
    int nullfd = open("/dev/null", O_RDWR);
    int a = fcntl(check ? nullfd : control, F_DUPFD_CLOEXEC, 10);
    int b = fcntl(check ? nullfd : preview, F_DUPFD_CLOEXEC, 10);
    int c = gpu < 0 ? -1 : fcntl(gpu, F_DUPFD_CLOEXEC, 10);
    int sink = fcntl(nullfd, F_DUPFD_CLOEXEC, 10);
    if (a < 0 || b < 0 || sink < 0 || (gpu >= 0 && c < 0)) _exit(31);
    for (int fd = 0; fd <= 4; fd++) {
        if (syscall(SYS_dup3, fd == 3 ? a : fd == 4 ? b : sink, fd, 0) < 0) _exit(31);
    }
    if (c >= 0 && syscall(SYS_dup3, c, 5, 0) < 0) _exit(31);
    if (syscall(SYS_close_range, c >= 0 ? 6 : 5, ~0U, 0)) _exit(31);
    if (unshare(CLONE_NEWNS) || mount(NULL, "/", NULL, MS_PRIVATE | MS_REC, NULL)) _exit(32);
    if (chdir(root)) _exit(33);
    readonly_bind("/proc", "proc", 34);
    readonly_bind("/sys", "sys", 35);
    if (mount("/dev/null", "dev/null", NULL, MS_BIND, NULL) ||
        mount("/dev/urandom", "dev/urandom", NULL, MS_BIND, NULL)) _exit(36);
    if (!check && mount("/dev/bus/usb", "dev/bus/usb", NULL, MS_BIND, NULL)) _exit(37);
    if (chroot(".") || chdir("/opt/af")) _exit(38);
    for (int cap = 0; cap <= CAP_LAST_CAP; cap++) {
        if (cap != CAP_DAC_OVERRIDE && prctl(PR_CAPBSET_DROP, cap, 0, 0, 0)) _exit(39);
    }
    if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0)) _exit(39);
    char *args[] = {"af_assist", check ? "--self-test" : gpu >= 0 ? "--mobile-gpu" : "--mobile",
                    (char *)model, NULL};
    char *env[4 + LINKS + 1] = {"LD_LIBRARY_PATH=/opt/af:/opt/af/CrAdapter:/lib",
                               "HOME=/tmp", "TMPDIR=/tmp", "LANG=C"};
    for (int i = 0; i < LINKS && link[i]; i++) env[4 + i] = link[i];
    execve("/opt/af/af_assist", args, env);
    _exit(errno == EACCES ? 40 : 41);
}

JNIEXPORT jint JNICALL Java_app_alphafocus_RootService_enter(
        JNIEnv *env, jclass cls, jstring dir, jint control, jint preview, jstring model, jint gpu,
        jobjectArray links) {
    (void)cls;
    if (getuid() || geteuid()) return 30;
    char *link[LINKS + 1] = {0};
    jsize count = links ? (*env)->GetArrayLength(env, links) : 0;
    if (count > LINKS) return 30;
    for (jsize i = 0; i < count; i++) {
        jstring item = (jstring)(*env)->GetObjectArrayElement(env, links, i);
        const char *text = item ? (*env)->GetStringUTFChars(env, item, NULL) : NULL;
        if (text && !strncmp(text, "AF_", 3) && strchr(text, '=') && strlen(text) < 4096) link[i] = strdup(text);
        if (text) (*env)->ReleaseStringUTFChars(env, item, text);
        if (item) (*env)->DeleteLocalRef(env, item);
        if (!link[i]) {
            for (jsize j = 0; j < i; j++) free(link[j]);
            return 30;
        }
    }
    const char *path = (*env)->GetStringUTFChars(env, dir, NULL);
    if (!path) {
        for (jsize i = 0; i < count; i++) free(link[i]);
        return 30;
    }
    const char *id = (*env)->GetStringUTFChars(env, model, NULL);
    if (!id) {
        (*env)->ReleaseStringUTFChars(env, dir, path);
        for (jsize i = 0; i < count; i++) free(link[i]);
        return 30;
    }
    pid_t parent = getpid();
    pid_t pid = fork();
    if (!pid) launch(path, control, preview, id, gpu, link, parent);
    for (jsize i = 0; i < count; i++) {
        memset(link[i], 0, strlen(link[i]));
        free(link[i]);
    }
    (*env)->ReleaseStringUTFChars(env, model, id);
    (*env)->ReleaseStringUTFChars(env, dir, path);
    if (pid < 0) return 30;
    int remaining = control < 0 ? 200 : -1;
    int status;
    for (;;) {
        pid_t result = waitpid(pid, &status, WNOHANG);
        if (result == pid) return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
        if (result < 0 && errno != EINTR) return 42;
        if (!remaining) {
            kill(pid, SIGKILL);
            while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
            return 43;
        }
        if (remaining > 0) {
            --remaining;
            usleep(100000);
        } else {
            struct pollfd p = {.fd = control, .events = POLLRDHUP};
            if (poll(&p, 1, 100) > 0) remaining = 35;
        }
    }
}
