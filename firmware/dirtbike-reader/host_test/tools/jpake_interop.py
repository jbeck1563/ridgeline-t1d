#!/usr/bin/env python3
"""Report 2.8: the C client against PumpX2's simulated pump (cliparser jpake-server).

Usage:
  python3 -I jpake_interop.py <test_core> <cliparser command...> [--runs N]
  e.g. python3 -I jpake_interop.py build/test_core java -jar cliparser.jar --runs 2000

Each run: a random 6-digit code, `jpake-server <code>` against `test_core --client <code>`;
pass = the server prints the same derivedSecret the client derived. Then a resume run
(`jpake-server-resume`) with that secret, and one wrong-code run that must fail cleanly.
"""
import json
import queue
import random
import subprocess
import sys
import threading


def reader(stream, q):
    for line in stream:
        q.put(line.strip())
    q.put(None)


def handshake(client_cmd, server_cmd, timeout=30):
    cli = subprocess.Popen(client_cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    srv = subprocess.Popen(server_cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    cq, sq = queue.Queue(), queue.Queue()
    threading.Thread(target=reader, args=(cli.stdout, cq), daemon=True).start()
    threading.Thread(target=reader, args=(srv.stdout, sq), daemon=True).start()
    client_result = server_result = None
    try:
        while client_result is None or server_result is None:
            moved = False
            try:
                line = cq.get(timeout=0.05)
                moved = True
                if line is None or line.startswith(("OK", "FAIL")):
                    client_result = line or "FAIL eof"
                elif line.startswith("W ") and srv.poll() is None:
                    srv.stdin.write(line[2:] + "\n")
                    srv.stdin.flush()
            except queue.Empty:
                pass
            try:
                line = sq.get(timeout=0.05)
                moved = True
                if line is None:
                    server_result = server_result or {"error": "server exited"}
                elif line.startswith("JPAKE_"):
                    packets = json.loads(line.split(": ", 1)[1])["packets"]
                    if cli.poll() is None:
                        for p in packets:
                            cli.stdin.write("N " + p + "\n")
                        cli.stdin.flush()
                elif line.startswith("{"):
                    server_result = json.loads(line)
            except queue.Empty:
                pass
            if not moved:
                timeout -= 0.1
                if timeout <= 0:
                    return "FAIL timeout", server_result or {"error": "timeout"}
        return client_result, server_result
    finally:
        for p in (cli, srv):
            p.kill()
            p.wait()


def main():
    args = sys.argv[1:]
    runs = 2000
    if "--runs" in args:
        i = args.index("--runs")
        runs = int(args[i + 1])
        del args[i:i + 2]
    exe, server = args[0], args[1:]
    rnd = random.SystemRandom()
    ok, retries, secret = 0, 0, None
    for i in range(runs):
        code = "%06d" % rnd.randrange(1000000)
        c, s = handshake([exe, "--client", code], server + ["jpake-server", code])
        if c.startswith("OK") and s.get("derivedSecret") == c.split()[1]:
            ok += 1
            retries += int(c.split()[3])
            secret = s["derivedSecret"], code
        else:
            print("run %d failed: client %r server %r" % (i, c, s))
    print("jpake-server: %d/%d ok (client short-scalar rewrites %d)" % (ok, runs, retries))
    good = ok == runs
    if secret:
        c, s = handshake([exe, "--client", "-", secret[0]], server + ["jpake-server-resume", secret[1], secret[0]])
        resumed = c.startswith("OK") and "error" not in s
        print("jpake-server-resume:", "ok" if resumed else "FAILED %r %r" % (c, s))
        good &= resumed
    c, s = handshake([exe, "--client", "111111"], server + ["jpake-server", "222222"])
    wrong = c.startswith("FAIL") or "error" in s
    print("wrong code:", "fails cleanly" if wrong else "UNEXPECTEDLY PASSED")
    sys.exit(0 if good and wrong else 1)


if __name__ == "__main__":
    main()
