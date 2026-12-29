/*
    malha.c - NFSR (diagnostico da ligacao direta entre jogadores)

    So observa e escreve no debug.txt:
      17d6170  Blaze ConnApiAdapter: cria a malha de uma partida (this, partida, voip, topologia)
      18e9280  ConnApiConnect(connapi, clientes, quantos, host, ...)
      18e9960  ConnApi avisa mudanca (connapi, cliente, tipo 0=jogo 1=conexao 2=voz, antes, depois)
               estados: 0 inicio, 1 conectando, 2 demangler, 3 ativo, 4 fechando, 5 desligado
      sceNetBind 2160550 e sceNetSendto 2160580
    ConnApi: +250 meu indice, +318 indice do host, +2f6 usa tunel, +70c maximo, +710 clientes (3d8 cada)
*/
#include <stdint.h>
#include <string.h>
#include <stdbool.h>
#include <GoldHEN/Common.h>
#include <orbis/libkernel.h>
#include "plugin_common.h"
#include "desvio_stub.h"
#include "observador.h"

#define TAM_PAGINA 0x4000
static uint64_t g_base = 0;
static Desvio d_bind, d_sendto;

typedef struct { uint64_t r11, r10, r9, r8, rcx, rdx, rsi, rdi, rax, ret; } Regs;
__attribute__((visibility("hidden"))) uint64_t volta_malha, volta_liga, volta_muda;
#define IP(x) (unsigned)((x) >> 24), (unsigned)(((x) >> 16) & 255), (unsigned)(((x) >> 8) & 255), (unsigned)((x) & 255)

static void cliente(const char *q, const uint8_t *c)
{
    nfsr_logf("[malha]   %s id=%x ext=%u.%u.%u.%u int=%u.%u.%u.%u portas=%u/%u nome=%.31s", q, *(const uint32_t *)c,
              IP(*(const uint32_t *)(c + 4)), IP(*(const uint32_t *)(c + 8)),
              *(const uint16_t *)(c + 0x14), *(const uint16_t *)(c + 0x16), (const char *)c + 0xfe);
}

__attribute__((visibility("hidden"), used)) void ver_malha(Regs *r)
{
    nfsr_logf("[malha] criar: partida=%lx (%d,%d) <- %lx", (unsigned long)r->rsi, (int)r->rdx, (int)r->rcx, (unsigned long)(r->ret - g_base));
}
__attribute__((visibility("hidden"), used)) void ver_liga(Regs *r)
{
    const uint8_t *l = (const uint8_t *)r->rsi;
    nfsr_logf("[malha] conectar: ja=%d clientes=%d host=%d", *(int32_t *)(r->rdi + 0x328), (int)r->rdx, (int)r->rcx);
    for (int i = 0; l && i < (int)r->rdx && i < 8; i++)
        if (l[i * 0x38c + 0xfe] || *(const uint32_t *)(l + i * 0x38c)) cliente("lista", l + i * 0x38c);
}
__attribute__((visibility("hidden"), used)) void ver_muda(Regs *r)
{
    static int n = 0;
    if (n++ >= 150) return;
    const uint8_t *c = (const uint8_t *)r->rdi; int i = (int)r->rsi;
    nfsr_logf("[malha] jogador %d tipo %d: %d -> %d (eu=%d host=%d tunel=%d)", i, (int)r->rdx, (int)r->rcx, (int)r->r8,
              *(const int32_t *)(c + 0x250), *(const int32_t *)(c + 0x318), c[0x2f6]);
    if (i >= 0 && i < 8 && n < 40) cliente("ele", c + 0x710 + i * 0x3d8);
}

#define ENTRA(nome, fn) \
    ".globl " nome "\n.hidden " nome "\n" nome ":\n" \
    "push %rax\npush %rdi\npush %rsi\npush %rdx\npush %rcx\npush %r8\npush %r9\npush %r10\npush %r11\n" \
    "mov %rsp,%rdi\ncall " fn "\n" \
    "pop %r11\npop %r10\npop %r9\npop %r8\npop %rcx\npop %rdx\npop %rsi\npop %rdi\npop %rax\n"
#define SETE "push %rbp\nmov %rsp,%rbp\npush %r15\npush %r14\npush %r13\npush %r12\npush %rbx\nsub $0x38,%rsp\n"

