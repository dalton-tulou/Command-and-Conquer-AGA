#include "tcpserial.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

TcpSerialPort::TcpSerialPort(void)
    : Socket(-1)
    , ErrorText("")
{
}

TcpSerialPort::~TcpSerialPort(void)
{
    Close();
}

static int Wait_For_Client(int port)
{
    int listener = socket(AF_INET, SOCK_STREAM, 0);
    if (listener < 0) {
        return -1;
    }
    int on = 1;
    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons((unsigned short)port);
    if (bind(listener, (struct sockaddr*)&addr, sizeof(addr)) != 0 || listen(listener, 1) != 0) {
        close(listener);
        return -1;
    }
    struct pollfd pfd = {listener, POLLIN, 0};
    int s = -1;
    if (poll(&pfd, 1, 60000) > 0) {
        s = accept(listener, NULL, NULL);
    }
    close(listener);
    return s;
}

static int Connect_To(const char* host, int port)
{
    char service[16];
    snprintf(service, sizeof(service), "%d", port);
    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    /* The listening side may not be up yet: try for a minute. */
    for (int tries = 0; tries < 600; tries++) {
        struct addrinfo* res = NULL;
        if (getaddrinfo(host, service, &hints, &res) == 0) {
            int s = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
            if (s >= 0 && connect(s, res->ai_addr, res->ai_addrlen) == 0) {
                freeaddrinfo(res);
                return s;
            }
            if (s >= 0) {
                close(s);
            }
            freeaddrinfo(res);
        }
        usleep(100000);
    }
    return -1;
}

bool TcpSerialPort::Open(const char* spec)
{
    Close();
    if (strncmp(spec, "listen:", 7) == 0) {
        Socket = Wait_For_Client(atoi(spec + 7));
    } else if (strncmp(spec, "connect:", 8) == 0) {
        char host[128];
        snprintf(host, sizeof(host), "%s", spec + 8);
        char* colon = strrchr(host, ':');
        if (colon == NULL) {
            ErrorText = "VC_NULLMODEM_TCP: connect:<host>:<port>";
            return false;
        }
        *colon = '\0';
        Socket = Connect_To(host, atoi(colon + 1));
    } else {
        ErrorText = "VC_NULLMODEM_TCP: listen:<port> or connect:<host>:<port>";
        return false;
    }
    if (Socket < 0) {
        ErrorText = "No other side on the TCP line";
        return false;
    }
    int on = 1;
    setsockopt(Socket, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
#ifdef SO_NOSIGPIPE
    setsockopt(Socket, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));
#endif
    fcntl(Socket, F_SETFL, fcntl(Socket, F_GETFL) | O_NONBLOCK);
    return true;
}

void TcpSerialPort::Close(void)
{
    if (Socket >= 0) {
        close(Socket);
        Socket = -1;
    }
    Pending.clear();
}

void TcpSerialPort::Flush(void)
{
    while (Socket >= 0 && !Pending.empty()) {
        ssize_t n = send(Socket, &Pending[0], Pending.size(), 0);
        if (n <= 0) {
            break;
        }
        Pending.erase(Pending.begin(), Pending.begin() + n);
    }
}

int TcpSerialPort::Read(unsigned char* buf, int max)
{
    Flush();
    if (Socket < 0 || max <= 0) {
        return 0;
    }
    ssize_t n = recv(Socket, buf, max, 0);
    return n > 0 ? (int)n : 0;
}

int TcpSerialPort::Write(const unsigned char* buf, int len)
{
    if (Socket < 0) {
        return 0;
    }
    Pending.insert(Pending.end(), buf, buf + len);
    Flush();
    return len;
}
