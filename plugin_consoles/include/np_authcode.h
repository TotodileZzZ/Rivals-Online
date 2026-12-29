#pragma once
#include <stdint.h>
/* Desvia a libSceNpAuth para entregar um codigo de autorizacao falso sem a PSN.
   O jogo o leva ao nosso servidor (accounts.ea.com -> /connect/auth), que o aceita
   e devolve o token da EA. Devolve quantos desvios foram aplicados. */
int InitNpAuthCode(uint64_t base);
