/*
    plugin_common.h - NFSR (Need for Speed Rivals, servidor privado PS4/PS5)

    Base do plugin: achar o endereco do eboot, log em klog e em arquivo, e ler
    um numero/IP de um arquivo de config (para apontar o servidor sem recompilar).
*/
#pragma once
#include <stdint.h>
#include <stdbool.h>

#define PLUGIN_NAME "NFSR"
#define TITLEID_US  "CUSA00113"   /* Need for Speed Rivals NA (o do PS4 do usuario) */
#define TITLEID_EU  "CUSA00114"   /* variante EU, por garantia */

/* pasta de dados/config/log no console */
#define NFSR_DIR     "/data/GoldHEN/NFSR"
#define LOG_ONLINE   NFSR_DIR "/debug.txt"
#define CFG_SERVER   NFSR_DIR "/server.txt"   /* 1 linha: IP do nosso servidor (ex.: 192.168.3.19) */

/* IP padrao do servidor se o arquivo de config nao existir (PC do usuario) */
#define SERVER_IP_PADRAO "192.168.3.9"

#define final_printf(a, args...) klog("[" PLUGIN_NAME "] " a, ##args)

uint64_t get_base_address(void);
bool     file_exists(const char *filename);

/* log em arquivo (append); sempre ligado para facilitar a 1a depuracao no console */
void nfsr_log(const char *msg);
void nfsr_logf(const char *fmt, ...);

/* le o IP do servidor do arquivo de config (ou o padrao). Devolve em net order
   util para OrbisNetInAddr; tambem preenche 'texto' (pode ser NULL). */
uint32_t servidor_ip_be(char *texto, int texto_len);

/* 2o numero de server.txt ("IP PORTA"): porta do login no lugar da 443; 0 = nao muda */
uint16_t servidor_porta443(void);
