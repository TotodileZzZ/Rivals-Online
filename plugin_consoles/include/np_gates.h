#pragma once
#include <stdint.h>
/* Faz o jogo acreditar que ha conta PSN conectada e online disponivel, desviando
   os stubs da libSceNpManager. Devolve quantos desvios foram aplicados. */
int InitNpGates(uint64_t base);
/* So o hook de PS Plus, pro modo "so DNS" (Teka cuida da identidade). */
int InitNpPlusOnly(uint64_t base);
