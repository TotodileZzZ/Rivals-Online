#!/usr/bin/env python3
"""
nucleus.py - NFSR (servidor privado do Need for Speed Rivals, lado PS4)

O PC usa so o Blaze (gosredirector) e o TurboRivals cobre isso. O PS4 tem um passo
a mais: o login Nucleus. Ele pega um ps4_ticket pela PSN (o plugin entrega um falso),
troca em accounts.ea.com por um codigo e depois por um token da EA, e so entao faz o
originLogin no Blaze. Este servidor fica no lugar de accounts/gateway/signin.ea.com.

Reaproveita a TLS (ProtoSSL, RC4-SHA, truque do OID rsaEncryption) do TurboRivals.
Escolhe o certificado pelo SNI do ClientHello; sem SNI, usa accounts.ea.com.

Objetivo da 1a versao: deixar o jogo passar do login e registrar no log o formato
REAL dos pedidos (so a captura do console confirma os campos exatos).
"""
from __future__ import annotations
import argparse, json, socket, struct, sys, threading, time
from pathlib import Path
from urllib.parse import unquote

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT.parent / "terceiros" / "TurboRivals" / "proto-lab"))
import tls_terminator as tls  # noqa: E402

HOSTS = ["accounts.ea.com", "gateway.ea.com", "signin.ea.com", "gosredirector.ea.com"]


def carregar_certs(pki: Path):
    certs = {}
    for h in HOSTS:
        d = pki / h
        if (d / "server.der").exists():
            n, dd, k = tls.load_rsa_priv(d / "server.key")
            certs[h] = {"der": (d / "server.der").read_bytes(), "rsa": (n, dd, k)}
    return certs


def ler_sni(client_hello: bytes) -> str | None:
    """Le o server_name (SNI) de um ClientHello (com cabecalho de handshake de 4 B)."""
    try:
        p = 4 + 2 + 32                      # htype+len, versao, random
        p += 1 + client_hello[p]            # session_id
        p += 2 + struct.unpack_from(">H", client_hello, p)[0]   # cipher suites
        p += 1 + client_hello[p]            # compression
        if p + 2 > len(client_hello):
            return None
        ext_end = p + 2 + struct.unpack_from(">H", client_hello, p)[0]
        p += 2
        while p + 4 <= ext_end:
            etype, elen = struct.unpack_from(">HH", client_hello, p)
            p += 4
            if etype == 0:                  # server_name
                # server_name_list: len(2), entry: type(1), len(2), host
                hlen = struct.unpack_from(">H", client_hello, p + 3)[0]
                return client_hello[p + 5:p + 5 + hlen].decode("ascii", "replace")
            p += elen
    except Exception:
        return None
    return None


# ---------------------------------------------------------------- respostas Nucleus
def resposta_json(obj, status="200 OK"):
    corpo = json.dumps(obj).encode()
    cab = (f"HTTP/1.1 {status}\r\nContent-Type: application/json\r\n"
           f"Content-Length: {len(corpo)}\r\nConnection: keep-alive\r\n"
           f"X-Application-Key: NFSR\r\n\r\n").encode()
    return cab + corpo


def rota(metodo: str, caminho: str, corpo: bytes, log):
    base = caminho.split("?", 1)[0]
    qs = caminho.split("?", 1)[1] if "?" in caminho else ""
    log(f"    nucleus {metodo} {caminho}")
    if corpo:
        log(f"    corpo: {corpo[:400].decode('latin1')}")

    # 1) troca do ps4_ticket por um codigo de autorizacao
    if base.endswith("/connect/auth"):
        # EA devolve o code num header Location (redirect) OU no corpo. Damos os dois.
        code = "NFSR_CODE"
        corpo_r = resposta_json({"code": code})
        # muitos clientes leem o code do Location: <redirect_uri>?code=...
        red = ""
        for kv in qs.split("&"):
            if kv.startswith("redirect_uri="):
                red = unquote(kv.split("=", 1)[1])   # DECODIFICA: http%3A%2F%2F... -> http://...
        loc = f"{red}?code={code}" if red else f"http://127.0.0.1/success?code={code}"
        # O jogo (NucleusSDK) EXIGE status 302 e le o 'code' do header Location
        # (confirmado no binario: "302 (Redirect) expected..."). O Location precisa ser
        # o redirect_uri DECODIFICADO + ?code=..., senao o strncmp do jogo com o proprio
        # redirect_uri falha. O jogo seta rmax=0, entao o ProtoHttp NAO segue o 302.
        cab = (f"HTTP/1.1 302 Found\r\nLocation: {loc}\r\n"
               f"Content-Length: 0\r\nConnection: keep-alive\r\n\r\n").encode()
        return cab

    # 2) troca do codigo por um token de acesso
    if base.endswith("/connect/token"):
        return resposta_json({
            "access_token": "NFSR_ACCESS_TOKEN",
            "token_type": "Bearer",
            "expires_in": 3600,
            "refresh_token": "NFSR_REFRESH",
            "id_token": "NFSR_ID",
        })

    # 3) informacoes do token / identidade
    if base.endswith("/connect/tokeninfo"):
        # O parser do jogo (1a6ea50) EXIGE: /client_id, /scope, /expires_in (num),
        # /pid_id (num), /pid_type (str) e /user_id (num). Sem /user_id ele loga
        # "Failed to parse response Json for field: /user_id" e o login NAO avanca.
        return resposta_json({
            "pid_id": 1000000001, "pid_type": "NUCLEUS", "user_id": 1000000001,
            "client_id": "NFS14_PS4", "scope": "basic.identity signin",
            "expires_in": 3600, "persona_id": 1000000002, "is_underage": False,
        })

    if "/proxy/identity/pids/me/personas" in base:
        return resposta_json({"personas": {"persona": [{
            "personaId": 1000000002, "pidId": 1000000001,
            "displayName": "NFSRPlayer", "name": "NFSRPlayer",
            "namespaceName": "ps3", "isVisible": True, "status": "ACTIVE",
        }]}})

    if "/proxy/identity/pids/me" in base:
        return resposta_json({"pid": {
            "pidId": 1000000001, "email": "nfsr@local", "status": "ACTIVE",
            "dob": "1990-01-01", "country": "US", "anonymousPid": False,
        }})

    if "/entitlements" in base:
        return resposta_json({"entitlements": {"entitlement": [{
            "entitlementId": 1, "entitlementTag": "ONLINE_ACCESS", "groupName": "NFS14PC",
            "status": "ACTIVE", "entitlementType": "DEFAULT",
        }]}})

    return resposta_json({}, "200 OK")


