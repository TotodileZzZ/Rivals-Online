/*
    np_netctl.c - NFSR

    O Rivals so libera o online se o ESTADO DE REDE estiver "conectado". A checagem
    de disponibilidade (eb6ba0) faz, nesta ordem:
        sceNetCtlGetState -> ret 0 E *state == 3   (antes de olhar a PSN)
        sceNpGetState     -> ret 0 E *state == 2
    A gente ja falava a PSN, mas deixava o estado de rede no valor REAL. Sem uma
    sessao de PSN de verdade, o estado do processo pode nao chegar a 3, e a
    disponibilidade cai no caminho de falha ("precisa de PSN") SEM nunca tentar a
    rede. Por isso: forcamos sceNetCtlGetState = 3 (a rede existe mesmo: FTP e o
    online do console funcionam) e sceNetCtlGetResult = sem erro.

    Stubs PLT do eboot 1.03 (confirmados por engenharia reversa):
      sceNetCtlGetState   215f4f0  <- eb6be1 (disponibilidade), 15f6fd6 (gerenciador)
      sceNetCtlGetResult  215fe70  <- 15f6a32 (gerenciador), 18dd00d (NetConn EA)
    GetInfo/GetNatInfo ficam reais (o jogo precisa do IP/NAT verdadeiros).
*/
#include <stdint.h>
#include <stdbool.h>
#include <GoldHEN/Common.h>
#include <orbis/libkernel.h>
#include "plugin_common.h"
#include "desvio_stub.h"
#include "np_netctl.h"
#include "observador.h"

#define STUB_NC_GET_STATE   0x215f4f0
#define STUB_NC_GET_RESULT  0x215fe70

static Desvio d_nc_state, d_nc_result;
static int g_logou = 0;

/* Forca "conectado" (3). Chama o real so para logar o valor verdadeiro uma vez,
   o que diz se o estado de rede era mesmo o que travava. */
static int nc_get_state(int32_t *state)
{
    QUEM_NOVO("sceNetCtlGetState");
    observar_estado();
    int32_t real_state = -1;
    int (*real)(int32_t *) = (int (*)(int32_t *))FuncaoVerdadeira(&d_nc_state);
    int rr = real ? real(&real_state) : -2;
    if (!g_logou) {
        nfsr_logf("netctl: GetState real ret=%d state=%d -> forcando 3", rr, (int)real_state);
        g_logou = 1;
    }
    if (state) *state = 3;   /* SCE_NET_CTL_STATE_IPOBTAINED (conectado) */
    return 0;
}

/* Resultado do ultimo evento de rede: sem erro, para a conexao nao abortar. */
static int nc_get_result(int32_t eventType, int32_t *errorCode)
{
    (void)eventType;
    if (errorCode) *errorCode = 0;
    return 0;
}

int InitNetCtl(uint64_t base)
{
    int n = 0;
    n += DesviarStub(base, STUB_NC_GET_STATE,  (void *)&nc_get_state,  &d_nc_state);
    n += DesviarStub(base, STUB_NC_GET_RESULT, (void *)&nc_get_result, &d_nc_result);
    nfsr_logf("netctl: %d/2 desvios aplicados", n);
    return n;
}