__asm__(".text\n"
    ENTRA("desvio_malha", "ver_malha") SETE "jmp *volta_malha(%rip)\n"
    ENTRA("desvio_liga", "ver_liga")   SETE "jmp *volta_liga(%rip)\n"
    ENTRA("desvio_muda", "ver_muda")
    "push %rbp\nmov %rsp,%rbp\npush %r14\npush %rbx\nsub $0x30,%rsp\nmov %rdi,%rbx\njmp *volta_muda(%rip)\n");
extern void desvio_malha(void) __attribute__((visibility("hidden")));
extern void desvio_liga(void)  __attribute__((visibility("hidden")));
extern void desvio_muda(void)  __attribute__((visibility("hidden")));

static int desviar(uint64_t va, const uint8_t *orig, int n, void (*nosso)(void), uint64_t *volta)
{
    uint8_t *f = (uint8_t *)(g_base + va);
    if (memcmp(f, orig, n) != 0) return 0;
    if (sceKernelMprotect((void *)((uintptr_t)f & ~(uintptr_t)(TAM_PAGINA - 1)), 2 * TAM_PAGINA, VM_PROT_ALL) < 0) return 0;
    *volta = (uint64_t)f + n;
    uint64_t d = (uint64_t)nosso; uint8_t j[14] = { 0xff, 0x25, 0, 0, 0, 0 };
    memcpy(j + 6, &d, 8); memcpy(f, j, sizeof(j));
    return 1;
}

typedef int (*BindFn)(int, const uint8_t *, uint32_t);
typedef int (*SendFn)(int, const void *, uint64_t, int, const uint8_t *, uint32_t);
static int bind_hook(int s, const uint8_t *a, uint32_t n)
{
    int r = ((BindFn)FuncaoVerdadeira(&d_bind))(s, a, n);
    if (a) nfsr_logf("[malha] bind s=%x %u.%u.%u.%u:%u -> 0x%x", s, a[4], a[5], a[6], a[7], (a[2] << 8) | a[3], r);
    return r;
}
static int sendto_hook(int s, const void *b, uint64_t t, int f, const uint8_t *a, uint32_t n)
{
    static struct { uint32_t ip; uint16_t p; int q; } v[24]; static int nv = 0;
    int r = ((SendFn)FuncaoVerdadeira(&d_sendto))(s, b, t, f, a, n);
    if (!a) return r;
    uint32_t ip; uint16_t p = (uint16_t)((a[2] << 8) | a[3]); memcpy(&ip, a + 4, 4);
    int i; for (i = 0; i < nv; i++) if (v[i].ip == ip && v[i].p == p) break;
    if (i == nv) { if (nv >= 24) return r; v[nv].ip = ip; v[nv].p = p; v[nv].q = 0; nv++; }
    int q = ++v[i].q;
    if (q <= 4 || q == 50 || q == 500)
        nfsr_logf("[malha] envio s=%x -> %u.%u.%u.%u:%u %d B, vez %d -> 0x%x", s, a[4], a[5], a[6], a[7], p, (int)t, q, r);
    return r;
}

int InitMalha(uint64_t base)
{
    static const uint8_t o1[17] = { 0x55, 0x48,0x89,0xe5, 0x41,0x57, 0x41,0x56, 0x41,0x55, 0x41,0x54, 0x53, 0x48,0x83,0xec,0x38 };
    static const uint8_t o2[14] = { 0x55, 0x48,0x89,0xe5, 0x41,0x56, 0x53, 0x48,0x83,0xec,0x30, 0x48,0x89,0xfb };
    g_base = base;
    int a = desviar(0x17d6170, o1, 17, desvio_malha, &volta_malha), b = desviar(0x18e9280, o1, 17, desvio_liga, &volta_liga);
    int c = desviar(0x18e9960, o2, 14, desvio_muda, &volta_muda);
    int d = DesviarStub(base, 0x2160550, (void *)&bind_hook, &d_bind), e = DesviarStub(base, 0x2160580, (void *)&sendto_hook, &d_sendto);
    nfsr_logf("malha: criar %d, conectar %d, mudanca %d, bind %d, envio %d", a, b, c, d, e);
    return a + b + c + d + e;
}
