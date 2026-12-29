/*
    np_gates.c - NFSR

    "PSN simulada" dentro do processo, como no RB4 (online_unlock), mas aqui por
    desvio de stub (desvio_stub.c): o PS4 usa a libSceNpManager e o jogo so libera
    o online quando a PSN responde "conta conectada / online disponivel".

    Alvos (stubs PLT do eboot 1.03, confirmados por engenharia reversa):
      sceNpGetState               215f500  -> *state = 2 (SIGNED_IN), ret 0
      sceNpCheckNpAvailability    215f520  -> ret 0 (pedido aceito; o poll diz "pronto")
      sceNpPollAsync              215f4a0  -> *result = 0, ret 0 (pronto, sucesso)
      sceNpGetOnlineId            215f4c0  -> preenche o OnlineId com um nome, ret 0
      sceNpGetParentalControlInfo 215f4e0  -> idade adulta, sem restricao, ret 0
      sceNpCheckPlus              215f660  -> authorized = 1, ret 0
      sceNpSetContentRestriction  215f510  -> ret 0 (1o gate de eb6ef0; falha = "faca login")
      sceNpCreateAsyncRequest     215f4d0  -> ret 1 (id de pedido falso, >0)
      sceNpDeleteRequest          215f4b0  -> ret 0 (limpeza do pedido)

    sceNpPollAsync e usado SO por estas checagens (o codigo de autorizacao usa
    sceNpAuthPollAsync, tratado em np_authcode.c), entao forcar "pronto" aqui e seguro.
*/
#include <stdint.h>
#include <string.h>
#include <stdbool.h>
#include <GoldHEN/Common.h>
#include <orbis/libkernel.h>
#include <fcntl.h>
#include <unistd.h>
#include "plugin_common.h"
#include "desvio_stub.h"
#include "np_gates.h"
#include "observador.h"

typedef struct { char data[16]; char term; uint8_t unk[3]; } NpOnlineId;
typedef struct { NpOnlineId handle; uint8_t opt[8]; uint8_t reserved[8]; } NpId; /* 36 bytes */

#define STUB_GET_STATE      0x215f500
#define STUB_CHECK_AVAIL    0x215f520
#define STUB_POLL_ASYNC     0x215f4a0
#define STUB_GET_ONLINEID   0x215f4c0
#define STUB_PARENTAL       0x215f4e0
#define STUB_CHECK_PLUS     0x215f660
#define STUB_SET_RESTRICT   0x215f510
#define STUB_CREATE_ASYNC   0x215f4d0
#define STUB_DELETE_REQ     0x215f4b0
#define STUB_GET_NPID       0x215fb30
#define STUB_GET_ACCOUNTID  0x2160670
#define STUB_REG_STATE_CB   0x215fe60
#define STUB_CHECK_CB       0x215f6e0
#define STUB_CREATE_REQ     0x2160660   /* sincrono; usado pela NetConn da EA (18e57e2) */
#define EBOOT_GET_INITIAL_USER 0x215efd0  /* stub sceUserServiceGetInitialUser */
#define CB_EA   0x18e7b30   /* callback da EA (contexto em rcx) */
#define CB_FE   0x15f6a70   /* callback do front-end (contexto em rdx) */

static Desvio d_state, d_avail, d_poll, d_oid, d_parental, d_plus;
static Desvio d_restrict, d_createasync, d_delreq;
static Desvio d_npid, d_accountid, d_regcb, d_checkcb, d_createreq;

/* callbacks de estado registrados pelo jogo; entregamos "conectado" a eles.
   O ABI do sistema e: cb(userId edi, state esi, SceNpId* rdx, void* userdata rcx).
   O callback do front-end COPIA o SceNpId de rdx; por isso precisa ser valido. */
static uint64_t g_slide = 0;
static struct { void *cb; void *ud; int left; } g_cbs[4];
static int g_ncb = 0;
static int32_t g_uid = -1;
static NpId g_npid;            /* NpId falso entregue no callback */
static int g_npid_pronto = 0;

/* nome do jogador: nome.txt se existir; senao, o nome do perfil do console.
   So letras, numeros, _ e - (o que a PSN aceitaria), ate 16. */
