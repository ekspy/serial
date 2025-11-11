// Define extensões POSIX necessárias para posix_openpt e ptsname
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

// Tamanho máximo do buffer para leitura/escrita
#define MAX_BUF 8192

// Configura porta serial com modo raw, 115200 baud, 8N1, sem controle de fluxo
int setupSerial(const char *port) {
    // Abre porta serial para leitura e escrita, sem controle de terminal
    int fd = open(port, O_RDWR | O_NOCTTY | O_SYNC);
    if (fd < 0) {
        perror(port);
        return -1;
    }

    // Estrutura para configurações do terminal
    struct termios tty = {0};
    tcgetattr(fd, &tty);
    // Define velocidade de entrada e saída
    cfsetispeed(&tty, B115200);
    cfsetospeed(&tty, B115200);
    // Configura 8 bits por byte
    tty.c_cflag = (tty.c_cflag & ~CSIZE) | CS8;
    // Ignora controle de modem e habilita leitura
    tty.c_cflag |= CLOCAL | CREAD;
    // Sem paridade
    tty.c_cflag &= ~PARENB;
    // 1 bit de parada
    tty.c_cflag &= ~CSTOPB;
    // Desabilita modo canônico, eco, sinais e processamento de entrada
    tty.c_lflag &= ~(ICANON | ECHO | ECHOE | ISIG);
    // Desabilita pós-processamento de saída (ex: \n → \r\n)
    tty.c_oflag &= ~OPOST;
    // Desabilita controle de fluxo por software
    tty.c_iflag &= ~(IXON | IXOFF | IXANY);
    // Aplica configurações imediatamente
    tcsetattr(fd, TCSANOW, &tty);
    return fd;
}

// Cria par PTY e inicia shell bash como processo filho
int criarPty(int *masterFd, pid_t *childPid) {
    // Abre descritor master do pseudoterminal
    int master = posix_openpt(O_RDWR | O_NOCTTY);
    if (master < 0) return -1;

    // Libera acesso ao slave e desbloqueia PTY
    if (grantpt(master) < 0 || unlockpt(master) < 0) {
        close(master);
        return -1;
    }

    // Obtém nome do dispositivo slave (ex: /dev/pts/12)
    char *slaveName = ptsname(master);
    if (!slaveName) {
        close(master);
        return -1;
    }

    // Cria processo filho
    pid_t pid = fork();
    if (pid < 0) {
        close(master);
        return -1;
    }

    // Processo filho: configura ambiente como terminal
    if (pid == 0) {
        // Fecha master (não necessário no filho)
        close(master);
        // Abre slave para leitura/escrita
        int slave = open(slaveName, O_RDWR);
        if (slave < 0) _exit(1);

        // Redireciona stdin, stdout, stderr para o slave
        dup2(slave, 0);
        dup2(slave, 1);
        dup2(slave, 2);
        if (slave > 2) close(slave);

        // Cria nova sessão e define como terminal de controle
        setsid();
        ioctl(0, TIOCSCTTY, 1);

        // Define variáveis de ambiente para o terminal
        putenv("TERM=xterm-256color");
        putenv("PS1=[CLIENTE] \\u@\\h:\\w\\$ ");

        // Executa bash com configurações personalizadas
        execlp("bash", "bash", "-c", "stty -echo -echonl; "
                                    "export PS1='[CLIENTE] \\u@\\h:\\w\\$ '; "
                                    "exec bash --norc --noprofile -i",
        NULL);
        _exit(1);
    }

    // Processo pai: retorna master e PID do filho
    *masterFd = master;
    *childPid = pid;
    return 0;
}

