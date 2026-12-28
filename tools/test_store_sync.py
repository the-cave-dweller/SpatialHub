#!/usr/bin/env python3
"""Linux worker regression. Every account, store client and HTTP response is local."""
import json
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

panel = str(Path(sys.argv[1]).resolve())
with TemporaryDirectory() as directory:
    home = Path(directory)
    env = dict(HOME=directory, PATH=directory, XDG_CONFIG_HOME=str(home/".config"),
               XDG_CACHE_HOME=str(home/"cache"), XDG_STATE_HOME=str(home/"state"),
               XDG_DATA_HOME=str(home/"data"), SPATIALHUB_OFFLINE="1")
    config = home/".config/spatialhub/stores"
    cache = home/"cache/spatialhub/stores"

    def put(path, value):
        path.parent.mkdir(exist_ok=True, parents=True)
        path.write_text(value if isinstance(value, str) else json.dumps(value))

    def fixture(name, script):
        path = home/name
        put(path, "#!/bin/sh\nset -eu\n"+script)
        path.chmod(0o700)

    put(config/"epic/user.json", {"displayName": "Example"})
    put(config/"gog/auth.json", {"profile": "Example"})
    put(config/"gog/installed.json", [{"id":"42","platform":"linux"}])
    put(config/"amazon/nile/user.json", {"name": "Example"})
    put(config/"amazon/nile/library.json", [{"id":"1", "title":"Sample"}])
    put(config/"amazon/nile/installed.json", [{"id":"1"}])
    fixture("legendary", """
case "$1" in
 list) echo call >> "$HOME/calls"; /bin/sleep 0.35; echo '[{"app_name":"a","app_title":"Sample"}]';;
 list-installed) test ! -f "$HOME/partial"; echo '[{"app_name":"a","platform":"windows"}]';;
 *) exit 14;;
esac
""")
    fixture("gogdl", """echo '{"access_token":"dummy"}'""")
    fixture("curl", """
for url do :; done
case "$url" in
 *page=1) echo '{"products":[{"id":42,"title":"Sample"}],"totalPages":2}';;
 *page=2) if test -f "$HOME/partial"; then echo 'broken'; else echo '{"products":[],"totalPages":2}'; fi;;
 *) echo '{}';;
esac
""")
    fixture("nile", 'test "$1 $2" = "library sync"')

    def worker(key):
        return subprocess.Popen([panel, "--stores-refresh", key], env=env, cwd=home)

    for key in ("epic", "gog", "amazon"):
        path = cache/(key+".json")
        error = cache/(key+".error")
        task = worker(key)
        if key == "epic":
            tasks = [worker(key) for _ in range(3)]
            assert all(p.wait(timeout=8)==0 for p in tasks)
        assert task.wait(timeout=8)==0
        if key == "epic":
            assert (home/"calls").read_text().splitlines()==["call"]
            assert not (cache/"gog.json").exists() and not (cache/"amazon.json").exists()
        data = json.loads(path.read_text())
        assert data["updated"] > 0 and len(data["games"])==1 and data["games"][0]["installed"]
        previous = path.read_bytes()
        put(home/"partial", "")
        if key=="amazon":
            put(config/"amazon/nile/installed.json","invalid")
        assert worker(key).wait(timeout=8)==1
        assert path.read_bytes()==previous and error.stat().st_size > 0
        assert not (cache/(key+".refreshing")).exists()
        (home/"partial").unlink()
        if key=="amazon":
            put(config/"amazon/nile/installed.json", [{"id":"1"}])
        assert worker(key).wait(timeout=8)==0 and not error.exists()
        print(key, "success, partial response, preservation and recovery passed")

    # Drive the real scheduler with old file dates. No wall-clock sleeps or network.
    calls = home/"calls"
    counter = calls.read_text().count("call")
    epic = cache/"epic.json"
    def age(path, seconds):
        import time
        at = time.time() - seconds
        if path.suffix==".json":
            data=json.loads(path.read_text())
            data["updated"]=int(at)
            put(path,data)
            return
        os.utime(path, (at, at))

    def scheduled(count, rc=0):
        assert worker("--due").wait(timeout=10) == rc
        assert calls.read_text().count("call") == count
        assert not (cache/"epic.refreshing").exists()

    age(epic, 7*3600)
    scheduled(counter)   # offline
    env["SPATIALHUB_OFFLINE"]="0"
    code=config/"epic/.code"
    put(code, "pending")
    scheduled(counter)
    assert code.read_text()=="pending"
    code.unlink()
    auth=config/"epic/user.json"
    auth.unlink()
    scheduled(counter)
    put(auth, {"displayName":"Example"})
    install = cache/"install-epic-sample.json"
    put(install, {"state":"installing","pid":str(os.getpid()),"title":"Sample"})
    scheduled(counter)
    install.unlink()
    untouched = [(cache/f"{store}.json").stat().st_mtime_ns for store in ("gog","amazon")]
    burst = [worker("--due") for _ in range(4)]
    assert all(p.wait(timeout=10)==0 for p in burst)
    counter += 1
    scheduled(counter)  # still fresh, even in a separate process
    assert untouched==[(cache/f"{store}.json").stat().st_mtime_ns for store in ("gog","amazon")]
    age(epic, 6*3600-120)
    scheduled(counter)
    age(epic, 6*3600+1)
    before = epic.read_bytes()
    put(home/"partial", "")
    counter += 1
    scheduled(counter, 1)
    assert epic.read_bytes()==before
    (home/"partial").unlink()
    scheduled(counter)  # retry delay
    age(cache/"epic.error", 30*60+1)
    counter += 1
    scheduled(counter)
    assert not (cache/"epic.error").exists()
    print("Periodic account sync, exclusions, lock, cooldown and recovery passed")
