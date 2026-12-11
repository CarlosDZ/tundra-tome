import fcntl
import os
import pty
import re
import select
import signal
import struct
import sys
import termios
import time

ESC = re.compile(rb"\x1b\[[0-9;?<>=]*[ -/]*[@-~]|\x1b\][^\x07\x1b]*(\x07|\x1b\\)|\x1b[()][0-9A-Za-z]|\x1b[=>]")
TOME = os.path.abspath("tome")
TMP = os.environ["TOME_TMP"]
fails = 0


def check(cond, desc, tty=None):
    global fails
    if cond:
        print("ok - " + desc)
        return
    fails += 1
    print("not ok - " + desc)
    if tty:
        print("# " + repr(tty.text()[-600:]))


class Tty:
    def __init__(self, args, rows=24, cols=90, **env):
        e = dict(os.environ)
        e.update({"TERM": "xterm-256color"})
        e.update(env)
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            os.execve(TOME, ["tome"] + args, e)
        self.size(rows, cols)
        self.raw = b""
        self.mark = 0
        self.status = None

    def size(self, rows, cols):
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ, struct.pack("HHHH", rows, cols, 0, 0))

    def pump(self, wait):
        r, _, _ = select.select([self.fd], [], [], wait)
        if not r:
            return False
        try:
            data = os.read(self.fd, 65536)
        except OSError:
            return False
        if not data:
            return False
        self.raw += data
        return True

    def text(self):
        return ESC.sub(b"", self.raw[self.mark:]).decode("utf-8", "replace")

    def expect(self, what, timeout=5.0):
        end = time.time() + timeout
        while time.time() < end:
            if what in self.text():
                return True
            self.pump(0.05)
        return False

    def send(self, data, pause=0.15):
        while self.pump(0.02):
            pass
        self.mark = len(self.raw)
        os.write(self.fd, data)
        end = time.time() + pause
        while time.time() < end:
            self.pump(0.02)

    def exit(self, timeout=5.0):
        end = time.time() + timeout
        while time.time() < end:
            pid, st = os.waitpid(self.pid, os.WNOHANG)
            if pid:
                while self.pump(0.05):
                    pass
                self.status = os.waitstatus_to_exitcode(st)
                return self.status
            self.pump(0.05)
        os.kill(self.pid, signal.SIGKILL)
        os.waitpid(self.pid, 0)
        return None


t = Tty(["greet"])
check(t.expect("say a word") and t.expect("echo [options] <word>"),
      "the cover is drawn", t)
t.send(b"q")
check(t.exit() == 0, "q leaves")

t = Tty(["greet"])
t.expect("say a word")
t.send(b"i")
check(t.expect("calm") and t.expect("loud"), "a hole asks the tome for its values")
t.send(b"hi")
t.send(b"\x1b")
t.send(b"!")
check(t.expect('run "echo hi"? y/n'), "! asks before running")
t.send(b"y")
check(t.expect("hi") and t.expect("[press a key to go back to tome]"),
      "the command runs in the terminal", t)
t.send(b"x")
check(t.expect("done"), "back on the cover after a key")
t.send(b"q")
check(t.exit() == 0, "and q leaves")

t = Tty(["greet"])
t.expect("say a word")
t.send(b"ihi")
t.send(b"\x1b[13;2u")
check(t.expect('run "echo hi"? y/n'), "Shift+Enter of kitty also runs")
t.send(b"n")
t.send(b"q")
t.exit()

line = os.path.join(TMP, "line")
t = Tty(["greet"], HERMIT_LINE=line)
t.expect("say a word")
t.send(b"ihi\r")
check(t.exit() == 0 and open(line).read() == "echo hi",
      "Enter leaves the command for hermit")

t = Tty(["greet"])
t.expect("say a word")
t.send(b"ihi\r")
st = t.exit()
out = t.raw.decode("utf-8", "replace")
check(st == 0 and "echo hi\r\n" in out and "\x1b]52;c;ZWNobyBoaQ==" in out,
      "without hermit the command is printed and copied")

t = Tty([])
t.expect("Library")
t.send(b"/hello")
check(t.expect("Say hello to someone"), "the library search finds a task")
t.send(b"\r")
check(t.expect("echo hello <name>") and t.expect("calm"),
      "choosing it loads the task in the builder", t)
t.send(b"\x03")
check(t.exit() == 0, "Ctrl+C leaves")

t = Tty(["greet"])
t.expect("say a word")
t.send(b"\x1b[<0;20;6M")
check(t.expect("<word> mood"), "a click on a hole writes in it")
t.send(b"\x1b")
t.size(12, 50)
os.kill(t.pid, signal.SIGWINCH)
t.send(b"j")
t.send(b"q")
check(t.exit() == 0, "a resize keeps tome alive")

t = Tty(["slow"])
t.expect("never come")
start = time.time()
t.send(b"i", 0)
check(t.expect("<thing> late", 6) and time.time() - start < 5,
      "a value command that hangs is cut", t)
t.send(b"\x1bq")
t.exit()

t = Tty(["greet"], HERMIT_LINE=line)
t.expect("say a word")
t.send(b"\r")
check(t.exit() == 0 and open(line).read() == "echo <word>",
      "Enter sends empty holes as marks")

t = Tty(["--line", "FOO=1 /usr/bin/greet -n hi"], HERMIT_LINE=line)
check(t.expect("echo -n hi"), "--line loads the line in the builder", t)
t.send(b"\r")
check(t.exit() == 0 and open(line).read() == "echo -n hi",
      "and Enter gives it back")

t = Tty(["greet"], TERM="linux")
check(t.expect("<- library"), "the Linux console gets ASCII")
t.send(b"q")
t.exit()

sys.exit(1 if fails else 0)
