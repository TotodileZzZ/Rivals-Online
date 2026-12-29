/*
    Rivals-Online.asi - Need for Speed Rivals (PC, 64 bits, EA App)

    Leva o online do jogo para o nosso servidor sem mudar arquivo do jogo nem o hosts: quando o
    jogo pergunta o endereco de gosredirector.ea.com, respondemos o IP de server.txt (na mesma
    pasta do .asi). accounts.ea.com e o resto da EA continuam os verdadeiros. Sem server.txt,
    nada muda. Carregado pelo Ultimate ASI Loader (dinput8.dll). Registro em Rivals-Online.log.

    Com diag.txt na pasta, conta tambem os pacotes UDP trocados com os outros jogadores
    (so endereco, portas, tamanhos e os primeiros bytes).
*/
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define ALVO "gosredirector.ea.com"

static wchar_t g_pasta[MAX_PATH];
static char g_server[32];
static wchar_t g_serverw[32];

static void lg(const char *fmt, ...)
{
    char m[512]; wchar_t p[MAX_PATH + 32]; SYSTEMTIME t; DWORD w;
    int erro = WSAGetLastError();                               /* o jogo le o erro da rede depois de nos */
    GetLocalTime(&t);
    int n = snprintf(m, sizeof(m), "%02d:%02d:%02d.%03d ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list a; va_start(a, fmt); int k = vsnprintf(m + n, sizeof(m) - n - 2, fmt, a); va_end(a);
    if (k >= 0) {
        n = (int)strlen(m); m[n++] = '\r'; m[n++] = '\n';
        swprintf(p, sizeof(p) / sizeof(*p), L"%lsRivals-Online.log", g_pasta);
        HANDLE h = CreateFileW(p, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (h != INVALID_HANDLE_VALUE) { WriteFile(h, m, (DWORD)n, &w, NULL); CloseHandle(h); }
    }
    WSASetLastError(erro);
}

static int existe(const wchar_t *nome)
{
    wchar_t p[MAX_PATH + 32]; swprintf(p, sizeof(p) / sizeof(*p), L"%ls%ls", g_pasta, nome);
    return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES;
}

static int ler_server(void)
{
    wchar_t p[MAX_PATH + 32]; char t[64]; DWORD n = 0; unsigned a, b, c, d; char sobra;
    swprintf(p, sizeof(p) / sizeof(*p), L"%lsserver.txt", g_pasta);
    HANDLE h = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) { lg("sem server.txt: nada muda"); return 0; }
    ReadFile(h, t, sizeof(t) - 1, &n, NULL); CloseHandle(h); t[n] = 0;
    char *q = t;
    if (!memcmp(q, "\xEF\xBB\xBF", 3)) q += 3;                 /* o Bloco de Notas pode gravar esta marca */
    q += strspn(q, " \t\r\n"); q[strcspn(q, " \t\r\n")] = 0;   /* a porta depois do IP e so para os consoles */
    if (sscanf(q, "%u.%u.%u.%u%c", &a, &b, &c, &d, &sobra) != 4 || a > 255 || b > 255 || c > 255 || d > 255) {
        lg("server.txt invalido: escreva so o IP do servidor"); return 0;
    }
    snprintf(g_server, sizeof(g_server), "%u.%u.%u.%u", a, b, c, d);
    swprintf(g_serverw, sizeof(g_serverw) / sizeof(*g_serverw), L"%hs", g_server);
    return 1;
}

/* ---- desvio de uma funcao inteira: copia as primeiras instrucoes e pula para a nossa ---- */
static size_t tam_instrucao(const unsigned char *p)             /* so o que aparece no comeco de funcoes; 0 = nao sei */
{
    size_t i = 0;
    if ((p[i] & 0xF0) == 0x40) i++;                            /* REX */
    unsigned char o = p[i++];
    if (o >= 0x50 && o <= 0x57) return i;                      /* push */
    if (o != 0x89 && o != 0x8B && o != 0x8D && o != 0x81 && o != 0x83 && o != 0x33) return 0;
    unsigned char m = p[i++], mod = m >> 6, rm = m & 7;
    if (mod == 0 && rm == 5) return 0;                         /* relativo ao RIP: nao pode mudar de lugar */
    if (mod != 3 && rm == 4) { if (mod == 0 && (p[i] & 7) == 5) return 0; i++; }
    i += mod == 1 ? 1 : mod == 2 ? 4 : 0;
    return i + (o == 0x81 ? 4 : o == 0x83 ? 1 : 0);
}

static void poe_salto(unsigned char *d, const void *para)       /* jmp [rip+0] ; endereco (14 bytes) */
{
    static const unsigned char s[6] = {0xFF, 0x25, 0, 0, 0, 0};
    memcpy(d, s, 6); memcpy(d + 6, &para, 8);
}

static int desviar(const char *nome, void *nossa, void **original)
{
    unsigned char *f = (unsigned char *)GetProcAddress(GetModuleHandleW(L"ws2_32.dll"), nome), novo[14];
    size_t n = 0, k; DWORD velho;
    if (!f) { lg("%s nao existe", nome); return 0; }
    while (n < sizeof(novo)) { if (!(k = tam_instrucao(f + n))) { lg("%s comeca de um jeito que nao conheco", nome); return 0; } n += k; }
    unsigned char *t = VirtualAlloc(NULL, 64, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!t) return 0;
    memcpy(t, f, n); poe_salto(t + n, f + n);
    if (!VirtualProtect(t, 64, PAGE_EXECUTE_READ, &velho) || !VirtualProtect(f, sizeof(novo), PAGE_EXECUTE_READWRITE, &velho)) {
        lg("%s: o Windows nao deixou (%lu)", nome, GetLastError()); return 0;
    }
    *original = t;
    poe_salto(novo, nossa);
    *(volatile short *)f = (short)0xFEEB;                      /* quem chegar agora espera aqui (jmp $) */
    memcpy(f + 2, novo + 2, sizeof(novo) - 2);
    MemoryBarrier();
    *(volatile short *)f = *(short *)novo;
    VirtualProtect(f, sizeof(novo), velho, &velho);
    FlushInstructionCache(GetCurrentProcess(), f, sizeof(novo));
    return 1;
}

/* ---- nomes ---- */
static struct hostent *(WSAAPI *r_ghbn)(const char *);
static int (WSAAPI *r_gai)(const char *, const char *, const ADDRINFOA *, ADDRINFOA **);
static int (WSAAPI *r_gaiw)(const wchar_t *, const wchar_t *, const ADDRINFOW *, ADDRINFOW **);

static const char *troca(const char *n, const char *f)
{
    if (!n || _stricmp(n, ALVO)) return n;
    lg("%s -> %s (%s)", n, g_server, f);
    return g_server;
}
static struct hostent *WSAAPI n_ghbn(const char *n) { return r_ghbn(troca(n, "gethostbyname")); }
static int WSAAPI n_gai(const char *n, const char *s, const ADDRINFOA *h, ADDRINFOA **r) { return r_gai(troca(n, "getaddrinfo"), s, h, r); }
static int WSAAPI n_gaiw(const wchar_t *n, const wchar_t *s, const ADDRINFOW *h, ADDRINFOW **r)
{
    if (n && !_wcsicmp(n, L"" ALVO)) { lg("%s -> %s (GetAddrInfoW)", ALVO, g_server); n = g_serverw; }
    return r_gaiw(n, s, h, r);
}

/* ---- pacotes UDP com os outros jogadores (so com diag.txt) ---- */
static int (WSAAPI *r_sendto)(SOCKET, const char *, int, int, const struct sockaddr *, int);
static int (WSAAPI *r_recvfrom)(SOCKET, char *, int, int, struct sockaddr *, int *);
static struct { unsigned ip; unsigned short porta, local; unsigned enviados, recebidos, erros, ultimo_e, ultimo_r; DWORD aviso; } g_par[16];
static int g_pares;
static SRWLOCK g_trava = SRWLOCK_INIT;

static void anota(SOCKET s, const struct sockaddr *sa, const unsigned char *b, int n, int envio)
{
    const struct sockaddr_in *a = (const struct sockaddr_in *)sa;
    if (!a || a->sin_family != AF_INET) return;
    int erro = WSAGetLastError(), i; struct sockaddr_in l = {0}; int tl = sizeof(l);
    getsockname(s, (struct sockaddr *)&l, &tl);
    unsigned ip = ntohl(a->sin_addr.s_addr); unsigned short pr = ntohs(a->sin_port), lo = ntohs(l.sin_port);
    AcquireSRWLockExclusive(&g_trava);
    for (i = 0; i < g_pares; i++) if (g_par[i].ip == ip && g_par[i].porta == pr && g_par[i].local == lo) break;
    if (i == g_pares) {
        if (i == 16) { ReleaseSRWLockExclusive(&g_trava); WSASetLastError(erro); return; }
        memset(&g_par[i], 0, sizeof(g_par[i])); g_par[i].ip = ip; g_par[i].porta = pr; g_par[i].local = lo; g_par[i].aviso = GetTickCount(); g_pares++;
    }
    unsigned v = n < 0 ? 0 : envio ? ++g_par[i].enviados : ++g_par[i].recebidos;
    DWORD agora = GetTickCount();
    if (n < 0) g_par[i].erros++; else if (envio) g_par[i].ultimo_e = agora; else g_par[i].ultimo_r = agora;
    if (n >= 0 && v <= 6) {
        char h[49] = ""; for (int k = 0; k < n && k < 24; k++) snprintf(h + 2 * k, 3, "%02x", b[k]);
        lg("udp %s %u.%u.%u.%u:%u (local %u) #%u %d B %s", envio ? "->" : "<-", ip >> 24, ip >> 16 & 255, ip >> 8 & 255, ip & 255, pr, lo, v, n, h);
    } else if (n < 0 && g_par[i].erros <= 3) lg("udp %u.%u.%u.%u:%u erro %d", ip >> 24, ip >> 16 & 255, ip >> 8 & 255, ip & 255, pr, erro);
    if (agora - g_par[i].aviso >= 5000) {
        g_par[i].aviso = agora;
        lg("udp %u.%u.%u.%u:%u (local %u) total: enviados %u, recebidos %u, erros %u; sem receber ha %lu ms", ip >> 24, ip >> 16 & 255, ip >> 8 & 255, ip & 255,
           pr, lo, g_par[i].enviados, g_par[i].recebidos, g_par[i].erros, g_par[i].ultimo_r ? agora - g_par[i].ultimo_r : 0);
    }
    ReleaseSRWLockExclusive(&g_trava);
    WSASetLastError(erro);
}
/* pacotes inteiros, so dos outros jogadores: scripts\\pacotes.bin
   registro: u32 ms, u8 envio, u32 ip, u16 porta, u16 local, u16 tamanho, dados */
static HANDLE g_bin = INVALID_HANDLE_VALUE; static LONG g_bin_total;
static void grava_pacote(SOCKET s, const struct sockaddr *sa, const void *b, int n, int envio)
{
    const struct sockaddr_in *a = (const struct sockaddr_in *)sa;
    if (g_bin == INVALID_HANDLE_VALUE || !a || a->sin_family != AF_INET || n <= 0 || n > 1500 || g_bin_total > 30000000) return;
    char ip[INET_ADDRSTRLEN]; int erro = WSAGetLastError(); unsigned h = ntohl(a->sin_addr.s_addr);
    if (!inet_ntop(AF_INET, &a->sin_addr, ip, sizeof(ip)) || !strcmp(ip, g_server) || (h >> 24) >= 224) { WSASetLastError(erro); return; }
    struct sockaddr_in l = {0}; int tl = sizeof(l); getsockname(s, (struct sockaddr *)&l, &tl);
    unsigned char r[15 + 1500]; DWORD t = GetTickCount(), w; unsigned short pr = ntohs(a->sin_port), lo = ntohs(l.sin_port), k = (unsigned short)n;
    memcpy(r, &t, 4); r[4] = (unsigned char)envio; memcpy(r + 5, &h, 4); memcpy(r + 9, &pr, 2); memcpy(r + 11, &lo, 2); memcpy(r + 13, &k, 2); memcpy(r + 15, b, n);
    WriteFile(g_bin, r, 15 + n, &w, NULL); InterlockedExchangeAdd(&g_bin_total, 15 + n);
    WSASetLastError(erro);
}
static void viu(SOCKET s, const struct sockaddr *a, const void *b, int n, int envio)
{
    anota(s, a, (const unsigned char *)b, n, envio); grava_pacote(s, a, b, n, envio);
}

static int WSAAPI n_sendto(SOCKET s, const char *b, int n, int f, const struct sockaddr *a, int t)
{
    int r = r_sendto(s, b, n, f, a, t); viu(s, a, b, r, 1); return r;
}
static int WSAAPI n_recvfrom(SOCKET s, char *b, int n, int f, struct sockaddr *a, int *t)
{
    int r = r_recvfrom(s, b, n, f, a, t); if (r >= 0) viu(s, a, b, r, 0); return r;
}

/* O jogo pode receber "por encomenda" (overlapped): guardamos o pedido e olhamos quando ele fica pronto. */
static int (WSAAPI *r_wsarf)(SOCKET, LPWSABUF, DWORD, LPDWORD, LPDWORD, struct sockaddr *, LPINT, LPWSAOVERLAPPED, LPWSAOVERLAPPED_COMPLETION_ROUTINE);
static BOOL (WSAAPI *r_gor)(SOCKET, LPWSAOVERLAPPED, LPDWORD, BOOL, LPDWORD);
static struct { LPWSAOVERLAPPED ov; const void *b; const struct sockaddr *a; } g_ped[32];
static SRWLOCK g_tped = SRWLOCK_INIT;

static int WSAAPI n_wsarf(SOCKET s, LPWSABUF b, DWORD nb, LPDWORD lidos, LPDWORD fl, struct sockaddr *a, LPINT ta, LPWSAOVERLAPPED ov, LPWSAOVERLAPPED_COMPLETION_ROUTINE cr)
{
    static LONG vez;
    if (InterlockedIncrement(&vez) == 1) lg("o jogo recebe com WSARecvFrom (%s)", ov ? "por encomenda" : "direto");
    if (ov && b && nb) {
        int i, livre = -1;
        AcquireSRWLockExclusive(&g_tped);
        for (i = 0; i < 32 && g_ped[i].ov != ov; i++) if (livre < 0 && !g_ped[i].ov) livre = i;
        if (i == 32) i = livre;
        if (i >= 0) { g_ped[i].ov = ov; g_ped[i].b = b[0].buf; g_ped[i].a = a; }
        ReleaseSRWLockExclusive(&g_tped);
    }
    int r = r_wsarf(s, b, nb, lidos, fl, a, ta, ov, cr);
    if (!ov && !r && lidos && b && nb) viu(s, a, b[0].buf, (int)*lidos, 0);
    return r;
}
static BOOL WSAAPI n_gor(SOCKET s, LPWSAOVERLAPPED ov, LPDWORD n, BOOL espera, LPDWORD fl)
{
    BOOL r = r_gor(s, ov, n, espera, fl);
    if (r && n) {
        const void *b = NULL; const struct sockaddr *a = NULL;
        AcquireSRWLockExclusive(&g_tped);
        for (int i = 0; i < 32; i++) if (g_ped[i].ov == ov) { b = g_ped[i].b; a = g_ped[i].a; g_ped[i].ov = NULL; break; }
        ReleaseSRWLockExclusive(&g_tped);
        if (b) viu(s, a, b, (int)*n, 0);
    }
    return r;
}

/* ---- versao de rede: com versao.txt (so o numero), abre o jogo como se a pessoa tivesse posto
   "-Network.ProtocolVersion N" nas opcoes do EA App. Os consoles (1.03) usam 491487325 e o PC
   (1.4) 591487325; quem hospeda recusa numero diferente. ---- */
static char g_linha[4096];
static LPSTR WINAPI n_linha(void) { return g_linha; }

static void por_versao(void)
{
    wchar_t p[MAX_PATH + 32]; char t[32]; DWORD n = 0, velho; unsigned long v; char *fim;
    swprintf(p, sizeof(p) / sizeof(*p), L"%lsversao.txt", g_pasta);
    HANDLE h = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) { lg("sem versao.txt: versao de rede original do PC"); return; }
    ReadFile(h, t, sizeof(t) - 1, &n, NULL); CloseHandle(h); t[n] = 0;
    char *q = memcmp(t, "\xEF\xBB\xBF", 3) ? t : t + 3;
    v = strtoul(q, &fim, 10);
    if (fim == q || !v) { lg("versao.txt invalido: escreva so o numero"); return; }
    const char *atual = GetCommandLineA();
    if (strstr(atual, "Network.ProtocolVersion")) { lg("versao de rede ja veio nas opcoes do EA App"); return; }
    if (snprintf(g_linha, sizeof(g_linha), "%s -Network.ProtocolVersion %lu", atual, v) >= (int)sizeof(g_linha)) { lg("linha de abertura longa demais"); return; }
    int ok = 0;
    unsigned char *f = (unsigned char *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetCommandLineA");
    if (f && f[0] == 0x48) f++;
    if (f && f[0] == 0xFF && f[1] == 0x25) {                    /* jmp [tabela]: troca a entrada da tabela */
        void **e = (void **)(f + 6 + *(int *)(f + 2));
        if (VirtualProtect(e, sizeof(*e), PAGE_READWRITE, &velho)) {
            InterlockedExchangePointer(e, (void *)n_linha); VirtualProtect(e, sizeof(*e), velho, &velho); ok |= 1;
        }
    }
    HMODULE crt = GetModuleHandleW(L"msvcr110.dll");           /* a biblioteca C do jogo guarda uma copia propria */
    char **ac = crt ? (char **)GetProcAddress(crt, "_acmdln") : NULL;
    if (ac) { *ac = g_linha; ok |= 2; }
    lg("versao de rede %lu na abertura (%d/3)", v, ok);
}

BOOL WINAPI DllMain(HINSTANCE eu, DWORD motivo, LPVOID r)
{
    (void)r;
    if (motivo != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(eu);
    DWORD n = GetModuleFileNameW(eu, g_pasta, MAX_PATH);
    wchar_t *b = n && n < MAX_PATH ? wcsrchr(g_pasta, L'\\') : NULL;
    if (!b) return TRUE;
    b[1] = 0;
    lg("== Rivals-Online carregado");
    por_versao();
    if (!ler_server()) return TRUE;
    int a = desviar("gethostbyname", (void *)n_ghbn, (void **)&r_ghbn);
    int c = desviar("getaddrinfo", (void *)n_gai, (void **)&r_gai);
    int d = desviar("GetAddrInfoW", (void *)n_gaiw, (void **)&r_gaiw);
    lg("servidor %s ; nomes %d/3", g_server, a + c + d);
    if (existe(L"diag.txt")) {
        a = desviar("sendto", (void *)n_sendto, (void **)&r_sendto);
        c = desviar("recvfrom", (void *)n_recvfrom, (void **)&r_recvfrom);
        d = desviar("WSARecvFrom", (void *)n_wsarf, (void **)&r_wsarf);
        int e = desviar("WSAGetOverlappedResult", (void *)n_gor, (void **)&r_gor);
        wchar_t p[MAX_PATH + 32]; swprintf(p, sizeof(p) / sizeof(*p), L"%lspacotes.bin", g_pasta);
        g_bin = CreateFileW(p, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, 0, NULL);
        lg("diagnostico de UDP %d/4", a + c + d + e);
    }
    return TRUE;
}
