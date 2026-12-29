// See usb.h.

#define _GNU_SOURCE
#include "usb.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/usbdevice_fs.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#define DEVICES "/sys/bus/usb/devices"
#define VENDOR 0x17CC
#define READS 32                             /* reads that wait at the same time, so that no report is missed */
#define READ_SIZE 64                         /* the longest report is 51 bytes */
#define READ_MAX 1024
#define WRITE_MS 5000
#define ERRORS_MS 1000                       /* a keyboard whose reads fail for this long counts as gone. */
#define ERROR_GAP_MS 300                     /* after a pause of this length, count anew */
#define ERROR_REST_MS 20                     /* after every round of failed reads */

static const struct keyboard_model models[] = {
    {0x1620, 61, "S61", "KOMPLETE KONTROL S61 MK2"},
    {0x1610, 49, "S49", "KOMPLETE KONTROL S49 MK2"},
};
const struct keyboard_model *volatile keyboard_model = &models[0];

static int interface = -1;                   /* of the controls */
static unsigned char in, out;                /* its endpoints */
static int read_size = READ_SIZE;            /* at least one packet */
static struct usbdevfs_urb reads[READS];
static unsigned char read_data[READS][READ_MAX];
static int waiting;                          /* how many of them the system has */
static long long first_error, last_error;    /* since the last good report, or 0 */

// A number from one of the device's files, or -1.
static int number_of(const char *folder, const char *name, int base) {
    static const char digits[] = "0123456789abcdef";
    char path[400], text[32] = "";
    snprintf(path, sizeof path, DEVICES "/%s/%s", folder, name);
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    const char *c = fgets(text, sizeof text, f), *digit;
    fclose(f);
    int number = -1;
    for (; c && *c && (digit = strchr(digits, *c)) != NULL && digit - digits < base; c++)
        number = (number < 0 ? 0 : number * base) + (int)(digit - digits);
    return number;
}

static const struct keyboard_model *model_of(const char *folder) {
    if (number_of(folder, "idVendor", 16) != VENDOR) return NULL;
    int product = number_of(folder, "idProduct", 16);
    for (size_t i = 0; i < sizeof models / sizeof models[0]; i++) if (models[i].product == product) return &models[i];
    return NULL;
}

int usb_open(char *path, size_t n) {
    path[0] = 0;
    DIR *d = opendir(DEVICES);
    if (!d) return -1;
    struct dirent *e;
    int fd = -1, error = ENODEV;
    while (fd < 0 && (e = readdir(d)) != NULL) {
        const struct keyboard_model *model = model_of(e->d_name);
        if (!model) continue;
        int bus = number_of(e->d_name, "busnum", 10), device = number_of(e->d_name, "devnum", 10);
        if (bus < 0 || device < 0) continue;                             // unplugged at this moment
        snprintf(path, n, "/dev/bus/usb/%03d/%03d", bus, device);
        fd = open(path, O_RDWR | O_CLOEXEC);
        error = errno;
        if (fd >= 0) keyboard_model = model;
    }
    closedir(d);
    errno = error;
    return fd;
}

// Find the HID interface and its two interrupt endpoints in the device's descriptors.
static int find_controls(const unsigned char *d, size_t length) {
    int hid = -1;
    interface = -1;
    in = out = 0;
    for (size_t i = 0; i + 2 <= length && d[i] >= 2 && i + d[i] <= length; i += d[i]) {
        if (d[i + 1] == 4 && d[i] >= 9) {                                // an interface: class 3 is HID
            hid = d[i + 5] == 3 && d[i + 3] == 0 ? d[i + 2] : -1;
            in = out = 0;
        }
        if (d[i + 1] != 5 || d[i] < 7 || hid < 0 || (d[i + 3] & 3) != 3) continue;
        if (d[i + 2] & 0x80) {
            int packet = (d[i + 4] | d[i + 5] << 8) & 0x7FF;
            in = d[i + 2];
            read_size = packet > READ_SIZE ? packet : READ_SIZE;
        } else {
            out = d[i + 2];
        }
        if (in && out && read_size <= READ_MAX) {
            interface = hid;
            return 1;
        }
    }
    return 0;
}

