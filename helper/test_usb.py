"""Tests the helper's USB access against Linux itself: a simulated S61 on a virtual USB port (USB/IP).

  sudo python3 test_usb.py PROGRAM...

PROGRAM is test_usb.c, built, with anything needed to run it before it. Needs the vhci_hcd and usbhid kernel modules. No
MPC, keyboard or usbip tools needed. test.sh runs this when it can.
"""
import glob
import os
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time

VHCI = "/sys/devices/platform/vhci_hcd.0"
DEVICE = bytes([18, 1, 0, 2, 0xEF, 2, 1, 64, 0xCC, 0x17, 0x20, 0x16, 0x59, 0, 1, 2, 3, 1])
# A vendor page with the sizes of the keyboard's reports: 51 and 24 bytes in; 80, 250 and 3 bytes out.
HID_REPORT = bytes([6, 1, 0xFF, 9, 1, 0xA1, 1, 0x15, 0, 0x26, 0xFF, 0, 0x75, 8]) + b"".join(
    bytes([0x85, rid, 9, 2, 0x96, n & 255, n >> 8, kind, 2])
    for rid, n, kind in ((1, 50, 0x81), (2, 23, 0x81), (0x80, 79, 0x91), (0x81, 249, 0x91), (0xA0, 2, 0x91))) + bytes([0xC0])


def interface(number, endpoints, cls, sub=0):
    return bytes([9, 4, number, 0, endpoints, cls, sub, 0, 0])


def endpoint(address, kind, packet, interval=0):
    return bytes([7, 5, address, kind]) + struct.pack("<H", packet) + bytes([interval])


# The S61's layout: audio control, MIDI, HID, screens, firmware update.
def configuration(packet):
    body = (bytes([8, 11, 0, 2, 1, 1, 0, 0]) + interface(0, 0, 1, 1) + interface(1, 2, 1, 3) + endpoint(1, 2, 512) + endpoint(0x81, 2, 512)
            + interface(2, 2, 3) + bytes([9, 0x21, 0x11, 1, 0, 1, 0x22]) + struct.pack("<H", len(HID_REPORT))
            + endpoint(0x82, 3, packet, 4) + endpoint(2, 3, packet, 4) + interface(3, 1, 0xFF) + endpoint(3, 2, 512) + interface(4, 0, 0xFE, 1))
    return bytes([9, 2]) + struct.pack("<H", 9 + len(body)) + bytes([5, 1, 0, 0x80, 240]) + body


