#define _XOPEN_SOURCE 600
#define _DEFAULT_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <termios.h>
#include <sys/select.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <errno.h>
#include <libgen.h>

#define MAX_BUF 8192

// Variável global para armazenar as configurações originais do terminal
struct termios terminal_original;

// Função para restaurar o terminal ao seu estado original.
void restaurarTerminal(void) {
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &terminal_original);
}

int setupSerial(const char *port) {
    int fd = open(port, O_RDWR | O_NOCTTY | O_SYNC);
    if (fd < 0) {
        perror(port);
        return -1;
    }

    struct termios tty = {0};
    tcgetattr(fd, &tty);
    cfsetispeed(&tty, B115200);
    cfsetospeed(&tty, B115200);
    tty.c_cflag = (tty.c_cflag & ~CSIZE) | CS8;
    tty.c_cflag |= CLOCAL | CREAD;
    tty.c_cflag &= ~PARENB;
    tty.c_cflag &= ~CSTOPB;
    tty.c_lflag &= ~(ICANON | ECHO | ECHOE | ISIG);
    tty.c_oflag &= ~OPOST;
    tty.c_iflag &= ~(IXON | IXOFF | IXANY);
    tcsetattr(fd, TCSANOW, &tty);
    return fd;
}

int criarPty(int *masterFd, pid_t *childPid) {
    int master = posix_openpt(O_RDWR | O_NOCTTY);
    if (master < 0) return -1;

    if (grantpt(master) < 0 || unlockpt(master) < 0) {
        close(master);
        return -1;
    }

    char *slaveName = ptsname(master);
    if (!slaveName) {
        close(master);
        return -1;
    }

    pid_t pid = fork();
    if (pid < 0) {
        close(master);
        return -1;
    }

    if (pid == 0) {
        close(master);
        int slave = open(slaveName, O_RDWR);
        if (slave < 0) _exit(1);

        dup2(slave, 0); dup2(slave, 1); dup2(slave, 2);
        if (slave > 2) close(slave);

        setsid();
        ioctl(0, TIOCSCTTY, 1);

        const char *shell_cmd = "stty -echo -echonl; "
                                "export PS1='[CLIENTE] \\u@\\h:\\w\\$ '; "
                                "exec bash --norc --noprofile -i";

        execlp("bash", "bash", "-c", shell_cmd, NULL);
        _exit(1);
    }

    *masterFd = master;
    *childPid = pid;
    return 0;
}

void serverMode(int serialFd) {
    int ptyMaster;
    pid_t shellPid;

    if (criarPty(&ptyMaster, &shellPid) < 0) {
        perror("create_pty");
        exit(1);
    }

    printf("[SERVER] Shell remoto ativo (PID %d)\n", shellPid);

    char buf[MAX_BUF];
    fd_set set;
    int maxfd = serialFd > ptyMaster ? serialFd + 1 : ptyMaster + 1;

    while (1) {
        FD_ZERO(&set); FD_SET(serialFd, &set); FD_SET(ptyMaster, &set);

        if (select(maxfd, &set, NULL, NULL, NULL) < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (FD_ISSET(serialFd, &set)) {
            int n = read(serialFd, buf, sizeof(buf));
            if (n <= 0) break;
            write(ptyMaster, buf, n);
        }
        if (FD_ISSET(ptyMaster, &set)) {
            int n = read(ptyMaster, buf, sizeof(buf));
            if (n <= 0) break;
            write(serialFd, buf, n);
        }
    }
    close(ptyMaster); close(serialFd);
    kill(shellPid, SIGTERM);
    waitpid(shellPid, NULL, 0);
}

void clientMode(int serialFd) {
    tcgetattr(STDIN_FILENO, &terminal_original);
    atexit(restaurarTerminal);

    struct termios raw = terminal_original;

    // Coloca o terminal em modo "semi-raw":
    // ICANON: Desliga modo canônico para processar caractere por caractere.
    // ISIG:   Desliga a interpretação de sinais (Ctrl+C é enviado como dado).
    // A flag ECHO continua LIGADA para que o usuário veja o que digita.
    raw.c_lflag &= ~(ICANON | ISIG);

    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;

    tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);

    printf("\033[1;36m Shell Remoto via Serial \033[0m\n");

    char buf[MAX_BUF];
    fd_set set;
    int maxfd = serialFd > STDIN_FILENO ? serialFd + 1 : STDIN_FILENO + 1;

    while (1) {
        FD_ZERO(&set); FD_SET(STDIN_FILENO, &set); FD_SET(serialFd, &set);

        if (select(maxfd, &set, NULL, NULL, NULL) <= 0) continue;

        if (FD_ISSET(STDIN_FILENO, &set)) {
            int n = read(STDIN_FILENO, buf, sizeof(buf));
            if (n <= 0) break;
            write(serialFd, buf, n);
        }
        if (FD_ISSET(serialFd, &set)) {
            int n = read(serialFd, buf, sizeof(buf));
            if (n <= 0) {
                printf("\n[Servidor desconectado]\n");
                break;
            }
            write(STDOUT_FILENO, buf, n);
        }
    }
    close(serialFd);
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Uso: %s <porta> [server]\n", basename(argv[0]));
        fprintf(stderr, "  Cliente: %s /dev/pts/x\n", basename(argv[0]));
        fprintf(stderr, "  Servidor: %s /dev/pts/y server\n", basename(argv[0]));
        return 1;
    }

    int fd = setupSerial(argv[1]);
    if (fd < 0) return 1;

    if (argc > 2 && strcmp(argv[2], "server") == 0) {
        serverMode(fd);
    } else {
        clientMode(fd);
    }
    return 0;
}
