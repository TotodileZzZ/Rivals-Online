#!/usr/bin/env python3
"""Sobe o nucleus.py em 127.0.0.1:8443 e simula o cliente ProtoSSL do PS4 trocando
o ps4_ticket por um token (connect/auth -> connect/token -> tokeninfo)."""
import os, socket, struct, subprocess, sys, time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TR = ROOT / "terceiros" / "TurboRivals" / "proto-lab"
sys.path.insert(0, str(TR))
import tls_terminator as tls

PKI = ROOT / "servidor" / "pki" / "accounts.ea.com"
PUB_E = 65537


def rsa_enc(msg, n, k):
    pad = bytes(b or 1 for b in os.urandom(k - 3 - len(msg)))
    blk = b"\x00\x02" + pad + b"\x00" + msg
    return pow(int.from_bytes(blk, "big"), PUB_E, n).to_bytes(k, "big")


class Cli:
    def __init__(self, host, port, key):
        n, _d, k = tls.load_rsa_priv(key)
        self.s = socket.create_connection((host, port), timeout=6)
        self.w = tls.Wire(self.s)
        cr = os.urandom(32)
        hello = (struct.pack(">H", 0x0301) + cr + b"\x00"
                 + struct.pack(">HH", 2, tls.CIPHER_RC4_SHA) + b"\x01\x00")
        ch = tls.hs_msg(tls.HS_CLIENT_HELLO, hello)
        self.w.record_version = 0x0300
        self.w.send_record(tls.RT_HANDSHAKE, ch)
        tr = ch
        reps = []
        while len(reps) < 3:
            rt, _v, b = self.w.recv_record()
            if rt != tls.RT_HANDSHAKE:
                raise ConnectionError(f"handshake, tipo {rt}")
            reps.append(b)
        sr = reps[0][6:38]; tr += b"".join(reps)
        pm = struct.pack(">H", 0x0301) + os.urandom(46)
        enc = rsa_enc(pm, n, k)
        cke = tls.hs_msg(tls.HS_CLIENT_KEY_EXCHANGE, struct.pack(">H", len(enc)) + enc)
        self.w.record_version = tls.VER_TLS11
        self.w.send_record(tls.RT_HANDSHAKE, cke); tr += cke
        master, cmac, smac, ckey, skey = tls.derive_keys(pm, cr, sr)
        self.w.send_record(tls.RT_CCS, b"\x01")
        self.w.activate_write(tls.RC4(ckey), cmac)
        fin = tls.hs_msg(tls.HS_FINISHED, tls.finished_verify(master, b"client finished", tr))
        self.w.send_record(tls.RT_HANDSHAKE, fin); tr += fin
        rt, _v, _ = self.w.recv_record()
        if rt != tls.RT_CCS:
            raise ConnectionError("esperava CCS")
        self.w.activate_read(tls.RC4(skey), smac)
        rt, _v, sfin = self.w.recv_record()
        if sfin[4:16] != tls.finished_verify(master, b"server finished", tr):
            raise ConnectionError("Finished do servidor nao confere")
        self.buf = b""

    def http(self, metodo, caminho, corpo=b"", host="accounts.ea.com"):
        req = (f"{metodo} {caminho} HTTP/1.1\r\nHost: {host}\r\n"
               f"User-Agent: ProtoHttp 1.1/DS (Kettle)\r\nContent-Length: {len(corpo)}\r\n"
               f"Connection: keep-alive\r\n\r\n").encode() + corpo
        self.w.send_record(tls.RT_APPDATA, req)
        while b"\r\n\r\n" not in self.buf:
            rt, _v, b = self.w.recv_record()
            if rt == tls.RT_APPDATA:
                self.buf += b
        head, resto = self.buf.split(b"\r\n\r\n", 1)
        clen = 0
        for h in head.split(b"\r\n"):
            if h.lower().startswith(b"content-length:"):
                clen = int(h.split(b":", 1)[1])
        while len(resto) < clen:
            rt, _v, b = self.w.recv_record()
            if rt == tls.RT_APPDATA:
                resto += b
        self.buf = resto[clen:]
        return head.split(b"\r\n", 1)[0].decode(), resto[:clen].decode("latin1")


def main():
    srv = subprocess.Popen([sys.executable, "-X", "utf8", "-u", str(ROOT / "servidor" / "nucleus.py"),
                            "--bind-ip", "127.0.0.1", "--port", "8443",
                            "--pki", str(ROOT / "servidor" / "pki")],
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    try:
        time.sleep(2.5)
        c = Cli("127.0.0.1", 8443, PKI / "server.key")
        print("TLS OK (certificado ProtoSSL aceito pelo cliente falso)")
        for m, p, b in [
            ("POST", "/connect/auth?response_type=code&client_id=NFS14_PS4&redirect_uri=nfs://auth&display=kettle", b"ps4_ticket=FAKE&ps4_env=np"),
            ("POST", "/connect/token", b"grant_type=authorization_code&code=NFSR_CODE"),
            ("GET",  "/connect/tokeninfo?access_token=NFSR_ACCESS_TOKEN", b""),
            ("GET",  "/proxy/identity/pids/me/personas", b""),
        ]:
            linha, corpo = c.http(m, p, b)
            print(f"  {m} {p.split('?')[0]} -> {linha} | {corpo[:160]}")
        c.s.close()
        print("OK: fluxo de login do console respondido")
    finally:
        srv.terminate()
        try: print(srv.communicate(timeout=3)[0].decode("latin1")[-600:])
        except Exception: pass


if __name__ == "__main__":
    main()
