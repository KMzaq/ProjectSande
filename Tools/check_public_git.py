"""Check Git's index and the actual LFS payloads without displaying matches."""

import argparse
import hashlib
import os
from pathlib import Path
import re
import subprocess
import sys


BLOCK_PATH = re.compile(
    r"(^|/)(?:Saved|Intermediate|DerivedDataCache|Binaries|Builds|output|\.secrets)(/|$)"
    r"|(^|/)(?:TowerTeam[^/]*\.json|OpenAI_API_Key[^/]*|\.env(?:\..*)?|\.dev\.vars.*"
    r"|DefaultCrypto\.ini|DefaultEncryption\.ini|credentials\.json|secrets\.json)$"
    r"|\.(?:pem|key|pfx|p12|keystore|jks|zip|7z|rar|pak|ucas|utoc|dmp|log)$", re.I)
RULES = {
    "API or provider credential": re.compile(
        rb"(?:sk-[a-zA-Z0-9_-]{20,}|gh[pousr]_[a-zA-Z0-9_]{30,}|github_pat_[a-zA-Z0-9_]{30,}|AKIA[A-Z0-9]{16})"),
    "private key": re.compile(rb"-----BEGIN (?:[A-Z0-9]+ )*PRIVATE KEY-----"),
    "access credential": re.compile(
        rb"""(?:\bBearer\s+|["']?(?:access|TOWER_ACCESS|OPENAI_API_KEY|api[_-]?key|password|client_secret|access_token)["']?\s*[:=]\s*["']?)[a-z0-9_./+=-]{24,}""", re.I),
    "nonempty Unreal security token": re.compile(rb"(?im)^[ \t]*SecurityToken[ \t]*=[ \t]*[^\s]"),
    "embedded URL credentials": re.compile(rb"https?://[^/\s:@]{1,100}:[^/\s@]+@", re.I),
    "private relay deployment": re.compile(rb"appgprj_[a-z0-9]{16,}|\.chatgpt\.site\b", re.I),
}
POINTER = re.compile(rb"version https://git-lfs.github.com/spec/v1\noid sha256:([0-9a-f]{64})\nsize ([0-9]+)\n?")


def git(*args):
    return subprocess.check_output(["git", *args])


def inspect(data):
    # Unreal stores strings in narrow and UTF-16 forms.
    for view in (data, data.replace(b"\x00", b"") if b"\x00" in data else b""):
        if not view:
            continue
        for reason, rule in RULES.items():
            if rule.search(view):
                return reason
    return None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--all", action="store_true", help="check all tracked files in the index")
    args = parser.parse_args()
    os.chdir(os.fsdecode(git("rev-parse", "--show-toplevel").strip()))
    selected = None if args.all else set(git("diff", "--cached", "--name-only", "--diff-filter=ACMRT", "-z").split(b"\0"))
    lfs_dir = Path(os.fsdecode(git("rev-parse", "--git-common-dir").strip())) / "lfs" / "objects"
    count = payloads = failures = 0
    with subprocess.Popen(["git", "cat-file", "--batch"], stdin=subprocess.PIPE, stdout=subprocess.PIPE) as batch:
        for record in git("ls-files", "--stage", "-z").split(b"\0"):
            if not record:
                continue
            meta, raw = record.split(b"\t", 1)
            if selected is not None and raw not in selected:
                continue
            name = raw.decode("utf-8", "replace")
            count += 1
            _, oid, stage = meta.split()
            if stage != b"0":
                raise SystemExit("Resolve unmerged files before scanning.")
            batch.stdin.write(oid + b"\n")
            batch.stdin.flush()
            _, kind, size = batch.stdout.readline().split()
            if kind != b"blob":
                raise SystemExit("Unexpected non-blob entry.")
            data = batch.stdout.read(int(size))
            if len(data) != int(size) or batch.stdout.read(1) != b"\n":
                raise SystemExit("Incomplete Git object.")
            reason = "private or generated file" if BLOCK_PATH.search(name) else None
            match = POINTER.fullmatch(data)
            if match:
                payloads += 1
                sha = match[1].decode("ascii")
                obj = lfs_dir / sha[:2] / sha[2:4] / sha
                if not obj.is_file():
                    raise SystemExit(f"Missing local LFS object for {name}. Run git lfs pull.")
                data = obj.read_bytes()
                if len(data) != int(match[2]) or hashlib.sha256(data).hexdigest() != sha:
                    raise SystemExit(f"Invalid LFS object for {name}.")
            elif name.lower().endswith((".uasset", ".umap", ".ubulk", ".uexp", ".uptnl")):
                reason = "Unreal package outside LFS"
            reason = reason or inspect(data)
            if reason:
                print(f"BLOCKED {name} ({reason})", file=sys.stderr)
                failures += 1
        batch.stdin.close()
    if batch.returncode:
        return 1
    print(f"Checked {count} indexed files including {payloads} LFS payloads, blocked {failures}.")
    return int(failures > 0)


if __name__ == "__main__":
    sys.exit(main())