#define EBOOT_GET_USER_NAME    0x215efe0  /* stub sceUserServiceGetUserName */
static void ler_nome(char out[17])
{
    static char pronto[17];
    static volatile int tem = 0;
    if (tem) { memcpy(out, pronto, 17); return; }

    char t[40], n[17];
    int k = 0;
    memset(t, 0, sizeof(t));
    memset(n, 0, sizeof(n));
    const char *origem = "nome.txt";
    int fd = open(NFSR_DIR "/nome.txt", O_RDONLY);
    if (fd >= 0) {
        ssize_t l = read(fd, t, sizeof(t) - 1);
        close(fd);
        t[l > 0 ? l : 0] = 0;
        t[strcspn(t, "\r\n")] = 0;
    }
    if (!t[0]) {
        int32_t u = -1;
        origem = "perfil do console";
        if (((int (*)(int32_t *))(g_slide + EBOOT_GET_INITIAL_USER))(&u) != 0 ||
            ((int (*)(int32_t, char *, size_t))(g_slide + EBOOT_GET_USER_NAME))(u, t, 17) != 0) t[0] = 0;
    }
    for (int i = 0; t[i] && k < 16; i++) {
        char c = t[i];
        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '-') n[k++] = c;
    }
    if (k < 3) { strcpy(out, "NFSRPlayer"); return; }     /* tenta de novo na proxima */
    memcpy(pronto, n, 17);
    __sync_synchronize();
    if (!tem) { tem = 1; nfsr_logf("nome do jogador: %s (%s)", n, origem); }
    memcpy(out, n, 17);
}

/* A NetConn da EA percorre 4 vagas e as vazias vem com usuario -1. Se respondermos
   "tem conta" para uma vaga vazia, ela consulta o controle dos pais de ninguem, recebe
   erro e derruba o login com "-pse" (18e80e0). O sistema real devolve erro; nos tambem. */
#define SEM_USUARIO(u) ((u) < 0)
#define NP_ERRO_ARGUMENTO ((int)0x80550003)

static int np_get_state(int32_t userId, int32_t *state)
{
    if (SEM_USUARIO(userId)) return NP_ERRO_ARGUMENTO;
    QUEM_NOVO("sceNpGetState");
    if (state) *state = 2;   /* SCE_NP_STATE_SIGNED_IN */
    return 0;
}

static int np_check_avail(int32_t reqId, void *a, void *b)
{
    (void)reqId; (void)a; (void)b;
    QUEM("sceNpCheckNpAvailability");
    return 0;   /* pedido aceito; o resultado real vem pelo poll abaixo */
}

static int np_poll_async(int32_t reqId, int32_t *result)
{
    (void)reqId;
    QUEM_NOVO("sceNpPollAsync");
    if (result) *result = 0;  /* terminou com sucesso */
    return 0;                 /* 0 = concluido (o jogo trata 1 como "ainda em andamento") */
}

static int np_get_onlineid(int32_t userId, NpOnlineId *id)
{
    if (SEM_USUARIO(userId)) return NP_ERRO_ARGUMENTO;
    QUEM_NOVO("sceNpGetOnlineId");
    if (id) {
        char nome[17];
        ler_nome(nome);
        memset(id, 0, sizeof(*id));
        strncpy(id->data, nome, 16);
    }
    return 0;
}

static int np_parental(int32_t reqId, void *onlineId, uint8_t *age, uint8_t *chatRestriction)
{
    (void)reqId; (void)onlineId;
    QUEM("sceNpGetParentalControlInfo");
    if (age) *age = 18;             /* adulto */
    if (chatRestriction) *chatRestriction = 0;
    return 0;
}

static int np_check_plus(int32_t reqId, void *param, uint8_t *result)
{
    (void)reqId; (void)param;
    QUEM("sceNpCheckPlus");
    if (result) *result = 1;        /* authorized */
    return 0;
}

/* 1o gate de eb6ef0: se falhar, o jogo vai direto para "faca login na PSN" */
static int np_set_restrict(void *param)
{
    (void)param;
    QUEM("sceNpSetContentRestriction");
    return 0;
}