static int start_read(int fd, struct usbdevfs_urb *request) {
    int i = (int)(request - reads);
    memset(request, 0, sizeof *request);
    request->type = USBDEVFS_URB_TYPE_INTERRUPT;
    request->endpoint = in;
    request->buffer = read_data[i];
    request->buffer_length = read_size;
    if (ioctl(fd, USBDEVFS_SUBMITURB, request) != 0) return -1;
    waiting++;
    return 0;
}

// Whether the reads have failed for too long. A bad cable or interference passes.
static int fails_for_good(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    long long now = t.tv_sec * 1000LL + t.tv_nsec / 1000000 + 1;
    if (first_error == 0 || now - last_error > ERROR_GAP_MS) first_error = now;
    last_error = now;
    return now - first_error > ERRORS_MS;
}

void keyboard_release(int fd) {
    unsigned number = (unsigned)interface;
    struct usbdevfs_ioctl connect = {.ifno = interface, .ioctl_code = USBDEVFS_CONNECT};
    ioctl(fd, USBDEVFS_RELEASEINTERFACE, &number);
    ioctl(fd, USBDEVFS_IOCTL, &connect);
}

void keyboard_close(int fd) {
    keyboard_release(fd);
    close(fd);
}

// Take the controls from the system's own driver. Another program that uses them keeps them.
static int claim(int fd) {
    static unsigned char descriptors[4096];
    ssize_t length = read(fd, descriptors, sizeof descriptors);
    if (length < 0) return -1;
    if (!find_controls(descriptors, (size_t)length)) {
        errno = ENXIO;
        return -1;
    }
    struct usbdevfs_disconnect_claim wanted = {
        .interface = (unsigned)interface, .flags = USBDEVFS_DISCONNECT_CLAIM_EXCEPT_DRIVER, .driver = "usbfs"};
    if (ioctl(fd, USBDEVFS_DISCONNECT_CLAIM, &wanted) != 0) return -1;
    waiting = 0;
    first_error = 0;
    for (int i = 0; i < READS; i++) {
        if (start_read(fd, &reads[i]) == 0) continue;
        int error = errno;
        keyboard_release(fd);
        errno = error;
        return -1;
    }
    return 0;
}

int keyboard_open(char *path, size_t n) {
    int fd = usb_open(path, n);
    if (fd < 0 || claim(fd) == 0) return fd;
    int error = errno;
    close(fd);
    errno = error;
    return -1;
}

ssize_t keyboard_read(int fd, void *data, size_t size) {
    struct usbdevfs_urb *done = NULL;
    if (ioctl(fd, USBDEVFS_REAPURBNDELAY, &done) != 0) return -1;
    static unsigned failed;
    waiting--;
    int status = done->status, length = done->actual_length;
    if (status == 0) {
        first_error = 0;
        if ((size_t)length > size) length = (int)size;
        memcpy(data, done->buffer, (size_t)length);
    } else {
        if (status == -ENODEV || status == -ESHUTDOWN || status == -ENOENT || fails_for_good()) {
            errno = -status;
            return -1;
        }
        unsigned endpoint = in;
        if (status == -EPIPE) ioctl(fd, USBDEVFS_CLEAR_HALT, &endpoint);
        if (++failed % READS == 0) usleep(ERROR_REST_MS * 1000);
    }
    if (start_read(fd, done) != 0 && waiting == 0) return -1;            // the others go on without it
    if (status == 0) return length;
    errno = EAGAIN;
    return -1;
}

ssize_t keyboard_write(int fd, const void *data, size_t size) {
    struct usbdevfs_bulktransfer report = {                              // for interrupt endpoints too
        .ep = out, .len = (unsigned)size, .timeout = WRITE_MS, .data = (void *)(size_t)data};
    int sent = ioctl(fd, USBDEVFS_BULK, &report);
    if (sent < 0 && errno == EPIPE) {
        unsigned endpoint = out;
        ioctl(fd, USBDEVFS_CLEAR_HALT, &endpoint);
        errno = EPIPE;
    }
    return sent;
}
