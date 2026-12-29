#pragma once
#include <stdint.h>
/* Fura o portao de ESTADO DE REDE do Rivals. A checagem de disponibilidade do
   front-end (eb6ba0) so segue se sceNetCtlGetState devolver ret 0 E *state == 3
   (IP obtido/conectado); o gerenciador 15f6fd6 tambem exige GetState ret 0.
   Sem PSN real o estado do processo pode nao chegar a 3, travando tudo ANTES de
   qualquer rede. Forcamos "conectado" (3). Devolve quantos desvios aplicou. */
int InitNetCtl(uint64_t base);
