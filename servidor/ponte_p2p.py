"""
ponte_p2p.py - intermediario da ligacao direta (UDP) entre os consoles

O servidor se anuncia no lugar de cada jogador. Na primeira tentativa o jogo IGNORA a porta
anunciada e usa as fixas (3659 jogo, 6000 voz; visto no PS5 em 29/12/2026), entao a ponte
escuta nessas portas e repassa para o OUTRO jogador, saindo pela mesma porta.

Limite: so 2 jogadores por vez, reconhecidos pelo IP. Os dois mais recentes sao o par.
"""
import select, socket, struct, threading, time

PORTAS = (3659, 6000)


def _num(ip): return struct.unpack(">I", socket.inet_aton(ip))[0]


class Ponte:
    def __init__(self, ip_publico, portas=PORTAS, bind="0.0.0.0"):
        self.ip, self.portas, self.bind = _num(ip_publico), portas, bind
        self.visto, self.real, self.vistos, self.cont = {}, {}, {}, {}
        self.trava, self.soc, self.t0 = threading.Lock(), {}, time.time()
        print(f"  [ponte] ligada: jogadores anunciados como {ip_publico}")

    def _abrir(self):
        for p in self.portas:
            s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.bind((self.bind, p)); s.setblocking(False)
            if hasattr(socket, "SIO_UDP_CONNRESET"): s.ioctl(socket.SIO_UDP_CONNRESET, False)
            self.soc[s] = p
        print(f"  [ponte] escutando UDP {self.portas}")
        threading.Thread(target=self._laco, daemon=True).start()
        threading.Thread(target=self._resumo, daemon=True).start()

    def endereco(self, ip, a):
        """(exip, export, inip, inport, maci) do jogador -> o mesmo, com o IP da ponte."""
        with self.trava:
            if not self.soc: self._abrir()
            if ip not in self.visto: print(f"  [ponte] jogador {ip} porta {a[1]}")
            self.visto.setdefault(ip, time.time())
        return (self.ip, self.portas[0], self.ip, self.portas[0], a[4])

    def entrou(self, ip):
        """Conexao nova do jogador: passa a ser um dos dois mais recentes, com os contadores zerados."""
        with self.trava:
            if ip in self.visto: self.visto[ip] = time.time()
            for k in [k for k in self.vistos if ip in k]: del self.vistos[k]
            for k in [k for k in self.real if k[0] == ip]: del self.real[k]

    def _outro(self, ip):
        par = [i for i, _ in sorted(self.visto.items(), key=lambda x: -x[1])[:2]]
        return next((i for i in par if i != ip), None) if ip in par else None

    def _laco(self):
        while True:
            for s in select.select(list(self.soc), [], [], .5)[0]:
                try: dados, (ip, porta) = s.recvfrom(4096)
                except OSError: continue
                p = self.soc[s]; para = self._outro(ip); k = (ip, para, p)
                n = self.vistos[k] = self.vistos.get(k, 0) + 1
                if n <= 12 or n in (100, 1000):
                    print(f"  [ponte] {time.time() - self.t0:8.2f} {ip}:{porta} -> {para}:{p} no {n}, {len(dados)} B {dados[:48].hex()}")
                self.real[(ip, p)] = porta
                if para is None: continue
                try: s.sendto(dados, (para, self.real.get((para, p), p)))
                except OSError as e: print(f"  [ponte] envio para {para} falhou: {e}"); continue
                c = self.cont.setdefault(k, [0, 0]); c[0] += 1; c[1] += len(dados)

    def _resumo(self):
        while True:
            time.sleep(10); c, self.cont = self.cont, {}
            if c: print("  [ponte] ultimos 10 s: " + " ; ".join(f"{a} -> {b}:{p} {n} pacotes, {t} B" for (a, b, p), (n, t) in c.items()))
