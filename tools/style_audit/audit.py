"""Audit the exact Git diff in a NextClient checkout. Run from anywhere inside the repository."""

import argparse
import hashlib
import json
import os
import re
import subprocess
import sys
import tempfile
from collections import Counter
from pathlib import Path, PurePosixPath

from checks import FORMATTER, RuleSet, check

HERE = Path(__file__).resolve().parent
DEFAULT_OUT = "build/style-audit"
RULES_PATH = "tools/style_audit/rules.json"


def git(*args):
    return subprocess.check_output(["git", "--literal-pathspecs", *args])


def commit(ref):
    if not ref.strip():
        raise ValueError("A nonempty commit reference is required")
    return git("rev-parse", "--verify", "--end-of-options", ref + "^{commit}").decode().strip()


def names(data):
    return data.decode().rstrip("\0").split("\0") if data else []


def changes(revs, worktree):
    fields = iter(
        names(git("diff", "--no-ext-diff", "--no-textconv", "--name-status", "-z", "--find-renames", *revs, "--"))
    )
    for status in fields:
        path = next(fields)
        if status[0] in "RC":
            yield status, next(fields), path
        else:
            yield status, path, None
    if worktree:
        for path in names(git("ls-files", "-z", "--others", "--exclude-standard")):
            yield "?", path, None


def ranges(revs, path, old, new, data):
    if new:
        count = data.count(b"\n") + int(bool(data) and not data.endswith(b"\n"))
        return [(1, count)] if count else []
    diff = git(
        "diff",
        "--no-ext-diff",
        "--no-textconv",
        "--no-color",
        "--find-renames",
        "--unified=0",
        "--inter-hunk-context=0",
        *revs,
        "--",
        *([old] if old else []),
        path,
    )
    if b"\nBinary files " in diff:
        raise ValueError(f"{path}: binary diff, cannot determine changed lines")
    hunks = re.findall(rb"^@@ -\d+(?:,\d+)? \+(\d+)(?:,(\d+))? @@", diff, re.MULTILINE)
    return [(int(n), int(n) + int(count or 1) - 1) for n, count in hunks if count != b"0"]


def read_file(head, path):
    if head:
        return git("show", head + ":" + path)
    source = Path(path)
    if source.is_symlink() or not source.resolve().is_relative_to(Path.cwd()):
        raise ValueError(f"{path}: cannot audit symlinks in the working tree")
    return source.read_bytes()


def instructions(head):
    if head:
        paths = names(git("ls-tree", "-r", "-z", "--name-only", head))
    else:
        paths = names(git("ls-files", "-z", "--cached", "--others", "--exclude-standard"))
    docs = {}
    for path in paths:
        if re.fullmatch(r"AGENTS(?:\.[\w-]+)?\.md", PurePosixPath(path).name) and (head or Path(path).exists()):
            docs[path] = read_file(head, path)
    return docs


def read_reviews(path):
    if not path.exists():
        return {}
    result = {}
    for entry in path.read_text(encoding="utf-8").splitlines():
        if entry.strip():
            row = json.loads(entry)
            if not isinstance(row.get("note"), str) or not row["note"].strip():
                raise ValueError(f"Missing review note in {path}")
            result[row["path"], row["key"]] = row["note"].strip()
    return result


