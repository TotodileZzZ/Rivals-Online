"""Confere: o codigo da sessao PSN mandado pelo dono chega a quem entra, DEPOIS do NotifyGameSetup."""
import sys, types, os
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'terceiros', 'TurboRivals', 'proto-lab'))
import blaze, lobby, tls_terminator as t
def quadro(cmd, campos): return types.SimpleNamespace(component=4, command=cmd, seq=1, msg_type=0, error=0, payload=blaze.encode_tdf(campos))
import inspect
args = types.SimpleNamespace(notify_comp=30722, gm_player_state=4, reply_msgtype=0x20, mm_fail=False, strict_avoid=False)
def cena(codigo, console=False):
    lb = lobby.Lobby(); t._LOBBY['lobby'] = lb
    S = []
    for i, ip in enumerate(('10.0.0.1', '10.0.0.2')):
        s = lobby.Session(ip, lambda b: None); s.uid = 100 + i; s.persona = f'J{i}'; s.lobby = lb; lb.sessions[s.uid] = s; S.append(s)
    req = {'CRIT': [], 'GVER': 'x'}
    t._resolve_matchmaking(lb, args, S[0], 1, req); g = next(iter(lb.games.values())); g.params['attributes']['gameMembershipRequirements'] = 'Public'; g.state = blaze.GAME_STATE.get('IN_GAME', 131)
    if codigo is not None:
        f = quadro(26, [blaze.f_int('GID', g.gid), blaze.f_str('NPSI', codigo)])
        assert t._dispatch_blaze(f, args, S[0]) is not None
        t._after_reply(f, args, S[0])
    S[1].console = console
    out = t._resolve_matchmaking(lb, args, S[1], 2, req)
    r = []
    for s, b in out:
        fr = blaze.Fire2.decode(b); fr = fr[0] if isinstance(fr, tuple) else fr
        if s is S[1] and fr.component == 4: r.append((fr.command, {a.strip(): v for a, _, v in blaze.decode_tdf(fr.payload)}.get('NPSI')))
    return r
a, b, c, d = cena('ABC123'), cena(''), cena(None), cena(None, True)
print(a, b, c, d); assert d == [(20, None), (115, 'INVALID')]; assert a == [(20, None), (115, 'ABC123')] and b == [(20, None), (115, 'INVALID')] and c == [(20, None)]; print('TUDO OK')