/* devolve um id de pedido falso (>0); o resultado real vem pelo check/poll */
static int np_create_async(void *param)
{
    (void)param;
    QUEM("sceNpCreateAsyncRequest");
    return 1;
}

/* versao sincrona: a NetConn da EA so segue se vier > 0; senao vira "-act" (sem conta) */
static int np_create_req(void)
{
    QUEM("sceNpCreateRequest");
    return 2;
}

static int np_delete_req(int32_t reqId)
{
    (void)reqId;
    return 0;
}

/* a EA (18e7180) exige um NpId valido para o usuario "logado"; sem PSN o real
   falha, entao devolvemos um NpId falso com o nosso nome. */
static int np_get_npid(int32_t userId, NpId *npId)
{
    if (SEM_USUARIO(userId)) return NP_ERRO_ARGUMENTO;
    if (npId) {
        char nome[17];
        ler_nome(nome);
        memset(npId, 0, sizeof(*npId));
        strncpy(npId->handle.data, nome, 16);
    }
    QUEM("sceNpGetNpId");
    return 0;
}

static int np_get_accountid(int32_t userId, uint64_t *accountId)
{
    /* o jogo passa aqui um ponteiro (18e6102), nao o numero do usuario: nao da para checar */
    (void)userId;
    if (accountId) *accountId = 0x3B9ACA01ULL;  /* id de conta falso, != 0 */
    QUEM("sceNpGetAccountId");
    return 0;
}

/* Capturamos o callback (e NAO chamamos o real, para o sistema nunca entregar
   SIGNED_OUT). Depois nos mesmos entregamos SIGNED_IN a ele pelo CheckCallback. */
static int np_reg_state_cb(void *callback, void *userdata)
{
    if (g_ncb < 4) {
        g_cbs[g_ncb].cb = callback;
        g_cbs[g_ncb].ud = userdata;
        g_cbs[g_ncb].left = 12;
        g_ncb++;
    }
    nfsr_logf("np_gate: RegisterStateCallback capturado cb=%p", callback);
    return 0;
}

/* Pump dos callbacks de NP. Alem de repassar ao real, entregamos "SIGNED_IN" (2)
   aos callbacks que o jogo registrou. O callback da EA (18e7b30) ao ver 2 marca o
   jogador como online e dispara a conexao; sem isso o jogo pede PSN. */
static int np_check_callback(void)
{
    observar_estado();
    if (g_uid <= 0) {
        int (*getu)(int32_t *) = (int (*)(int32_t *))(g_slide + EBOOT_GET_INITIAL_USER);
        int32_t u = -1;
        if (getu(&u) == 0 && u > 0) { g_uid = u; nfsr_logf("np_gate: userId inicial = %d", u); }
    }
    if (!g_npid_pronto) {
        char nome[17];
        ler_nome(nome);
        memset(&g_npid, 0, sizeof(g_npid));
        strncpy(g_npid.handle.data, nome, 16);
        g_npid_pronto = 1;
    }
    if (g_uid > 0) {
        for (int i = 0; i < g_ncb; i++) {
            if (g_cbs[i].left <= 0) continue;
            /* ABI do sistema: (userId, state, SceNpId*, userdata) = edi, esi, rdx, rcx */
            ((void (*)(int32_t, int32_t, void *, void *))g_cbs[i].cb)(g_uid, 2, &g_npid, g_cbs[i].ud);
            if (g_cbs[i].left == 12) nfsr_logf("np_gate: SIGNED_IN entregue a cb=%p", g_cbs[i].cb);
            g_cbs[i].left--;
        }
    }
    return ((int (*)(void))FuncaoVerdadeira(&d_checkcb))();
}

