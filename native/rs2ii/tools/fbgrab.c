/* The page the screen shows, from the PC over ADB (D206): the M1 Plus's jzfb serves only the first of its two pages
 * through read(), and the display lease flips between them, so a plain copy of /dev/fb0 is the wrong page half the
 * time. This maps the framebuffer and writes the page at the pan offset, line by line, to OUT, with a one-line
 * header: "WIDTH HEIGHT BITS_PER_PIXEL LINE_BYTES YOFFSET".
 *
 *   fbgrab OUT        built for the X2000 with the Codescape toolchain (tools/adbd-m1plus.sh's flags) */
#include <fcntl.h>
#include <linux/fb.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

int main(int argc, char **argv) {
    if (argc != 2) {
        fputs("usage: fbgrab OUT\n", stderr);
        return 2;
    }
    int fd = open("/dev/fb0", O_RDONLY);
    struct fb_var_screeninfo v;
    struct fb_fix_screeninfo f;
    if (fd < 0 || ioctl(fd, FBIOGET_VSCREENINFO, &v) || ioctl(fd, FBIOGET_FSCREENINFO, &f)) {
        perror("fbgrab: /dev/fb0");
        return 1;
    }
    unsigned char *map = mmap(NULL, f.smem_len, PROT_READ, MAP_SHARED, fd, 0);
    if (map == MAP_FAILED) {
        perror("fbgrab: mmap");
        return 1;
    }
    FILE *out = fopen(argv[1], "wb");
    if (!out) {
        perror("fbgrab: out");
        return 1;
    }
    fprintf(out, "%u %u %u %u %u\n", v.xres, v.yres, v.bits_per_pixel, f.line_length, v.yoffset);
    for (unsigned y = 0; y < v.yres && (v.yoffset + y + 1) * f.line_length <= f.smem_len; y++)
        fwrite(map + (size_t)(v.yoffset + y) * f.line_length, 1, f.line_length, out);
    return fclose(out) ? 1 : 0;
}
