/* Faz o papel do jogo: carrega dinput8.dll, resolve os nomes e troca UDP consigo mesmo. */
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdio.h>
int main(void)
{
    WSADATA w; WSAStartup(0x202, &w);
    printf("dinput8 %s\n", LoadLibraryW(L"dinput8.dll") ? "ok" : "FALHOU"); Sleep(500);
    const char *N[] = {"gosredirector.ea.com", "GOSREDIRECTOR.ea.com", "localhost"};
    for (int i = 0; i < 3; i++) {
        struct hostent *h = gethostbyname(N[i]); struct in_addr a = {0}; if (h) memcpy(&a, h->h_addr_list[0], 4);
        printf("gethostbyname %s = %s\n", N[i], h ? inet_ntoa(a) : "erro");
        ADDRINFOA d = {0}, *r = 0; d.ai_family = AF_INET; int e = getaddrinfo(N[i], "42127", &d, &r);
        printf("getaddrinfo   %s = %s\n", N[i], e ? "erro" : inet_ntoa(((struct sockaddr_in *)r->ai_addr)->sin_addr));
    }
    ADDRINFOW d = {0}, *r = 0; d.ai_family = AF_INET; int e = GetAddrInfoW(L"gosredirector.ea.com", 0, &d, &r);
    printf("GetAddrInfoW = %s\n", e ? "erro" : inet_ntoa(((struct sockaddr_in *)r->ai_addr)->sin_addr));
    SOCKET s = socket(AF_INET, SOCK_DGRAM, 0); struct sockaddr_in a = {0}, de; int t = sizeof(a), td = sizeof(de); char b[64];
    a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(0x7F000001); bind(s, (void *)&a, t); getsockname(s, (void *)&a, &t);
    int ok = 0; for (int i = 0; i < 1000; i++) { sendto(s, "oi rivals", 9, 0, (void *)&a, t); if (recvfrom(s, b, 64, 0, (void *)&de, &td) == 9 && !memcmp(b, "oi rivals", 9)) ok++; }
    u_long nb = 1; ioctlsocket(s, FIONBIO, &nb); int v = recvfrom(s, b, 64, 0, (void *)&de, &td);
    printf("udp %d/1000 ; vazio = %d erro %d (esperado -1 e 10035)\n", ok, v, WSAGetLastError());
    /* por encomenda */
    ok = 0; WSAOVERLAPPED ov = {0}; ov.hEvent = WSACreateEvent();
    for (int i = 0; i < 200; i++) {
        WSABUF wb = {64, b}; DWORD g = 0, fl = 0; td = sizeof(de); WSAResetEvent(ov.hEvent); memset(b, 0, 64);
        int r = WSARecvFrom(s, &wb, 1, 0, &fl, (void *)&de, &td, &ov, 0); if (r && WSAGetLastError() != WSA_IO_PENDING) break;
        sendto(s, "encomenda", 9, 0, (void *)&a, t);
        if (WSAGetOverlappedResult(s, &ov, &g, TRUE, &fl) && g == 9 && !memcmp(b, "encomenda", 9)) ok++;
    }
    printf("por encomenda %d/200\n", ok);
    return 0;
}
