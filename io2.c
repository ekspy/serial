#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <termios.h>
#include <string.h>
#include <sys/select.h>

int main(int argc, char **argv) {
    int fd, kbd = fileno(stdin);
    char *portname = "/dev/ttyS0";
    struct termios old_kbd, tty;

    if (argc > 1 && *argv[1] == '/') portname = argv[1];

    /* ---------- Open and configure serial port (raw) ---------- */
    fd = open(portname, O_RDWR | O_NOCTTY | O_NDELAY);
    if (fd == -1) {
        perror(portname);
        return 1;
    }

    tcgetattr(fd, &tty);
    tty.c_iflag &= ~(IGNBRK|BRKINT|PARMRK|ISTRIP|INLCR|IGNCR|ICRNL|IXON);
    tty.c_oflag &= ~OPOST;
    tty.c_lflag &= ~(ECHO|ECHONL|ICANON|ISIG|IEXTEN);
    tty.c_cflag &= ~(CSIZE|PARENB);
    tty.c_cflag |= CS8;
    cfsetispeed(&tty, B9600);
    cfsetospeed(&tty, B9600);
    tcsetattr(fd, TCSANOW, &tty);
    fcntl(fd, F_SETFL, FNDELAY);

    /* ---------- Save and set keyboard to COOKED (canonical + echo) ---------- */
    tcgetattr(kbd, &old_kbd);
    struct termios cooked = old_kbd;
    cooked.c_lflag |= (ICANON | ECHO);   // line buffering + local echo
    cooked.c_iflag |= (ICRNL);           // convert CR to NL on input (nice for Enter)
    cooked.c_oflag |= (ONLCR);           // convert NL to CR-NL on output (optional)
    tcsetattr(kbd, TCSANOW, &cooked);

    printf("\nSerial terminal on %s – type lines, Ctrl+X to quit\n", portname);

    char line[256];
    char ch;
    fd_set rset;

    while (1) {
        FD_ZERO(&rset);
        FD_SET(fd,  &rset);
        FD_SET(kbd, &rset);

        struct timeval tv = { .tv_sec = 5, .tv_usec = 0 };
        int n = select(FD_SETSIZE, &rset, NULL, NULL, &tv);
        if (n < 0) { perror("select"); break; }

        /* ---- Data coming from the remote side ---- */
        if (FD_ISSET(fd, &rset)) {
            while (read(fd, &ch, 1) == 1) {
                write(STDOUT_FILENO, &ch, 1);   // print remote data
                if (ch == '\r') write(STDOUT_FILENO, "\n", 1);
            }
        }

        /* ---- A full line ready from local keyboard (Enter pressed) ---- */
        if (FD_ISSET(kbd, &rset)) {
            if (fgets(line, sizeof(line), stdin)) {
                // Exit on Ctrl+X
                if (line[0] == 0x18) {          // ^X
                    break;
                }
                // Send the whole line (including the newline)
                write(fd, line, strlen(line));
            }
        }
    }

    /* ---------- Cleanup ---------- */
    close(fd);
    tcsetattr(kbd, TCSANOW, &old_kbd);   // restore original terminal
    putchar('\n');
    return 0;
}
