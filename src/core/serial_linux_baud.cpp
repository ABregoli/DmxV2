// Linux: velocità non standard (250000) tramite termios2 / BOTHER.
// File separato perché <asm/termbits.h> va in conflitto con <termios.h>.
#ifdef __linux__
#include <asm/termbits.h>
#include <asm/ioctls.h>

extern "C" int ioctl(int fd, unsigned long request, ...);

extern "C" int dmx_linux_set_custom_baud(int fd, int baud) {
    struct termios2 tio;
    if (ioctl(fd, TCGETS2, &tio) != 0) return -1;
    tio.c_cflag &= ~(CBAUD | (CBAUD << IBSHIFT));
    tio.c_cflag |= BOTHER | (BOTHER << IBSHIFT);
    tio.c_ispeed = (speed_t)baud;
    tio.c_ospeed = (speed_t)baud;
    return ioctl(fd, TCSETS2, &tio);
}
#endif