// Modo servidor: encaminha dados entre serial e PTY
void serverMode(int serialFd) {
    int ptyMaster;
    pid_t shellPid;

    // Cria PTY e inicia shell
    if (criarPty(&ptyMaster, &shellPid) < 0) {
        perror("create_pty");
        exit(1);
    }

    // Exibe PID do shell remoto
    printf("[SERVER] Shell remoto ativo (PID %d)\n", shellPid);

    // Buffer para transferência de dados
    char buf[MAX_BUF];
    fd_set set;
    // Maior descritor + 1 para select()
    int maxfd = serialFd > ptyMaster ? serialFd + 1 : ptyMaster + 1;

    // Loop principal do servidor
    while (1) {
        // Zera conjunto de descritores
        FD_ZERO(&set);
        // Monitora serial e PTY master
        FD_SET(serialFd, &set);
        FD_SET(ptyMaster, &set);

        // Aguarda atividade em qualquer descritor
        if (select(maxfd, &set, NULL, NULL, NULL) < 0) {
            if (errno == EINTR) continue;
            break;
        }

        // Dados recebidos da serial → escreve no PTY
        if (FD_ISSET(serialFd, &set)) {
            int n = read(serialFd, buf, sizeof(buf));
            if (n <= 0) break;
            write(ptyMaster, buf, n);
        }

        // Dados do PTY (saída do shell) → envia pela serial
        if (FD_ISSET(ptyMaster, &set)) {
            int n = read(ptyMaster, buf, sizeof(buf));
            if (n <= 0) break;
            write(serialFd, buf, n);
        }
    }

    // Fecha descritores e encerra shell
    close(ptyMaster);
    close(serialFd);
    kill(shellPid, SIGTERM);
    waitpid(shellPid, NULL, 0);
}

// Modo cliente: encaminha entrada do usuário e saída do servidor
void clientMode(int serialFd) {
    struct termios old, raw;
    // Salva configurações originais do terminal
    tcgetattr(STDIN_FILENO, &old);
    raw = old;
    // Restaura modo canônico com eco e sinais
    raw.c_lflag |= (ICANON | ECHO | ISIG);
    // Converte \r em \n na entrada
    raw.c_iflag |= ICRNL;
    // Converte \n em \r\n na saída
    raw.c_oflag |= ONLCR;
    // Aplica modo canônico
    tcsetattr(STDIN_FILENO, TCSANOW, &raw);

    // Exibe cabeçalho colorido
    printf("\033[1;36m Shell Remoto via Serial \033[0m\n");

    // Buffer para dados
    char buf[MAX_BUF];
    fd_set set;
    // Maior descritor + 1
    int maxfd = serialFd > STDIN_FILENO ? serialFd + 1 : STDIN_FILENO + 1;

    // Loop principal do cliente
    while (1) {
        FD_ZERO(&set);
        // Monitora entrada do usuário e serial
        FD_SET(STDIN_FILENO, &set);
        FD_SET(serialFd, &set);

        // Aguarda evento ou continua em caso de erro temporário
        if (select(maxfd, &set, NULL, NULL, NULL) <= 0) continue;

        // Entrada do usuário → envia para serial
        if (FD_ISSET(STDIN_FILENO, &set)) {
            int n = read(STDIN_FILENO, buf, sizeof(buf));
            if (n <= 0) break;
            write(serialFd, buf, n);
        }

        // Dados da serial → exibe na tela
        if (FD_ISSET(serialFd, &set)) {
            int n = read(serialFd, buf, sizeof(buf));
            if (n <= 0) {
                printf("\n[Servidor desconectado]\n");
                break;
            }
            write(STDOUT_FILENO, buf, n);
        }
    }

    // Restaura terminal original
    tcsetattr(STDIN_FILENO, TCSANOW, &old);
    close(serialFd);
}

// Função principal: determina modo (cliente/servidor) e inicia
int main(int argc, char **argv) {
    // Verifica argumentos
    if (argc < 2) {
        fprintf(stderr, "Uso: %s <porta> [server]\n", basename(argv[0]));
        fprintf(stderr, "  Cliente: %s /dev/pts/x\n", basename(argv[0]));
        fprintf(stderr, "  Servidor: %s /dev/pts/y server\n", basename(argv[0]));
        return 1;
    }

    // Configura porta serial
    int fd = setupSerial(argv[1]);
    if (fd < 0) return 1;

    // Executa como servidor se "server" for passado
    if (argc > 2 && strcmp(argv[2], "server") == 0) {
        serverMode(fd);
    } else {
        clientMode(fd);
    }

    return 0;
}
