/*
    main.c - NFSR (Need for Speed Rivals, servidor privado PS4/PS5)

    Carrega os desvios que fazem o jogo falar com o nosso servidor em vez da EA:
      - np_gates:    "PSN simulada" (conta conectada / online disponivel)
      - np_authcode: codigo de autorizacao falso (ps4_ticket) sem a PSN
      - host_redirect: hosts *.ea.com -> IP do nosso servidor

    O certificado do Rivals e validado pela ProtoSSL da propria EA; o servidor
    apresenta o certificado-falso (truque do OID rsaEncryption, igual ao do PC),
    entao NAO ha patch de SSL aqui.

    Entra por module_start (GoldHEN) ou plugin_load (nexHEN).
*/
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <GoldHEN/Common.h>
#include <orbis/libkernel.h>
#include "plugin_common.h"
#include "desvio_stub.h"
#include "np_gates.h"
#include "np_authcode.h"
#include "host_redirect.h"
#include "np_netctl.h"
#include "observador.h"

#define attr_public __attribute__((visibility("default")))
/* O GoldHEN do PS4 entra com a pilha 8 bytes fora do alinhamento de 16; sem isto o
   compilador usa movaps e derruba o jogo. Acerta a pilha antes de tudo. */
#define ENTRADA attr_public __attribute__((force_align_arg_pointer))

/* notificacao do sistema (texto na tela); a struct vem das headers do OpenOrbis */
static void notificar(const char *texto)
{
    OrbisNotificationRequest r;
    memset(&r, 0, sizeof(r));
    r.targetId = -1;
    r.useIconImageUri = 1;
    strncpy(r.message, texto, sizeof(r.message) - 1);
    strncpy(r.iconUri, "cxml://psnotification/tex_icon_system", sizeof(r.iconUri) - 1);
    sceKernelSendNotificationRequest(0, &r, sizeof(r), 0);
}

static bool iniciado = false;

static int32_t nfsr_start(const char *via)
{
    if (iniciado) return 0;
    iniciado = true;

    uint64_t base = get_base_address();
    nfsr_logf("== NFSR start (via %s), base=0x%lx", via, (unsigned long)base);
    if (base == 0) {
        nfsr_log("ERRO: base=0 (jogo nao reconhecido). Parando.");
        return 0;
    }

    /* O Rivals e um executavel de endereco FIXO linkado em 0x400000, e os VAs dos
       stubs ja sao absolutos. DesviarStub soma (base + stub_va), entao passamos o
       DESLOCAMENTO (base - 0x400000), que normalmente e 0, para nao contar 2x. */
    uint64_t slide = base - 0x400000;
    nfsr_logf("deslocamento (slide) = 0x%lx", (unsigned long)slide);

    /* confere se o codigo do eboot pode ser alterado (igual ao RB4) */
    void *probe = (void *)((slide + 0x215f500) & ~0x3FFFULL);
    int mp = sceKernelMprotect(probe, 0x8000, VM_PROT_ALL);
    if (mp < 0) {
        nfsr_logf("ERRO: console recusou tornar o codigo gravavel (0x%x). Parando.", mp);
        return 0;
    }

    char ip[64];
    servidor_ip_be(ip, sizeof(ip));
    nfsr_logf("servidor configurado: %s", ip);

    /* Modo "so DNS": o Teka/OrbisNet (etaHEN) cuida da PSN de verdade; nos NAO
       mexemos em NP/ticket (senao atropelamos o Teka), so redirecionamos os hosts
       da EA. Liga-se criando o arquivo /data/GoldHEN/NFSR/so_dns.txt. */
    int fd = open(NFSR_DIR "/so_dns.txt", O_RDONLY);
    int modo_dns = (fd >= 0);
    if (fd >= 0) close(fd);

    int g = 14, a = 6;   /* com o Teka cuidando da PSN, contam como ok */
    if (!modo_dns) {
        g = InitNpGates(slide);
        a = InitNpAuthCode(slide);
    } else {
        nfsr_log("modo SO DNS: PSN pelo Teka/OrbisNet; pulando hooks de NP e ticket");
        /* mas ainda liberamos o PS Plus local (independente da identidade PSN) */
        InitNpPlusOnly(slide);
    }
    if (!modo_dns) InitObservador(slide);
    if (file_exists(NFSR_DIR "/diag.txt")) InitMalha(slide);   /* sensores da ligacao direta */
    int h = InitHostRedirect(slide);
    int nc = InitNetCtl(slide);   /* portao de ESTADO DE REDE (state==3) */

    bool ok = (g == 14) && (a == 6) && (h == 1) && (nc == 2);
    nfsr_logf("5/5 %s (gates %d/14, authcode %d/6, redirect %d/1, netctl %d/2)",
              ok ? "online proprio LIGADO" : "online proprio INCOMPLETO", g, a, h, nc);

    if (h == 0 && nc == 0) {
        nfsr_log("nenhum endereco bateu: o jogo NAO esta na versao 1.03 (instale o patch)");
        notificar("NFSR: atualize o jogo para a versao 1.03");
        return 0;
    }
    notificar(ok ? "NFSR: online proprio ligado" : "NFSR: online proprio INCOMPLETO (ver debug.txt)");
    return 0;
}

int32_t ENTRADA module_start(size_t argc, const void *args) { (void)argc; (void)args; return nfsr_start("module_start"); }
int32_t ENTRADA plugin_load(int32_t argc, const char *argv[]) { (void)argc; (void)argv; return nfsr_start("plugin_load"); }
int32_t ENTRADA plugin_unload(int32_t argc, const char *argv[]) { (void)argc; (void)argv; return 0; }
int32_t ENTRADA module_stop(size_t argc, const void *args) { (void)argc; (void)args; return 0; }

/* atributos do modulo (nome exigido por alguns carregadores) */
attr_public const char *g_pluginName = "NFSR";
attr_public const char *g_pluginDesc = "Need for Speed Rivals - servidor privado";
attr_public const char *g_pluginAuth = "TotodileZ";