# ---------------------------------------------------------------- TLS + HTTP
def atende(conn, addr, certs, default_host, log):
    w = tls.Wire(conn)
    try:
        conn.settimeout(12)
        rtype, ver, ch = w.recv_record()
        if rtype != tls.RT_HANDSHAKE or not ch or ch[0] != tls.HS_CLIENT_HELLO:
            return
        sni = ler_sni(ch) or default_host
        cert = certs.get(sni) or certs.get(default_host) or next(iter(certs.values()))
        log(f"  conexao de {addr[0]}:{addr[1]}  SNI={sni}  cert={[k for k,v in certs.items() if v is cert]}")

        client_random, suites = tls.parse_client_hello(ch)
        transcript = ch
        server_random, sh = tls.build_server_hello()
        certmsg = tls.build_certificate(cert["der"])
        shd = tls.hs_msg(tls.HS_SERVER_HELLO_DONE, b"")
        for m in (sh, certmsg, shd):
            transcript += m
            w.send_record(tls.RT_HANDSHAKE, m)

        rtype, ver, cke = w.recv_record()
        if rtype != tls.RT_HANDSHAKE or cke[0] != tls.HS_CLIENT_KEY_EXCHANGE:
            return
        transcript += cke
        enc = cke[4:]
        enc = enc[2:] if len(enc) > cert["rsa"][2] else enc
        pre_master = tls.rsa_decrypt_pkcs1(enc, *cert["rsa"])
        master, cmac, smac, ckey, skey = tls.derive_keys(pre_master, client_random, server_random)

        rtype, ver, ccs = w.recv_record()
        if rtype != tls.RT_CCS:
            return
        w.activate_read(tls.RC4(ckey), cmac)
        rtype, ver, fin = w.recv_record()
        transcript_for_server = transcript + fin
        w.send_record(tls.RT_CCS, b"\x01")
        w.activate_write(tls.RC4(skey), smac)
        w.send_record(tls.RT_HANDSHAKE,
                      tls.hs_msg(tls.HS_FINISHED, tls.finished_verify(master, b"server finished", transcript_for_server)))

        # loop HTTP (keep-alive)
        conn.settimeout(30)
        buf = b""
        while True:
            try:
                rtype, ver, app = w.recv_record()
            except Exception:
                break
            if rtype != tls.RT_APPDATA:
                continue
            buf += app
            while b"\r\n\r\n" in buf:
                head, resto = buf.split(b"\r\n\r\n", 1)
                linha = head.split(b"\r\n", 1)[0].decode("latin1")
                partes = linha.split(" ")
                metodo = partes[0] if partes else "GET"
                caminho = partes[1] if len(partes) > 1 else "/"
                clen = 0
                for h in head.split(b"\r\n"):
                    if h.lower().startswith(b"content-length:"):
                        clen = int(h.split(b":", 1)[1])
                if len(resto) < clen:
                    break
                corpo = resto[:clen]
                buf = resto[clen:]
                try:
                    resp = rota(metodo, caminho, corpo, log)
                    w.send_record(tls.RT_APPDATA, resp)
                except Exception as e:
                    log(f"    erro na rota: {e!r}")
                    return
    except Exception as e:
        log(f"  conexao caiu: {e!r}")
    finally:
        try: conn.close()
        except OSError: pass


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--bind-ip", default="0.0.0.0")
    ap.add_argument("--port", type=int, default=443)
    ap.add_argument("--pki", type=Path, default=ROOT / "pki")
    ap.add_argument("--default-host", default="accounts.ea.com")
    ap.add_argument("--log", type=Path, default=ROOT / "logs" / "nucleus.log")
    args = ap.parse_args()

    certs = carregar_certs(args.pki)
    if not certs:
        print("sem certificados em", args.pki, "(rode make_stub_cert por host)"); return 2
    args.log.parent.mkdir(parents=True, exist_ok=True)
    lock = threading.Lock()

    def log(msg):
        linha = f"{time.strftime('%H:%M:%S')} {msg}"
        with lock:
            print(linha, flush=True)
            with open(args.log, "a", encoding="utf8") as f:
                f.write(linha + "\n")

    s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind((args.bind_ip, args.port))
    s.listen(16)
    log(f"nucleus no ar em {args.bind_ip}:{args.port}  hosts={list(certs)}")
    while True:
        conn, addr = s.accept()
        threading.Thread(target=atende, args=(conn, addr, certs, args.default_host, log), daemon=True).start()


if __name__ == "__main__":
    sys.exit(main())
