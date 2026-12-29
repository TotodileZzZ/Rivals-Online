#!/usr/bin/env python3
"""
nfsr_server.py - sobe o servidor completo do Need for Speed Rivals:
  - Blaze + redirector (TurboRivals/tls_terminator) em 42127/14219 e QoS 17502/3
  - Nucleus (nucleus.py) em 443, para o login do PS4

Uso:   python nfsr_server.py --public-ip <IP deste computador>
Como servico no Linux: ver servico/rivals.service. Se a 443 ja estiver ocupada (ou para nao
precisar de administrador), use --nucleus-port 17443 e escreva "IP 17443" no server.txt dos consoles.
"""
from __future__ import annotations
import argparse, os, signal, subprocess, sys, time
from pathlib import Path

ROOT = Path(__file__).resolve().parent
TR = ROOT.parent / "terceiros" / "TurboRivals" / "proto-lab" / "tls_terminator.py"
PKI = ROOT / "pki"


HOSTS = ["gosredirector.ea.com", "accounts.ea.com", "gateway.ea.com", "signin.ea.com"]


def garante_certificados():
    """Na primeira vez cria um certificado proprio para cada endereco (fica so nesta maquina)."""
    falta = [h for h in HOSTS if not (PKI / h / "server.der").exists()]
    if not falta: return
    sys.path.insert(0, str(TR.parent))
    import make_stub_cert
    for h in falta:
        make_stub_cert.generate(PKI / h, h, 1024, 7300)
        print("certificado criado:", h)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--public-ip", required=True, help="IP deste servidor na rede (o que o console alcanca)")
    ap.add_argument("--nucleus-ip", default="0.0.0.0")
    ap.add_argument("--nucleus-port", type=int, default=443)
    ap.add_argument("--data-dir", default=str(ROOT / "dados"))
    ap.add_argument("--ponte", action="store_true", help="o UDP entre os jogadores passa por este servidor (UDP 3659 e 6000; so 2 jogadores)")
    args = ap.parse_args()
    if args.ponte: os.environ["NFSR_PONTE"] = args.public_ip

    garante_certificados()
    gos = PKI / "gosredirector.ea.com"
    blaze = [sys.executable, "-X", "utf8", "-u", str(TR),
             "--cert", str(gos / "server.der"), "--key", str(gos / "server.key"),
             "--public-ip", args.public_ip, "--redirect-ip", args.public_ip,
             "--blaze-host", "gosredirector.ea.com", "--entitlements", "online",
             "--data-dir", args.data_dir, "--no-capture"]
    nucleus = [sys.executable, "-X", "utf8", "-u", str(ROOT / "nucleus.py"),
               "--bind-ip", args.nucleus_ip, "--port", str(args.nucleus_port), "--pki", str(PKI)]

    print("Blaze/redirector:", " ".join(blaze[4:]))
    print("Nucleus:", " ".join(nucleus[4:]))
    procs = [subprocess.Popen(blaze), subprocess.Popen(nucleus)]

    def parar(*_):
        for p in procs:
            try: p.terminate()
            except Exception: pass
    signal.signal(signal.SIGINT, parar)
    signal.signal(signal.SIGTERM, parar)
    try:
        while all(p.poll() is None for p in procs):
            time.sleep(1)
    finally:
        parar()
        for p in procs:
            try: p.wait(timeout=5)
            except Exception: pass
    print("servidor encerrado")


if __name__ == "__main__":
    main()