class Keyboard:
    """A simulated S61 or S49. written holds the reports that the helper sent, screens the pictures that are complete, and transfer
    is the number of the picture transfer that the keyboard has not taken yet."""

    def __init__(self, stall_reads=0, packet=64, screen_delay=0.0, model=61):
        self.model = model
        self.device = DEVICE[:10] + bytes([{61: 0x20, 49: 0x10}[model]]) + DEVICE[11:]
        self.configuration = configuration(packet)
        self.written, self.reads, self.queue = [], [], []
        self.screens, self.picture, self.pieces, self.transfer, self.screen_delay = [], b"", 0, 0, screen_delay
        self.stall_reads = stall_reads
        self.fail_until = 0                                        # until this time every read fails
        self.lost = 0                                              # reports that no read was waiting for
        self.patient = True                                        # keep those for later
        self.most_reads = 0
        self.lock = threading.Lock()
        self.sock, theirs = socket.socketpair()
        for line in open(VHCI + "/status").read().splitlines()[1:]:
            hub, port, status = line.split()[:3]
            if hub == "hs" and int(status) == 4:
                break
        else:
            sys.exit("no free virtual USB port")
        self.port = int(port)
        with open(VHCI + "/attach", "w") as f:
            f.write(f"{self.port} {theirs.fileno()} {0x10001} 3")
        theirs.close()
        threading.Thread(target=self.serve, daemon=True).start()

    def unplug(self):
        with open(VHCI + "/detach", "w") as f:
            f.write(str(self.port))
        self.sock.close()

    def receive(self, n):
        data = b""
        while len(data) < n:
            part = self.sock.recv(n - len(data))
            if not part:
                raise OSError
            data += part
        return data

    def reply(self, seq, data=b"", status=0, length=None):
        self.sock.sendall(struct.pack(">IIIIIiiiiiQ", 3, seq, 0, 0, 0, status, len(data) if length is None else length, 0, -1, 0, 0) + data)

    def reply_late(self, seq, size):
        with self.lock:
            try:
                self.reply(seq, length=size)
                self.transfer = 0
            except OSError:
                pass

    def draw(self, data):
        """Take a piece of a picture. Its rows must be filled exactly and its end must be where the piece ends."""
        self.picture += data
        d, at, done = self.picture, 16, 0
        screen, width, rows = d[2], *struct.unpack(">HH", d[12:16])
        while at + 4 <= len(d):
            command, count = d[at], int.from_bytes(d[at + 1:at + 4], "big")
            at += 4 + (4 * count if command == 0 else 4 if command == 1 else 0)
            done += count if command < 3 else 0
            if command == 0x40:
                self.screens.append((screen, rows, len(d), d[0] == 0x84 and width == 480 and done == rows * 240 and at == len(d)))
                self.picture = b""
                return

    def control(self, setup):
        kind, request, value, index, size = struct.unpack("<BBHHH", setup)
        if request == 6:
            what = value >> 8
            if kind == 0x81 and what == 0x22:
                return HID_REPORT[:size]
            strings = {0: b"\x09\x04", 1: "Native Instruments".encode("utf-16le"), 2: f"KOMPLETE KONTROL S{self.model} MK2".encode("utf-16le")}
            text = strings.get(value & 255, "TEST".encode("utf-16le"))
            return {1: self.device, 2: self.configuration, 3: bytes([len(text) + 2, 3]) + text}[what][:size] if what in (1, 2, 3) else None
        return bytes(size) if kind & 0x80 else b""

    def serve(self):
        try:
            while True:
                command, seq, _, incoming, ep = struct.unpack(">IIIII", self.receive(20))
                rest = self.receive(28)
                if command == 2:                                   # cancel a transfer
                    target = struct.unpack(">I", rest[:4])[0]
                    with self.lock:
                        found = target in self.reads
                        if found:
                            self.reads.remove(target)
                        self.sock.sendall(struct.pack(">IIIIIi24x", 4, seq, 0, 0, 0, -104 if found else 0))
                    continue
                size = struct.unpack(">i", rest[4:8])[0]
                data = self.receive(size) if not incoming and size > 0 else b""
                with self.lock:
                    if ep == 0:
                        answer = self.control(rest[20:28])
                        if answer is None:
                            self.reply(seq, status=-32)
                        else:
                            self.reply(seq, answer if incoming else b"", length=None if incoming else size)
                    elif ep == 3:
                        self.draw(data)
                        self.pieces += 1
                        self.transfer = self.pieces
                        if self.screen_delay:
                            threading.Timer(self.screen_delay, self.reply_late, (seq, size)).start()
                        else:
                            self.reply(seq, length=size)
                            self.transfer = 0
                    elif incoming and ep == 2:
                        self.reads.append(seq)
                        self.most_reads = max(self.most_reads, len(self.reads))
                        self.flush()
                    elif ep == 2:
                        self.written.append(data)
                        self.reply(seq, length=size)
        except (OSError, ValueError):
            pass

    def flush(self):
        while self.reads and (self.stall_reads or time.monotonic() < self.fail_until):
            self.stall_reads = max(0, self.stall_reads - 1)
            self.reply(self.reads.pop(0), status=-71)              # a transmission error
        while self.reads and self.queue:
            self.reply(self.reads.pop(0), self.queue.pop(0))
        if self.queue and not self.patient:
            self.lost += len(self.queue)
            self.queue.clear()

    def send(self, report):
        with self.lock:
            self.queue.append(bytes(report))
            self.flush()

    def report(self, buttons=(), encoder=0, knobs=(0,) * 8, first_key=36):
        r = bytearray(51)
        r[0] = 1
        for b in buttons:
            r[1 + b // 8] |= 1 << b % 8
        r[10:26] = struct.pack("<8H", *knobs)
        r[30], r[31] = encoder, first_key
        self.send(r)

    def strip(self, position):
        r = bytearray(24)
        r[0] = 2
        r[7:9] = struct.pack("<H", position)
        self.send(r)

    def kinds(self):
        return [(w[0], len(w)) for w in self.written]


def wait_for(test, seconds=8):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if test():
            return True
        time.sleep(0.005)
    return False


def driver(number):
    for d in glob.glob("/sys/bus/usb/devices/*/idProduct"):
        if open(d).read().strip() in ("1620", "1610"):
            for i in glob.glob(os.path.dirname(d) + f"/*:1.{number}/driver"):
                return os.path.basename(os.readlink(i))
    return None


class Helper:
    def __init__(self, program, folder):
        self.midi, self.log = [], []
        self.p = subprocess.Popen(program, cwd=folder, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        for stream, lines in ((self.p.stdout, self.midi), (self.p.stderr, self.log)):
            threading.Thread(target=lambda s=stream, l=lines: [l.append(x.strip()) for x in s], daemon=True).start()

    def tell(self, *messages):
        for m in messages:
            self.p.stdin.write(m.hex() + "\n")
        self.p.stdin.flush()

    def logged(self, text):
        return sum(text in line for line in self.log)

    def cpu(self):
        return sum(int(x) for x in open(f"/proc/{self.p.pid}/stat").read().rsplit(")", 1)[1].split()[11:13])


bad = 0
LOG = "/tmp/s61helper.log"


def children(pid):
    return [int(x) for x in open(f"/proc/{pid}/task/{pid}/children").read().split()]


def expect(name, ok, detail=""):
    global bad
    bad += not ok
    print(("ok    " if ok else "FAIL  ") + name + ("" if ok else f": {detail}"), flush=True)


TAKE, GIVE = bytes([0xA0, 0, 0x10]), bytes([0xA0, 0x93, 0])
TAKEN = [(0xA0, 3), (0x80, 80), (0x81, 250)]


def sysex(body):
    return b"\xF0\x7DS61" + body + b"\xF7"


def text(slot, words):
    return bytes([32 + slot // 64, 32 + slot % 64, 32 + len(words)]) + words.encode()


def texts(*slots):
    return sysex(b"\x03" + b"".join(text(*s) for s in slots))


# The Mixer page with eight tracks: a picture that takes several transfers.
MIXER = [texts((0, "mixer"))] + [texts((1 + i, f"Track {i + 1}"), (9 + i, "3366cc"), (25 + i, str(100 * i)), (33 + i, "-3.2 dB"), (49 + i, f"Volume {i + 1}"),
                                        (57 + i, "-3.2 dB"), (65 + i, str(100 * i))) for i in range(8)]
KEYS = sysex(b"\x04" + bytes(60) + bytes([31]) + bytes(67))        # a light on middle C


def main(program, folder):
    program = [os.path.abspath(p) if os.path.exists(p) else p for p in program]
    h, k, guard = Helper(program, folder), None, []
    try:
        h.tell(sysex(b"\x01"), KEYS, bytes([0xB0, 18, 5]), *MIXER)
        time.sleep(0.3)
        k = Keyboard()
        expect("finds the keyboard when it is plugged in", wait_for(lambda: h.logged("reading /dev/bus/usb")), h.log)
        expect("takeover, lights and key lights arrive whole", wait_for(lambda: len(k.written) >= 3) and k.kinds()[-3:] == TAKEN
               and k.written[-3] == TAKE and k.written[-2][19] == 5 and k.written[-1][1 + 60 - 36] == 31, k.kinds())
        expect("and a picture for both screens", wait_for(lambda: len(k.screens) >= 2 and h.logged("first picture"))
               and {s[:2] for s in k.screens[:2]} == {(0, 272), (1, 272)} and all(s[3] for s in k.screens) and max(s[2] for s in k.screens) > 16384, (k.screens, h.log))
        expect("controls and screens are claimed side by side", (driver(2), driver(3)) == ("usbfs", "usbfs"), (driver(2), driver(3)))
        expect("MIDI stays with the system", driver(1) == "snd-usb-audio", driver(1))

        h.midi.clear()
        k.report()
        k.report([12])
        k.report()
        k.report(encoder=1)
        k.report(encoder=1, knobs=(80, 0, 0, 0, 0, 0, 0, 0))
        k.strip(512)
        k.strip(0)
        expect("buttons, encoder, knobs and touch strip", wait_for(lambda: len(h.midi) >= 6)
               and h.midi == ["+12", "-12", "cc100=1", "cc101=10", "cc111=63", "cc111=0"], h.midi)

        h.midi.clear()
        for i in range(400):
            k.report([9] if i % 2 == 0 else [], encoder=1, knobs=(80, 0, 0, 0, 0, 0, 0, 0))
        expect("400 fast reports, in order and none twice", wait_for(lambda: len(h.midi) >= 400) and h.midi == ["+9", "-9"] * 200, len(h.midi))
        h.midi.clear()
        k.patient = False
        h.p.send_signal(signal.SIGSTOP)                                           # the helper is held up
        for i in range(30):
            k.report([9] if i % 2 == 0 else [], encoder=1, knobs=(80, 0, 0, 0, 0, 0, 0, 0))
        time.sleep(0.1)
        h.p.send_signal(signal.SIGCONT)
        expect("30 reports while the helper is held up, none lost", wait_for(lambda: len(h.midi) >= 30) and h.midi == ["+9", "-9"] * 15 and k.lost == 0, (len(h.midi), k.lost))
        k.patient = True
        used = h.cpu()
        time.sleep(1)
        expect("rests when nothing happens", h.cpu() - used <= 5, h.cpu() - used)

        h.midi.clear()
        k.report([0], encoder=1, knobs=(80, 0, 0, 0, 0, 0, 0, 0))
        wait_for(lambda: "+0" in h.midi)
        k.unplug()
        expect("unplugged with a button down", wait_for(lambda: len(h.midi) >= 3) and h.midi == ["+0", "cc109=0", "-0"], h.midi)

        h.midi.clear()
        k = Keyboard(stall_reads=3, screen_delay=0.4)                             # each piece of a picture now takes this long
        expect("replugged: takeover and lights again", wait_for(lambda: len(k.written) >= 3) and k.kinds()[-3:] == TAKEN, k.kinds())
        wait_for(lambda: k.transfer)
        now = k.transfer
        k.report([11])
        expect("reads go on after transmission errors", wait_for(lambda: "+11" in h.midi) and h.logged("reading /dev") == 2, (h.midi, h.log))
        expect("a button does not wait for the screens", now and k.transfer == now, (now, k.transfer))
        k.written.clear()
        wait_for(lambda: k.transfer > now)
        now = k.transfer
        h.tell(bytes([0xB0, 18, 7]))
        expect("nor does a light", wait_for(lambda: k.kinds() == [(0x80, 80)]) and now and k.transfer == now, (k.kinds(), now, k.transfer))
        middle = k.transfer
        k.unplug()
        expect("unplugged in the middle of a picture", middle and wait_for(lambda: h.midi[-1:] == ["-11"]) and h.p.poll() is None, h.midi)

        k = Keyboard(packet=512)
        expect("another packet size", wait_for(lambda: len(k.written) >= 3) and k.kinds()[-3:] == TAKEN, (k.kinds(), h.log))
        h.midi.clear()
        k.report([13])
        expect("and its reports", wait_for(lambda: h.midi == ["+13"]), h.midi)
        wait_for(lambda: len(k.screens) >= 2)
        for name, seconds, again in (("half a second of transmission errors does not lose the keyboard", 0.5, 0), ("nor does the same again", 0.5, 0),
                                     ("two seconds do, and it comes back", 2, 1)):
            before = h.logged("reading /dev")
            with k.lock:
                k.fail_until = time.monotonic() + seconds
                k.flush()
            time.sleep(seconds + 0.1)
            h.midi.clear()
            k.report()
            k.report([15])
            expect(name, wait_for(lambda: "+15" in h.midi) and (h.logged("reading /dev") > before) == bool(again), (h.midi, h.log[-6:]))
            wait_for(lambda: k.written and k.kinds()[-1:] == [(0x81, 250)])

        h.p.send_signal(signal.SIGTERM)
        expect("stops when told", wait_for(lambda: h.p.poll() is not None) and h.p.returncode == 0, (h.p.returncode, h.log[-3:]))
        expect("turns the lights off and gives the controls back", k.kinds()[-3:] == [(0x80, 80), (0x81, 250), (0xA0, 3)]
               and k.written[-1] == GIVE and not any(k.written[-2][1:]), k.kinds())
        expect("gives both interfaces back to the system", wait_for(lambda: driver(2) == "usbhid") and driver(3) is None, (driver(2), driver(3)))

        for name, stop in (("a crash", signal.SIGFPE), ("being killed", signal.SIGKILL)):
            h = Helper(program, folder)
            h.tell(sysex(b"\x01"), KEYS)
            expect(f"before {name}: starts with the keyboard already there", wait_for(lambda: k.kinds()[-1:] == [(0x81, 250)] and k.written[-1][25] == 31), h.log)
            k.written.clear()
            h.p.send_signal(stop)
            h.p.wait()
            if stop == signal.SIGFPE:
                expect("after a crash the keys go dark and the controls go back", k.kinds()[-2:] == [(0x81, 250), (0xA0, 3)] and k.written[-1] == GIVE, k.kinds())
                expect("and so does the interface", wait_for(lambda: driver(2) == "usbhid"), driver(2))
        h = Helper(program, folder)
        h.tell(sysex(b"\x01"))
        expect("starts again after it was killed", wait_for(lambda: k.kinds()[-3:] == TAKEN), (k.kinds(), h.log))
        h.tell(sysex(b"\x02"))
        expect("gives the controls back when the script asks", wait_for(lambda: k.written[-1] == GIVE), k.kinds())
        k.unplug()
        wait_for(lambda: h.logged("keyboard gone"))
        k = Keyboard(model=49)
        h.tell(sysex(b"\x01"), sysex(b"\x04" + bytes([31]) * 128), *MIXER)
        expect("an S49 in its place is found", wait_for(lambda: h.logged(", S49") and (0x81, 250) in k.kinds()), h.log[-5:])
        expect("with 49 key lights", wait_for(lambda: k.written[-1][:1] == b"\x81" and k.written[-1][1:] == bytes([31]) * 49 + bytes(200)), k.kinds())
        expect("and both screens", wait_for(lambda: {s[0] for s in k.screens} == {0, 1}) and all(s[3] for s in k.screens), k.screens)
        expect("and goes on reading the buttons", (h.midi.clear(), k.report([14]), wait_for(lambda: h.midi[-1:] == ["+14"]))[2], h.midi)
        h.p.kill()
        h.p.wait()

        # As on the MPC: on its own, with its log in a file and a process that starts it again after a fault.
        def lines(words):
            return open(LOG).read().count(words)

        k.written.clear()
        subprocess.run(program + ["--detach"], cwd=folder, timeout=5, env={**os.environ, "S61_ALONE": "1"})
        guard = [int(p) for p in os.listdir("/proc") if p.isdigit() and os.path.exists(f"/proc/{p}/cmdline")
                 and open(f"/proc/{p}/cmdline").read().startswith(program[0] + "\0--detach")]
        guard = [p for p in guard if children(p)]
        expect("detached, one process watches over the helper", len(guard) == 1 and wait_for(lambda: lines("reading /dev/bus/usb") == 1), guard)
        first = children(guard[0])
        subprocess.run(program + ["--detach"], cwd=folder, timeout=5, env={**os.environ, "S61_ALONE": "1"})
        expect("a second start changes nothing", wait_for(lambda: lines("already running") == 1) and children(guard[0]) == first, open(LOG).read())
        os.kill(first[0], signal.SIGFPE)
        expect("a fault starts it again", wait_for(lambda: lines("reading /dev/bus/usb") == 2, 6) and children(guard[0]) not in ([], first)
               and lines("stopped by signal 08") == 1, open(LOG).read())
        os.kill(children(guard[0])[0], signal.SIGKILL)
        expect("and so does being killed", wait_for(lambda: lines("reading /dev/bus/usb") == 3, 6), open(LOG).read())
        os.kill(children(guard[0])[0], signal.SIGTERM)
        expect("a request to stop ends both", wait_for(lambda: not os.path.exists(f"/proc/{guard[0]}"), 6), open(LOG).read())
    finally:
        for p in guard:
            for pid in [p] + children(p) if os.path.exists(f"/proc/{p}") else []:
                os.kill(pid, signal.SIGKILL)
        h.p.kill()
        if k:
            k.unplug()
    print(f"{bad} failed" if bad else "all passed")
    return bad != 0


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as folder:
        sys.exit(main(sys.argv[1:], folder))
