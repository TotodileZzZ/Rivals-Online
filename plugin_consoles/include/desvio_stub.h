#pragma once
#include <stdint.h>
#include <stdbool.h>

/* Desvio de uma funcao do sistema chamada pelo jogo (ver desvio_stub.c). */
typedef struct {
    void **slot;        /* onde o sistema guarda o endereco da funcao verdadeira */
    void *pendente;     /* valor do slot enquanto ela ainda nao foi ligada       */
    void *ligar;        /* caminho que liga e chama a verdadeira nesse caso      */
} Desvio;

/* Faz o stub em base+stub_va saltar para "nossa". So mexe se o stub tiver o formato
   esperado; devolve false (sem alterar nada) se nao tiver. */
bool DesviarStub(uint64_t base, uint64_t stub_va, void *nossa, Desvio *d);

/* A funcao verdadeira, para ser chamada de dentro da nossa. */
void *FuncaoVerdadeira(const Desvio *d);
