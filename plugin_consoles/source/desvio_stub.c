/*
    desvio_stub.c - RB4DX (servidor privado, PS4 e PS5)

    O jogo chama as funcoes do sistema por stubs de 16 bytes:

        ff 25 disp32    jmp [rip+disp]    salta para o endereco guardado no slot
        68 idx32        push idx          so usado enquanto o slot nao tem a funcao:
        e9 rel32        jmp  PLT0         o sistema acha a funcao e grava o slot

    Antes trocavamos o endereco no slot. Isso so vale se o plugin entrar DEPOIS de o
    sistema preencher os slots, e a hora em que o plugin entra depende do carregador
    (GoldHEN no PS4, nexHEN no PS5). Aqui trocamos o proprio stub, que e codigo e o
    sistema nunca regrava. A funcao verdadeira e lida do slot na hora de chamar.
*/
#include <stdint.h>
#include <string.h>
#include <stdbool.h>
#include <GoldHEN/Common.h>
#include <orbis/libkernel.h>
#include "plugin_common.h"
#include "desvio_stub.h"

#define TAM_PAGINA 0x4000

/* jmp [rip+0] seguido do endereco: 14 bytes, alcanca qualquer lugar da memoria */
static void escrever_salto(uint8_t *onde, uint64_t destino)
{
    static const uint8_t jmp[6] = { 0xff, 0x25, 0x00, 0x00, 0x00, 0x00 };
    memcpy(onde, jmp, sizeof(jmp));
    memcpy(onde + sizeof(jmp), &destino, sizeof(destino));
}

bool DesviarStub(uint64_t base, uint64_t stub_va, void *nossa, Desvio *d)
{
    static uint8_t *livre = 0, *fim = 0;
    uint8_t *s = (uint8_t *)(base + stub_va);
    int32_t ate_slot, ate_plt0;

    if (s[0] != 0xff || s[1] != 0x25 || s[6] != 0x68 || s[11] != 0xe9) return false;
    memcpy(&ate_slot, s + 2, 4);
    memcpy(&ate_plt0, s + 12, 4);

    if (livre == fim) {
        void *p = 0;
        if (sceKernelMmap(0, TAM_PAGINA, VM_PROT_ALL, 0x1000 | 0x2, -1, 0, &p) < 0 || !p) return false;
        livre = (uint8_t *)p;
        fim = livre + TAM_PAGINA;
    }
    void *pagina = (void *)((uintptr_t)s & ~(uintptr_t)(TAM_PAGINA - 1));
    if (sceKernelMprotect(pagina, 2 * TAM_PAGINA, VM_PROT_ALL) < 0) return false;

    /* copia da segunda metade do stub: push idx ; jmp PLT0 */
    memcpy(livre, s + 6, 5);
    escrever_salto(livre + 5, (uint64_t)(s + 16 + ate_plt0));

    d->slot = (void **)(s + 6 + ate_slot);
    d->pendente = s + 6;
    d->ligar = livre;
    livre += 32;

    escrever_salto(s, (uint64_t)nossa);
    return true;
}

void *FuncaoVerdadeira(const Desvio *d)
{
    void *f = *(void *volatile *)d->slot;
    return f == d->pendente ? d->ligar : f;
}