def audit(base, head, reviews, style):
    revs = [base, head] if head else [base]
    try:
        rule_bytes = read_file(head, RULES_PATH)
        policy = RuleSet(rule_bytes)
    except subprocess.CalledProcessError as error:
        raise ValueError(f"{head} must contain {RULES_PATH} for a snapshot audit") from error
    except ValueError as error:
        raise ValueError(f"{RULES_PATH}: {error}") from error
    docs = instructions(head)
    style.write_bytes(read_file(head, ".clang-format"))
    config = hashlib.sha256(rule_bytes)
    for path in (style, HERE / "checks.py", HERE / "audit.py", HERE / "requirements.txt"):
        config.update(path.read_bytes())
    version = subprocess.check_output([str(FORMATTER), "--version"]).decode().strip()
    config.update(version.encode())

    files = []
    for status, path, old in sorted(changes(revs, not head), key=lambda x: x[1]):
        row = {"path": path, "status": status}
        files.append(row)
        if old:
            row["previous_path"] = old
        if status == "D" or PurePosixPath(path).suffix.lower() not in policy.sources:
            row["scope"] = "deleted" if status == "D" else "other"
            continue
        if status in ("U", "T"):
            raise ValueError(f"{path}: unresolved or changed file type")
        data = read_file(head, path)
        if b"\0" in data:
            raise ValueError(f"{path}: binary source")
        new = status in ("A", "?") or (old is not None and PurePosixPath(old).suffix.lower() not in policy.sources)
        spans = ranges(revs, path, old, new, data)
        parents = PurePosixPath(path).parents
        rules = sorted(p for p in docs if PurePosixPath(p).parent in parents)
        findings = check(path, data, spans, new, style, policy)
        digest = config.copy()
        digest.update(json.dumps([base, path, old, spans, rules, findings], sort_keys=True).encode())
        for rule in rules:
            digest.update(docs[rule])
        digest.update(data)
        key = digest.hexdigest()
        row.update(
            scope="cpp", ranges=spans, rules=rules, findings=findings, key=key, note=reviews.get((path, key))
        )
    return {
        "base": base,
        "head": head or "WORKTREE",
        "formatter": version,
        "rules": policy.descriptions,
        "manual": policy.manual,
        "files": files,
    }


def compact(numbers):
    groups = []
    for n in numbers:
        if groups and groups[-1][1] == n - 1:
            groups[-1][1] = n
        else:
            groups.append([n, n])
    return ", ".join(str(a) if a == b else f"{a}–{b}" for a, b in groups)


