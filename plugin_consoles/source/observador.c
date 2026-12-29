/*
    observador.c - NFSR (diagnostico)

    NetConn da EA (ponteiro global em 317c090), campos vistos na engenharia reversa:
      +10 fase  +14 estado (4 letras: ~con ~enw ~esp +onl -act -pse -dsc)  +18 ambiente
      +1f8[4] login por usuario (2 = conectado)  +208 pedido do codigo
      +458 controle dos pais  +628[4] usuarios  +638[4] vagas  +648 nptoolkit  +650 ultimo erro
*/
#include <stdint.h>
#include <string.h>
#include <stdbool.h>
#include <GoldHEN/Common.h>
#include <orbis/libkernel.h>
#include "plugin_common.h"
#include "observador.h"

#define EBOOT_NETCONN   0x317c090
#define EBOOT_TELA      0x3096be8   /* objeto com a bandeira +338 "peca login na PSN" */
#define EBOOT_AVISO     0x11adb10   /* f(obj, id do aviso, ...) */
#define EBOOT_CAIU      0x17dc8e0   /* Blaze: conexao encerrada (this, erro, motivo) */
#define EBOOT_NUCLEUS   0x1a70510   /* NucleusSDK: erro(obj, cod, arquivo, linha, fmt, ...) */
#define TAM_PAGINA      0x4000

static uint64_t g_base = 0;
static int g_ligado = 0;

void quem_chamou(const char *nome, void *ret, int sempre)
{
    static struct { const char *n; uint64_t r; int q; } v[160];
    static int nv = 0, total = 0;
    uint64_t r = (uint64_t)ret - g_base;
    int i;
    if (!g_ligado) return;
    for (i = 0; i < nv; i++) if (v[i].n == nome && v[i].r == r) break;
    if (i == nv) {
        if (nv >= 160) return;
        v[nv].n = nome; v[nv].r = r; v[nv].q = 0; nv++;
    }
    v[i].q++;
    if (v[i].q > (sempre ? 12 : 1) || total >= 900) return;
    total++;
    nfsr_logf("  > %s <- %lx (vez %d)", nome, (unsigned long)r, v[i].q);
}

static void letras(uint32_t v, char o[5])
{
    for (int i = 0; i < 4; i++) { char c = (char)(v >> (24 - 8 * i)); o[i] = (c >= 32 && c < 127) ? c : '.'; }
    o[4] = 0;
}

void observar_estado(void)
{
    static int32_t ant[22];
    static int prim = 1, n = 0;
    if (!g_ligado || n > 400) return;
    uint8_t *c = *(uint8_t *volatile *)(g_base + EBOOT_NETCONN);
    uint8_t *t = *(uint8_t *volatile *)(g_base + EBOOT_TELA);
    int32_t a[22];
    memset(a, 0, sizeof(a));
    a[21] = t ? t[0x338] : -1;
    a[0] = c != 0;
    if (c) {
        #define I(o) (*(int32_t *)(c + (o)))
        a[1] = I(0x10); a[2] = I(0x14); a[3] = I(0x18); a[4] = c[0x1c];
        for (int i = 0; i < 4; i++) { a[5 + i] = I(0x1f8 + 4 * i); a[9 + i] = I(0x628 + 4 * i); a[13 + i] = I(0x638 + 4 * i); }
        a[17] = I(0x208); a[18] = I(0x458); a[19] = (c[0x648] << 8) | c[0x649]; a[20] = I(0x650);
        #undef I
    }
    if (!prim && memcmp(a, ant, sizeof(a)) == 0) return;
    prim = 0; n++;
    memcpy(ant, a, sizeof(a));
    char s[5]; letras((uint32_t)a[2], s);
    nfsr_logf("[ea] nc=%d fase=%d estado=%s(%x) amb=%d esp=%d login=%d,%d,%d,%d cod=%d pais=%d tk=%x erro=%x pedePSN=%d",
              a[0], a[1], s, a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[17], a[18], a[19], a[20], a[21]);
    static int us = 0;
    if (c && us < 6) { us++;
        nfsr_logf("[ea] usuarios=%x,%x,%x,%x vagas=%x,%x,%x,%x", a[9], a[10], a[11], a[12], a[13], a[14], a[15], a[16]); }
}

/* registradores salvos pelos desvios em assembly abaixo */
typedef struct { uint8_t xmm[128]; uint64_t r11, r10, r9, r8, rcx, rdx, rsi, rdi, rax, ret; } Regs;

__attribute__((visibility("hidden"))) uint64_t volta_aviso, volta_caiu, volta_nucleus;