int InitNpGates(uint64_t base)
{
    int n = 0;
    g_slide = base;
    n += DesviarStub(base, STUB_GET_STATE,    (void *)&np_get_state,    &d_state);
    n += DesviarStub(base, STUB_CHECK_AVAIL,  (void *)&np_check_avail,  &d_avail);
    n += DesviarStub(base, STUB_POLL_ASYNC,   (void *)&np_poll_async,   &d_poll);
    n += DesviarStub(base, STUB_GET_ONLINEID, (void *)&np_get_onlineid, &d_oid);
    n += DesviarStub(base, STUB_PARENTAL,     (void *)&np_parental,     &d_parental);
    n += DesviarStub(base, STUB_CHECK_PLUS,   (void *)&np_check_plus,   &d_plus);
    n += DesviarStub(base, STUB_SET_RESTRICT, (void *)&np_set_restrict, &d_restrict);
    n += DesviarStub(base, STUB_CREATE_ASYNC, (void *)&np_create_async, &d_createasync);
    n += DesviarStub(base, STUB_DELETE_REQ,   (void *)&np_delete_req,   &d_delreq);
    n += DesviarStub(base, STUB_GET_NPID,     (void *)&np_get_npid,     &d_npid);
    n += DesviarStub(base, STUB_GET_ACCOUNTID,(void *)&np_get_accountid,&d_accountid);
    n += DesviarStub(base, STUB_REG_STATE_CB, (void *)&np_reg_state_cb, &d_regcb);
    n += DesviarStub(base, STUB_CHECK_CB,     (void *)&np_check_callback,&d_checkcb);
    n += DesviarStub(base, STUB_CREATE_REQ,   (void *)&np_create_req,   &d_createreq);
    nfsr_logf("np_gates: %d/14 desvios aplicados", n);
    return n;
}

/* Modo "so DNS": o Teka cuida da IDENTIDADE PSN real (login do jogo), mas o jogo
   ainda checa a assinatura PlayStation Plus localmente e bloqueia o online.

   O sceNpCheckPlus e ASSINCRONO (EA em 18e7400): cria um pedido com
   sceNpCreateAsyncRequest, chama sceNpCheckPlus(reqId, param, resultBuf) e so le
   resultBuf->authorized quando o sceNpPollAsync daquele reqId termina. No modo
   "so DNS" o poll e REAL, entao a PSN responde "sem Plus" e sobrescreve qualquer
   coisa que a gente escreva cedo demais.

   Solucao cirurgica: deixamos o pedido real rodar normalmente (nao mexe na
   identidade) e so interceptamos o POLL daquele reqId especifico: quando ele
   termina, forcamos sucesso e authorized=1 no buffer. Todos os outros pedidos
   (login/identidade) passam direto pro poll real, intactos. */
static Desvio d_pollp;
static int32_t g_plus_req = -1;
static void *g_plus_res = NULL;

static int np_check_plus_dns(int32_t reqId, void *param, uint8_t *result)
{
    g_plus_req = reqId;
    g_plus_res = result;
    if (result) *result = 1;   /* otimista; o poll abaixo garante */
    int r = ((int (*)(int32_t, void *, uint8_t *))FuncaoVerdadeira(&d_plus))(reqId, param, result);
    nfsr_logf("np_plus: CheckPlus reqId=%d (real ret=%d)", reqId, r);
    return r;
}

static int np_poll_plus_dns(int32_t reqId, int32_t *res)
{
    int r = ((int (*)(int32_t, int32_t *))FuncaoVerdadeira(&d_pollp))(reqId, res);
    /* r==1 = ainda em andamento; qualquer outro = terminou (sucesso ou erro) */
    if (reqId == g_plus_req && r != 1) {
        if (res) *res = 0;                           /* async concluido com sucesso */
        if (g_plus_res) *(uint8_t *)g_plus_res = 1;  /* AUTORIZADO (tem Plus) */
        nfsr_log("np_plus: poll do Plus -> AUTORIZADO");
        g_plus_req = -1;                             /* nao repatchar reqId reciclado */
        return 0;
    }
    return r;
}

int InitNpPlusOnly(uint64_t base)
{
    g_slide = base;
    int n = 0;
    n += DesviarStub(base, STUB_CHECK_PLUS, (void *)&np_check_plus_dns, &d_plus);
    n += DesviarStub(base, STUB_POLL_ASYNC, (void *)&np_poll_plus_dns, &d_pollp);
    nfsr_logf("np_plus: %d/2 desvios (CheckPlus + PollAsync so p/ o Plus)", n);
    return n;
}
