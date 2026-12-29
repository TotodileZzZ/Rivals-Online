/*
    host_redirect.c - NFSR

    Manda os hosts *.ea.com para o nosso servidor SEM depender do DNS do console
    (o PS5 com nexHEN precisa ficar com DNS 127.0.0.1).

    O SocketLookup da DirtySDK (18df1c0) e assincrono (sceNetResolver + epoll), e
    desviar sceNetResolverStartNtoa trava: o epoll nunca sinaliza. Mas ANTES disso ele
    chama SocketInTextGetAddr (18dbfe0): se o nome ja for um IP em texto, guarda o IP e
    marca done=1 na hora, sem criar resolvedor. Trocamos essa funcao: para *.ea.com ela
    devolve o IP de server.txt; para o resto faz o mesmo que a original (18dbc30).

    Continua o LOG das conexoes:
      sceNetConnect (libSceNet)  2160560  <- 18ddf02 (caminho DirtySDK/sceNet)
      connect       (libScePosix) 215e730 <- 6f8686, 1695a36 (caminho POSIX, ProtoSSL)
*/
#include <stdint.h>
#include <string.h>
#include <stdbool.h>
#include <GoldHEN/Common.h>
#include <orbis/libkernel.h>
#include "plugin_common.h"
#include "desvio_stub.h"
#include "host_redirect.h"

#define STUB_NET_CONNECT    0x2160560   /* sceNetConnect  (libSceNet)   */
#define STUB_POSIX_CONNECT  0x215e730   /* connect        (libScePosix) */

typedef int (*ConnectFn)(int32_t s, const void *addr, uint32_t addrlen);
static Desvio d_connect, d_pconnect;

/* sockaddr_in BSD do PS4: len(1) family(1) port(2,BE) addr(4,BE) ... */
typedef struct { uint8_t len, family; uint16_t port; uint32_t addr; uint8_t zero[8]; } SockaddrIn;

static void log_destino(const char *via, const void *addr)
{
    const SockaddrIn *sa = (const SockaddrIn *)addr;
    if (!sa) return;
    uint32_t ip = sa->addr;
    uint16_t port = (uint16_t)((sa->port >> 8) | (sa->port << 8));
    nfsr_logf("host_redirect: CONNECT(%s) fam=%d %u.%u.%u.%u:%u", via, sa->family,
              ip & 0xff, (ip >> 8) & 0xff, (ip >> 16) & 0xff, (ip >> 24) & 0xff, port);
}

static uint32_t g_ip_servidor;              /* ordem do host: 192.168.3.9 = 0xC0A80309 */
static uint16_t g_porta443 = 0;             /* 0 = usa a 443 mesmo */

/* No notebook a 443 ja e de outro servidor. O 2o numero de server.txt ("IP PORTA") diz onde
   esta o login (Nucleus): so a conexao para o NOSSO servidor na 443 muda de porta. */
static const void *ajustar_porta(const void *addr, uint32_t addrlen, SockaddrIn *copia)
{
    const SockaddrIn *sa = (const SockaddrIn *)addr;
    if (!g_porta443 || !sa || addrlen < 8 || addrlen > sizeof(*copia) || sa->family != 2 ||
        sa->port != __builtin_bswap16(443) || __builtin_bswap32(sa->addr) != g_ip_servidor) return addr;
    memset(copia, 0, sizeof(*copia));
    memcpy(copia, addr, addrlen);
    copia->port = __builtin_bswap16(g_porta443);
    return copia;
}

static int connect_hook(int32_t s, const void *addr, uint32_t addrlen)
{
    SockaddrIn c;
    addr = ajustar_porta(addr, addrlen, &c);
    log_destino("sceNet", addr);
    return ((ConnectFn)FuncaoVerdadeira(&d_connect))(s, addr, addrlen);
}

