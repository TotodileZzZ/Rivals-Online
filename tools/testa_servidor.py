"""Faz o papel do jogo contra um servidor ja ligado. Uso: testa_servidor.py IP PORTA_DO_LOGIN   (ex.: 127.0.0.1 17443)"""
import os, sys
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); H, PL = sys.argv[1], int(sys.argv[2])
sys.path[:0] = [R + '/tools', R + '/terceiros/TurboRivals/proto-lab', R + '/terceiros/TurboRivals/tests']
from pathlib import Path
from fake_game import FakeGame
import testa_nucleus as tn
K = Path(R + '/servidor/pki/gosredirector.ea.com/server.key')
r = FakeGame(H, 42127, K); print('redirecionador', len(r.rpc(5, 1).payload), 'B'); r.close()
g = FakeGame(H, 14219, K); g.sock.settimeout(8)
for n, c, k in (('preAuth', 9, 7), ('ping', 9, 2), ('login', 1, 152), ('postAuth', 9, 8)): print(n, len(g.rpc(c, k).payload), 'B')
g.close()
c = tn.Cli(H, PL, tn.PKI / 'server.key')
for m, p, b in (('POST', '/connect/auth?response_type=code&redirect_uri=nfs://auth', b'ps4_ticket=X'), ('POST', '/connect/token', b'x=1'), ('GET', '/connect/tokeninfo?access_token=A', b'')):
    print(m, p.split('?')[0], c.http(m, p, b)[0])
print('TUDO OK')
