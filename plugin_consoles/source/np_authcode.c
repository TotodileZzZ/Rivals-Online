/*
    np_authcode.c - NFSR

    O PS4 pega um "ps4_ticket" (codigo de autorizacao) pela libSceNpAuth e o troca
    em accounts.ea.com/connect/auth por um token da EA, que entao vai no originLogin
    do Blaze (igual ao PC). Sem PSN isso falha. Aqui desviamos a libSceNpAuth para
    entregar um codigo falso; o nosso servidor aceita qualquer codigo.

    Alvos (stubs PLT do eboot 1.03):
      sceNpAuthCreateAsyncRequest  2160680 -> devolve um id de pedido falso (>0)
      sceNpAuthCreateRequest       2160070 -> idem (variante nao-async)
      sceNpAuthGetAuthorizationCode 2160080 -> escreve o codigo no buffer, issuer 0, ret 0
      sceNpAuthPollAsync           21606a0 -> *result = 0, ret 0 (pronto)
      sceNpAuthDeleteRequest       2160090 -> ret 0
      sceNpAuthAbortRequest        2160640 -> ret 0

    O codigo identifica o jogador (o jogo nem sempre manda o nome junto). Pode ser
    trocado por console em /data/GoldHEN/NFSR/conta.txt.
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
#include "np_authcode.h"
#include "observador.h"

#define STUB_CREATE_ASYNC   0x2160680
#define STUB_CREATE_REQ     0x2160070
#define STUB_GET_AUTHCODE   0x2160080
#define STUB_POLL_ASYNC     0x21606a0
#define STUB_DELETE_REQ     0x2160090
#define STUB_ABORT_REQ      0x2160640

#define FAKE_REQ_ID 0x4e46   /* "NF" */

static Desvio d_create_async, d_create_req, d_getcode, d_poll, d_del, d_abort;

static void ler_codigo(char out[128])
{
    strcpy(out, "NFSR-PS4");
    int fd = open(NFSR_DIR "/conta.txt", O_RDONLY);
    if (fd >= 0) {
        char t[128];
        ssize_t n = read(fd, t, sizeof(t) - 1);
        close(fd);
        if (n > 0) {
            t[n] = 0;
            for (ssize_t i = 0; i < n; i++)
                if (t[i] == '\n' || t[i] == '\r') { t[i] = 0; break; }
            if (t[0]) { strncpy(out, t, 127); out[127] = 0; }
        }
    }
}

static int auth_create_async(void *param)  { (void)param; QUEM("sceNpAuthCreateAsyncRequest"); return FAKE_REQ_ID; }
static int auth_create_req(void *param)     { (void)param; QUEM("sceNpAuthCreateRequest"); return FAKE_REQ_ID; }

/* sceNpAuthGetAuthorizationCode(reqId, param, OrbisNpAuthorizationCode* code, int* issuer) */
static int auth_get_code(int32_t reqId, void *param, char *code, int32_t *issuer)
{
    (void)reqId; (void)param;
    if (code) {
        char c[128];
        ler_codigo(c);
        memset(code, 0, 128);
        strncpy(code, c, 127);
    }
    if (issuer) *issuer = 0;
    QUEM("sceNpAuthGetAuthorizationCode (codigo falso)");
    return 0;
}

static int auth_poll(int32_t reqId, int32_t *result)
{
    (void)reqId;
    if (result) *result = 0;   /* terminou com sucesso */
    QUEM("sceNpAuthPollAsync");
    return 0;                  /* 0 = concluido */
}

static int auth_delete(int32_t reqId) { (void)reqId; QUEM("sceNpAuthDeleteRequest"); return 0; }
static int auth_abort(int32_t reqId)  { (void)reqId; QUEM("sceNpAuthAbortRequest"); return 0; }

int InitNpAuthCode(uint64_t base)
{
    int n = 0;
    n += DesviarStub(base, STUB_CREATE_ASYNC, (void *)&auth_create_async, &d_create_async);
    n += DesviarStub(base, STUB_CREATE_REQ,   (void *)&auth_create_req,   &d_create_req);
    n += DesviarStub(base, STUB_GET_AUTHCODE, (void *)&auth_get_code,     &d_getcode);
    n += DesviarStub(base, STUB_POLL_ASYNC,   (void *)&auth_poll,         &d_poll);
    n += DesviarStub(base, STUB_DELETE_REQ,   (void *)&auth_delete,       &d_del);
    n += DesviarStub(base, STUB_ABORT_REQ,    (void *)&auth_abort,        &d_abort);
    nfsr_logf("np_authcode: %d/6 desvios aplicados", n);
    return n;
}