static int posix_connect_hook(int32_t s, const void *addr, uint32_t addrlen)
{
    SockaddrIn c;
    addr = ajustar_porta(addr, addrlen, &c);
    log_destino("posix", addr);
    return ((ConnectFn)FuncaoVerdadeira(&d_pconnect))(s, addr, addrlen);
}

#define EBOOT_TEXTO_PARA_IP    0x18dbfe0   /* uint32 SocketInTextGetAddr(const char *) */
#define EBOOT_TEXTO_PARA_SOCK  0x18dbc30   /* int f(sockaddr *, const char *); 0 = ok */
#define TAM_PAGINA 0x4000

typedef int (*TextoParaSock)(uint8_t *sa, const char *texto);
static TextoParaSock g_texto_para_sock;
static int g_logs_nome = 0;

static bool host_da_ea(const char *t)
{
    static const char suf[] = ".ea.com";
    size_t n = 0, k = sizeof(suf) - 1;
    while (t[n] && t[n] != ':' && t[n] != '/' && n < 255) n++;
    if (n <= k) return false;
    for (size_t i = 0; i < k; i++) {
        char c = t[n - k + i];
        if (c >= 'A' && c <= 'Z') c += 32;
        if (c != suf[i]) return false;
    }
    return true;
}

static uint32_t texto_para_ip_hook(const char *texto)
{
    if (texto && host_da_ea(texto)) {
        if (g_logs_nome < 200) { g_logs_nome++; nfsr_logf("host_redirect: %.120s -> servidor", texto); }
        return g_ip_servidor;
    }
    uint8_t sa[32];
    memset(sa, 0, sizeof(sa));
    if (g_texto_para_sock(sa, texto) == 0)
        return ((uint32_t)sa[4] << 24) | ((uint32_t)sa[5] << 16) | ((uint32_t)sa[6] << 8) | sa[7];
    if (texto && g_logs_nome < 200) { g_logs_nome++; nfsr_logf("host_redirect: %.120s -> DNS do console", texto); }
    return 0;
}

static bool desviar_nomes(uint64_t base)
{
    static const uint8_t inicio[] = { 0x55, 0x48, 0x89, 0xe5, 0x53, 0x48, 0x83, 0xec, 0x18, 0x48, 0x89, 0xf8 };
    uint8_t *f = (uint8_t *)(base + EBOOT_TEXTO_PARA_IP);
    if (memcmp(f, inicio, sizeof(inicio)) != 0) return false;   /* outra versao do jogo */

    g_ip_servidor = __builtin_bswap32(servidor_ip_be(0, 0));
    g_porta443 = servidor_porta443();
    if (g_ip_servidor == 0) return false;
    g_texto_para_sock = (TextoParaSock)(base + EBOOT_TEXTO_PARA_SOCK);

    void *pagina = (void *)((uintptr_t)f & ~(uintptr_t)(TAM_PAGINA - 1));
    if (sceKernelMprotect(pagina, 2 * TAM_PAGINA, VM_PROT_ALL) < 0) return false;
    uint64_t destino = (uint64_t)&texto_para_ip_hook;
    uint8_t salto[14] = { 0xff, 0x25, 0, 0, 0, 0 };      /* jmp [rip+0] ; endereco */
    memcpy(salto + 6, &destino, 8);
    memcpy(f, salto, sizeof(salto));
    return true;
}

int InitHostRedirect(uint64_t base)
{
    bool nomes = desviar_nomes(base);
    bool a = DesviarStub(base, STUB_NET_CONNECT,   (void *)&connect_hook,       &d_connect);
    bool b = DesviarStub(base, STUB_POSIX_CONNECT, (void *)&posix_connect_hook, &d_pconnect);
    nfsr_logf("host_redirect: porta do login %u (0 = 443)", g_porta443);
    nfsr_logf("host_redirect: *.ea.com -> servidor %s ; log de conexao %s/%s",
              nomes ? "OK" : "FALHOU", a ? "sceNet-ok" : "sceNet-x", b ? "posix-ok" : "posix-x");
    return nomes ? 1 : 0;
}
