/*
    plugin_common.c - NFSR
*/
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stddef.h>
#include <stdbool.h>
#include <GoldHEN/Common.h>
#include <orbis/libkernel.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include "plugin_common.h"

static uint64_t base_address = 0;

uint64_t get_base_address(void)
{
    if (base_address != 0)
        return base_address;

    OrbisAppInfo appinfo;
    memset(&appinfo, 0, sizeof(appinfo));
    sceKernelGetAppInfo(0, &appinfo);
    if (appinfo.TitleId[0] != '\0') {
        if (strcmp(appinfo.TitleId, TITLEID_US) != 0 &&
            strcmp(appinfo.TitleId, TITLEID_EU) != 0) {
            final_printf("jogo nao e o Need for Speed Rivals (%s)\n", appinfo.TitleId);
            return 0;
        }
    }

    OrbisKernelModuleInfoEx info;
    for (int moduleId = 0; moduleId < 1024; moduleId++) {
        memset(&info, 0, sizeof(info));
        info.size = sizeof(info);
        if (sceKernelGetModuleInfoInternal(moduleId, &info) < 0)
            continue;
        if (strcmp(info.name, "eboot.bin") == 0) {
            base_address = (uint64_t)info.segmentInfo[0].address;
            break;
        }
    }
    return base_address;
}

bool file_exists(const char *filename)
{
    struct stat buff;
    return stat(filename, &buff) == 0;
}

void nfsr_log(const char *msg)
{
    /* uma escrita so por linha (ha varias threads), com o tempo desde a abertura */
    char l[420];
    int n = snprintf(l, sizeof(l), "%7u %s\n", (unsigned)(sceKernelGetProcessTime() / 1000), msg);
    if (n > (int)sizeof(l) - 1) n = sizeof(l) - 1;
    int fd = open(LOG_ONLINE, O_WRONLY | O_CREAT | O_APPEND, 0777);
    if (fd >= 0) {
        write(fd, l, n);
        close(fd);
    }
    final_printf("%s\n", msg);
}

void nfsr_logf(const char *fmt, ...)
{
    char m[384];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(m, sizeof(m), fmt, ap);
    va_end(ap);
    nfsr_log(m);
}

uint32_t servidor_ip_be(char *texto, int texto_len)
{
    char buf[64];
    strcpy(buf, SERVER_IP_PADRAO);

    int fd = open(CFG_SERVER, O_RDONLY);
    if (fd >= 0) {
        char tmp[64];
        ssize_t n = read(fd, tmp, sizeof(tmp) - 1);
        close(fd);
        if (n > 0) {
            tmp[n] = '\0';
            /* corta em espaco/nova linha */
            for (ssize_t i = 0; i < n; i++)
                if (tmp[i] == '\n' || tmp[i] == '\r' || tmp[i] == ' ') { tmp[i] = '\0'; break; }
            if (tmp[0]) strncpy(buf, tmp, sizeof(buf) - 1);
        }
    }

    if (texto && texto_len > 0) {
        strncpy(texto, buf, texto_len - 1);
        texto[texto_len - 1] = '\0';
    }

    /* parse A.B.C.D -> big-endian (network order) */
    unsigned a = 0, b = 0, c = 0, d = 0;
    sscanf(buf, "%u.%u.%u.%u", &a, &b, &c, &d);
    return (uint32_t)((a & 0xFF) | ((b & 0xFF) << 8) | ((c & 0xFF) << 16) | ((d & 0xFF) << 24));
}

uint16_t servidor_porta443(void)
{
    char t[64];
    unsigned porta = 0;
    int fd = open(CFG_SERVER, O_RDONLY);
    if (fd < 0) return 0;
    ssize_t n = read(fd, t, sizeof(t) - 1);
    close(fd);
    if (n <= 0) return 0;
    t[n] = 0;
    char *p = strchr(t, ' ');
    if (!p) return 0;
    while (*p == ' ') p++;
    for (; *p >= '0' && *p <= '9' && porta < 70000; p++) porta = porta * 10 + (unsigned)(*p - '0');
    return porta > 0 && porta < 65536 ? (uint16_t)porta : 0;
}