def write_report(result, out):
    files = result["files"]
    cpp = [row for row in files if row["scope"] == "cpp"]
    queue = [{"path": f["path"], "key": f["key"], "note": ""} for f in cpp if not f["note"]]
    levels = Counter(d["level"] for f in cpp for d in f["findings"])
    counts = Counter(d["rule"] for f in cpp for d in f["findings"])
    summary = {
        "total": len(files),
        "cpp": len(cpp),
        "pending": len(queue),
        "lines": sum(b - a + 1 for row in cpp for a, b in row["ranges"]),
        "affected_files": {key: sum(any(d["level"] == key for d in f["findings"]) for f in cpp) for key in levels},
        "scope": Counter(f["scope"] for f in files),
        "levels": levels,
        "per_rule": counts,
    }
    result["summary"] = summary
    out.mkdir(parents=True, exist_ok=True)
    (out / "report.json").write_text(json.dumps(result, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    (out / "queue.jsonl").write_text(
        "".join(json.dumps(q, ensure_ascii=False) + "\n" for q in queue), encoding="utf-8"
    )

    lines = [
        "# NextClient · C++ style audit",
        "",
        f"Comparison: `{result['base']}` → `{result['head']}`. {result['formatter']}.",
        "",
        (
            f"Total files: {len(files)}. Deleted: {summary['scope']['deleted']}. "
            f"Other files outside the C++ audit: {summary['scope']['other']}. "
            f"C++ files: {len(cpp)}. Lines checked: {summary['lines']}. "
            f"Pending manual review: {len(queue)} of {len(cpp)} C++ files."
        ),
        "",
        "Line numbers refer to the target revision. Review each file manually after the automated checks. "
        "The audit counts formatting differences by line. Adjacent lines may reflect a single change.",
        "",
        "## How to complete the review",
        "",
        "`report.json` lists the line ranges, applicable rule files and findings for each C++ file. "
        "Read the rules from the target revision. `queue.jsonl` lists all files that still need a review record, "
        "including files with no findings.",
        "",
        "After reviewing a file, append its entry from `queue.jsonl` to `reviews.jsonl` in the same directory. "
        "Record your conclusions and explain any exceptions in `note`. Keep `path` and `key` unchanged. "
        "Rerun the audit after edits. The key depends on the file contents, base commit, rules and audit version.",
        "",
        "`--require-review` checks for review records. Assess the quality of the notes separately.",
        "",
        "## Manual review checklist for each file",
        "",
    ] + ["- " + m for m in result["manual"]]
    for level, title in [
        ("violation", "Rule violations"),
        ("format", "Differences from clang-format"),
        ("review", "Items for manual review"),
        ("gap", "Parsing limitations"),
    ]:
        lines += [
            "",
            f"## {title}",
            "",
            f"Findings: {levels[level]}. Affected files: {summary['affected_files'].get(level, 0)}.",
        ]
        for rule in sorted(counts):
            hits = [
                (f["path"], [d["line"] for d in f["findings"] if d["level"] == level and d["rule"] == rule])
                for f in cpp
            ]
            if any(nums for _, nums in hits):
                lines += ["", f"### `{rule}`", "", result["rules"][rule], ""]
                lines.extend(f"- `{p}` · " + compact(nums) for p, nums in hits if nums)
    lines += [
        "",
        "## C++ audit coverage",
        "",
        "| File | Lines checked | Findings | Manual review |",
        "|---|---:|---:|---|",
    ]
    for row in cpp:
        count = sum(b - a + 1 for a, b in row["ranges"])
        state = "Recorded" if row["note"] else "Pending"
        lines.append(f"| `{row['path']}` | {count} | {len(row['findings'])} | {state} |")
    (out / "report.md").write_text("\n".join(lines) + "\n", encoding="utf-8")
    return summary


def main():
    parser = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog="""Examples (Python 3.10+)
  python -m pip install -r tools/style_audit/requirements.txt
  python tools/style_audit/audit.py --base "$BASE" --head HEAD
  python tools/style_audit/audit.py --base "$BASE" --worktree --require-review

Compare exact endpoints. Use --worktree only in a checkout of the intended branch.
The selected worktree or commit must contain tools/style_audit/rules.json.
Read report.md and report.json. For each file actually reviewed, append its row from
queue.jsonl to reviews.jsonl in the same folder and fill in the note. Run again to
refresh the queue. The audit never edits source files or overwrites reviews.jsonl.

Exit codes
  0  No formal violations. Inspect formatter suggestions, parser gaps and manual checks.
  1  Formal violations, or an empty C++ scope or pending reviews with --require-review.
  2  Invalid input or a tool failure. Disregard previous output.
""",
    )
    parser.add_argument("--base", required=True, help="exact comparison commit, including any upstream merge")
    target = parser.add_mutually_exclusive_group(required=True)
    target.add_argument("--head", help="committed snapshot, e.g. HEAD")
    target.add_argument("--worktree", action="store_true", help="include staged, unstaged and untracked files")
    parser.add_argument(
        "--out", type=Path, default=Path(DEFAULT_OUT), help="output directory relative to repo root"
    )
    parser.add_argument(
        "--require-review", action="store_true", help="require a nonempty C++ scope and a note for each file"
    )
    args = parser.parse_args()

    os.chdir(git("rev-parse", "--show-toplevel").decode().strip())
    base = commit(args.base)
    head = commit(args.head) if args.head is not None else None
    reviews = read_reviews(args.out / "reviews.jsonl")
    with tempfile.TemporaryDirectory() as temp:
        result = audit(base, head, reviews, Path(temp) / ".clang-format")
    summary = write_report(result, args.out)
    print(json.dumps(summary, ensure_ascii=False, indent=2))
    if not summary["cpp"]:
        print("No C++ files in scope. Check the comparison endpoints.", file=sys.stderr)
    print(args.out / "report.md")
    incomplete = not summary["cpp"] or summary["pending"]
    return int(bool(summary["levels"]["violation"] or (args.require_review and incomplete)))


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.CalledProcessError) as error:
        print(f"Audit failed: {error}", file=sys.stderr)
        sys.exit(2)
