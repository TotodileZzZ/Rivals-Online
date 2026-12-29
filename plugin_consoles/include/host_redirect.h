#pragma once
#include <stdint.h>
/* Faz os hosts da EA (gosredirector/accounts/gateway/demangler .ea.com) resolverem
   para o IP do nosso servidor (config em /data/GoldHEN/NFSR/server.txt).
   Devolve 1 se o desvio foi aplicado. */
int InitHostRedirect(uint64_t base);