__attribute__((visibility("hidden"), used)) void ver_aviso(Regs *r)
{
    static int n = 0;
    if (n++ < 150) nfsr_logf("[tela] aviso id=0x%x (%lx,%lx) <- %lx", (unsigned)r->rsi, (unsigned long)r->rdx,
                             (unsigned long)r->rcx, (unsigned long)(r->ret - g_base));
}
__attribute__((visibility("hidden"), used)) void ver_caiu(Regs *r)
{
    observar_estado();
    nfsr_logf("[blaze] conexao encerrada: erro=0x%x motivo=0x%x <- %lx", (unsigned)r->rsi, (unsigned)r->rdx,
              (unsigned long)(r->ret - g_base));
}
__attribute__((visibility("hidden"), used)) void ver_nucleus(Regs *r)
{
    static int n = 0;
    if (n++ < 80) nfsr_logf("[nucleus] erro %d linha %d: %.110s (r9=%lx) <- %lx", (int)r->rsi, (int)r->rcx,
                            r->r8 ? (const char *)r->r8 : "?", (unsigned long)r->r9, (unsigned long)(r->ret - g_base));
}

/* salva tudo, chama o observador, repete as instrucoes originais e volta ao jogo */
#define ENTRA(nome, fn) \
    ".globl " nome "\n.hidden " nome "\n" nome ":\n" \
    "push %rax\npush %rdi\npush %rsi\npush %rdx\npush %rcx\npush %r8\npush %r9\npush %r10\npush %r11\n" \
    "sub $128,%rsp\n" \
    "movups %xmm0,0(%rsp)\nmovups %xmm1,16(%rsp)\nmovups %xmm2,32(%rsp)\nmovups %xmm3,48(%rsp)\n" \
    "movups %xmm4,64(%rsp)\nmovups %xmm5,80(%rsp)\nmovups %xmm6,96(%rsp)\nmovups %xmm7,112(%rsp)\n" \
    "mov %rsp,%rdi\ncall " fn "\n" \
    "movups 0(%rsp),%xmm0\nmovups 16(%rsp),%xmm1\nmovups 32(%rsp),%xmm2\nmovups 48(%rsp),%xmm3\n" \
    "movups 64(%rsp),%xmm4\nmovups 80(%rsp),%xmm5\nmovups 96(%rsp),%xmm6\nmovups 112(%rsp),%xmm7\n" \
    "add $128,%rsp\n" \
    "pop %r11\npop %r10\npop %r9\npop %r8\npop %rcx\npop %rdx\npop %rsi\npop %rdi\npop %rax\n"

__asm__(".text\n"
    ENTRA("desvio_aviso", "ver_aviso")
    "movl $0x99624218,8(%rdi)\nmovq $0,16(%rdi)\njmp *volta_aviso(%rip)\n"
    ENTRA("desvio_caiu", "ver_caiu")
    "push %rbp\nmov %rsp,%rbp\npush %r15\npush %r14\npush %r12\npush %rbx\nmov %edx,%r15d\njmp *volta_caiu(%rip)\n"
    ENTRA("desvio_nucleus", "ver_nucleus")
    "push %rbp\nmov %rsp,%rbp\npush %r14\npush %rbx\nsub $0xd0,%rsp\njmp *volta_nucleus(%rip)\n");

extern void desvio_aviso(void) __attribute__((visibility("hidden")));
extern void desvio_caiu(void) __attribute__((visibility("hidden")));
extern void desvio_nucleus(void) __attribute__((visibility("hidden")));

static int desviar(uint64_t va, const uint8_t *orig, int n, void (*nosso)(void), uint64_t *volta)
{
    uint8_t *f = (uint8_t *)(g_base + va);
    if (memcmp(f, orig, n) != 0) return 0;
    if (sceKernelMprotect((void *)((uintptr_t)f & ~(uintptr_t)(TAM_PAGINA - 1)), 2 * TAM_PAGINA, VM_PROT_ALL) < 0) return 0;
    *volta = (uint64_t)f + n;
    uint64_t d = (uint64_t)nosso;
    uint8_t j[14] = { 0xff, 0x25, 0, 0, 0, 0 };
    memcpy(j + 6, &d, 8);
    memcpy(f, j, sizeof(j));
    return 1;
}

int InitObservador(uint64_t base)
{
    static const uint8_t o1[15] = { 0xc7,0x47,0x08,0x18,0x42,0x62,0x99, 0x48,0xc7,0x47,0x10,0,0,0,0 };
    static const uint8_t o2[14] = { 0x55, 0x48,0x89,0xe5, 0x41,0x57, 0x41,0x56, 0x41,0x54, 0x53, 0x41,0x89,0xd7 };
    static const uint8_t o3[14] = { 0x55, 0x48,0x89,0xe5, 0x41,0x56, 0x53, 0x48,0x81,0xec,0xd0,0,0,0 };
    g_base = base;
    g_ligado = 1;
    int a = desviar(EBOOT_AVISO, o1, 15, desvio_aviso, &volta_aviso);
    int b = desviar(EBOOT_CAIU, o2, 14, desvio_caiu, &volta_caiu);
    int c = desviar(EBOOT_NUCLEUS, o3, 14, desvio_nucleus, &volta_nucleus);
    nfsr_logf("observador: avisos %d, blaze %d, nucleus %d", a, b, c);
    return a + b + c;
}
