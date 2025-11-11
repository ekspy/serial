
- What is the purpose of: `#define _XOPEN_SOURCE 600` and `#define _DEFAULT_SOURCE`?
- What is the purpose of: `#include <libgen.h>`?
- What is the purpose of: `#include <sys/select.h>`?
- Why do we have to define a buffer MAX_BUF?

- What does `setupSerial` do?
- What purporse does `struct termios tty = {0}` serve?
- What does `tcgetattr(fd, &tty)` do?
- What does `cfsetispeed(&tty, B115200)` do?
- What does `cfsetospeed(&tty, B115200)` do?
- What are the flags in `tty.c_cflag`?
- What does `tcsetattr(fd, TCSANOW, &tty)` do?

- What does `createPty` do?
- What does `grantpt` do?
- What does `unlockpt` do?
- What does `ptsname` do?
- What does `_exit` do?
- What does `dup2` do?
- What does `setsid` do?
- What does `ioctl` do?
- What does `TIOCSCTTY` do?
- What does `putenv` do? And what is the purpose of `TERM=xterm-256color`?
- What does `execlp` do?

- What does `serverMode` do?
- What does the while loop in `serverMode` do?

- What does `clientMode` do?
- What is the purpose of `struct termios old, raw`?
- What is the purpose of `fd_set set`?
- What does the maxfd variable do?
- What does `select` do?
- What does the while loop in `clientMode` do?

- Why do we have to call `tcsetattr` twice?
- Why do we use fprintf instead of printf?


- Does the program send the content to the server through a serial connection and the server interpretates that sending it back?
- How does the program avoid error scenarios?
- Does the progrma have a security vulnerability?
- Does the program have a memory leak?
- Does the program fullfill the requirements?


Olá professor, espero que estejado tudo ótimo contigo! Peço perdão pelo incômodo, mas como estou com uma margem mínima de manobra, gostaria de conferir com você acerca do trabalho prático deste quarto bimestre.

Realizei o seguinte:

1. Criei um programa que cria um par PTY (master/slave) e um processo filho, para interpretar os comandos no servidor.
2. O servidor envia os comandos para o dispositivo pty e recebe a saída do bash.
3. A comunicação entre o cliente e o servidor é feita através do dispositivo serial virtual (com auxílio do null modem, como pedido) em RAW mode, já que certos comandos deixam de funcionar se não for assim.
4. Utilizei um buffer de 8192 bytes como tamanho máximo de entrada e saída dos terminais.
5. Para diferenciar entre o cliente e o servidor, o usuário passa o argumento "server" quando executa o programa.
6. A lógica é a seguinte:

Usuário → digita comando → [clientMode] → write(serial)
Servidor → [serverMode] → recebe → write(pty) → bash executa → saída → read(pty) → write(serial)
Cliente → recebe → write(STDOUT) → resultado é mostrado para o usuário

Em anexo deixei um vídeo de 20 segundos demonstrando o funcionamento, e o código em si, caso queira dar uma olhada.

Como estou no Archlinux, ainda não tenho certeza se o programa executará sem problemas no Ubuntu (por isso já estou enviando provas, no pior caso), pretendo testar antes de nossa aula se possível.

O que eu gostaria de saber é se o funcionamento está conforme o pedido ou se há algo que eu precise modificar. Existe algum comando em particular que você vai exigir que seja testado?

Enfim, novamente perdão pelo incômodo professor, agradeço desde já pela atenção!

At.te.,
Enzo Serenato.

