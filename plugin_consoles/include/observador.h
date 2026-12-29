#pragma once
#include <stdint.h>
/* Registro de diagnostico: quem chama cada funcao da PSN, estado da conexao da EA
   e avisos mostrados na tela. So observa, nao muda o que o jogo faz. */
int  InitObservador(uint64_t base);
int  InitMalha(uint64_t base);     /* ligacao direta entre jogadores (malha.c) */
void observar_estado(void);                                   /* chamar sempre que der (barato) */
void quem_chamou(const char *nome, void *ret, int sempre);    /* sempre=0: so chamador novo */
#define QUEM(nome)      quem_chamou(nome, __builtin_return_address(0), 1)
#define QUEM_NOVO(nome) quem_chamou(nome, __builtin_return_address(0), 0)
