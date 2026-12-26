"""A stand-in for Photon's servers on this Mac, only what net/photon.c uses: name server 4533, master 4530, game 4531 (127.0.0.1). Written from the client's side of the protocol: it proves the client's logic, not that Photon agrees."""
import socket, struct, threading, sys
lock = threading.RLock(); rooms = {}; lobby = set()
def S(x): x = x.encode(); return b's' + struct.pack('>H', len(x)) + x
def I(x): return b'i' + struct.pack('>i', x)
def B(x): return b'b' + bytes([x])
def O(x): return b'o' + bytes([x])
def H(d): return b'h' + struct.pack('>H', len(d)) + b''.join(k + v for k, v in d)
def A(l): return b'a' + struct.pack('>H', len(l)) + b''.join(struct.pack('>H', len(x)) + x.encode() for x in l)
def val(b, o):
    t = chr(b[o]); o += 1
    if t == '*': return None, o
    if t in 'bo': return b[o], o + 1
    if t == 'i': return struct.unpack_from('>i', b, o)[0], o + 4
    if t == 's': n = struct.unpack_from('>H', b, o)[0]; return b[o+2:o+2+n].decode(), o + 2 + n
    if t == 'x': n = struct.unpack_from('>i', b, o)[0]; return bytes(b[o+4:o+4+n]), o + 4 + n
    if t == 'a':
        n = struct.unpack_from('>H', b, o)[0]; o += 2; l = []
        for _ in range(n): k = struct.unpack_from('>H', b, o)[0]; l.append(b[o+2:o+2+k].decode()); o += 2 + k
        return l, o
    if t == 'h':
        n = struct.unpack_from('>H', b, o)[0]; o += 2; d = {}
        for _ in range(n): k, o = val(b, o); d[k], o = val(b, o)
        return d, o
    raise ValueError('type ' + t)
class Peer(threading.Thread):
    def __init__(s, c, kind): super().__init__(daemon=True); s.c = c; s.kind = kind; s.room = None; s.wl = threading.Lock(); s.start()
    def send(s, b):
        try:
            with s.wl: s.c.sendall(b'\xfb' + struct.pack('>I', len(b) + 7) + b'\0\1' + b)
        except OSError: pass
    def rep(s, op, ps=(), code=0, why=None): s.send(b'\xf3\x03' + bytes([op]) + struct.pack('>h', code) + (S(why) if why else b'*') + struct.pack('>H', len(ps)) + b''.join(bytes([k]) + v for k, v in ps))
    def ev(s, code, ps): s.send(b'\xf3\x04' + bytes([code]) + struct.pack('>H', len(ps)) + b''.join(bytes([k]) + v for k, v in ps))
    def need(s, n):
        o = b''
        while len(o) < n:
            c = s.c.recv(n - len(o))
            if not c: raise EOFError
            o += c
        return o
    def run(s):
        try:
            while 1:
                h = s.need(1)
                if h == b'\xf0': t = s.need(4); s.wl.acquire(); s.c.sendall(b'\xf0' + b'\0\0\0\1' + t); s.wl.release(); continue
                n = struct.unpack('>I', s.need(4))[0]; b = s.need(n - 5)[2:]
                if b[1] == 0: s.send(b'\xf3\x01\x00'); continue
                op = b[2]; k = struct.unpack_from('>H', b, 3)[0]; o = 5; p = {}
                for _ in range(k): key = b[o]; p[key], o = val(b, o + 1)
                assert o == len(b), 'bytes left over'
                with lock: s.op(op, p)
        except (EOFError, OSError): pass
        with lock: s.gone()
    def entry(s, name):
        r = rooms.get(name)
        return S(name) + (H([(B(252), B(len(r['who']))), (B(255), B(r['max'])), (B(253), O(1)), (S('x'), S('y'))]) if r and r['open'] and r['seen'] and r['who'] else H([(B(251), O(1))]))
    def tell(s, name):
        for l in list(lobby): l.ev(229, [(222, b'h\0\1' + s.entry(name))])
    def op(s, op, p):
        if op == 220: s.rep(220, [(210, A(['eu', 'us'])), (230, A(['127.0.0.1:4530', '127.0.0.1:4531']))])
        elif op == 230: s.rep(230, [(230, S('127.0.0.1:4530')), (221, S('token'))] if s.kind == 'name' else [])
        elif op == 229: lobby.add(s); s.rep(229); live = [r for r in rooms if rooms[r]['who'] and rooms[r]['open'] and rooms[r]['seen']]; s.ev(230, [(222, b'h' + struct.pack('>H', len(live)) + b''.join(s.entry(r) for r in live))])
        elif op in (226, 227) and s.kind == 'master':
            r = rooms.get(p[255])
            if op == 226 and (not r or not r['open'] or len(r['who']) >= r['max']): return s.rep(op, code=32758, why='Game does not exist')
            if op == 227 and r and r['who']: return s.rep(op, code=32766, why='A game with the specified id already exist.')
            s.rep(op, [(230, S('127.0.0.1:4531')), (255, S(p[255]))])
        elif op in (226, 227):
            if op == 227: rooms[p[255]] = {'who': {}, 'max': p[248][255], 'open': 1, 'next': 1, 'seen': p[248][254]}
            r = rooms[p[255]]; s.room = p[255]; s.id = r['next']; r['next'] += 1; s.name = p[249][255]
            s.rep(op, [(254, I(s.id)), (249, H([(I(i), H([(B(255), S(q.name))])) for i, q in r['who'].items()])), (248, H([(B(255), B(r['max']))]))]); r['who'][s.id] = s
            for q in r['who'].values(): q.ev(255, [(254, I(s.id)), (249, H([(B(255), S(s.name))])), (252, b'n' + struct.pack('>i', len(r['who'])) + b''.join(struct.pack('>i', i) for i in r['who']))])
            s.tell(s.room)
        elif op == 253: [q.ev(p[244], [(254, I(s.id)), (245, b'x' + struct.pack('>i', len(p[245])) + p[245])]) for q in rooms[s.room]['who'].values() if q is not s]
        elif op == 252: rooms[s.room]['open'] = p[251].get(253, 1); s.rep(252); s.tell(s.room)
        elif op == 254: s.gone(); s.rep(254)
        else: print('unknown step', op); s.rep(op, code=-1, why='unknown')
    def gone(s):
        lobby.discard(s); r = rooms.get(s.room) if s.room else None
        if r and r['who'].pop(getattr(s, 'id', 0), None):
            for q in r['who'].values(): q.ev(254, [(254, I(s.id))])
            s.tell(s.room)
        s.room = None
def listen(port, kind):
    l = socket.socket(); l.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); l.bind(('127.0.0.1', port)); l.listen(16)
    while 1: c, _ = l.accept(); c.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1); Peer(c, kind)
for port, kind in ((4530, 'master'), (4531, 'game')): threading.Thread(target=listen, args=(port, kind), daemon=True).start()
listen(4533, 'name')
