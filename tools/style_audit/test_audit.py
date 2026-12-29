"""Run with python -m unittest discover -s tools/style_audit."""

import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from checks import RuleSet, check

HERE = Path(__file__).resolve().parent


class SyntaxTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.rules = RuleSet((HERE / "rules.json").read_bytes())

    def scan(self, source, spans=None, name="unit.h", new=True):
        with tempfile.TemporaryDirectory() as temp:
            style = Path(temp) / ".clang-format"
            style.write_text("BasedOnStyle: LLVM\n", encoding="utf-8")
            ranges = spans if spans is not None else [(1, len(source.splitlines()))]
            return check(name, source.encode(), ranges, new, style, self.rules)

    def test_syntax_and_heuristics_are_separate(self):
        findings = self.scan("""#include "../api.h"
class Bad {
public:
    bool IsReady() const { return ready_; }
private:
    bool ready_ = false;
};
constexpr int wrong = 1;
void set_count(int x)
{
    if (x) Do();
    auto BadCount = 1;
    auto ptr = (Node*)buffer;
}
""")
        exact = {f["rule"] for f in findings if f["level"] == "violation"}
        review = {f["rule"] for f in findings if f["level"] == "review"}
        self.assertEqual(exact, {"parent-include", "constant", "field-zero", "one-line", "pragma", "braces"})
        self.assertEqual(
            review,
            {"member-order", "header-body", "setter", "predicate", "pointer-cast", "local-name", "auto-literal"},
        )

    def test_embedded_code_and_exceptions(self):
        findings = self.scan("""#pragma once
// #include "../fake.h"
inline constexpr char kScript[] = R"js(
    function set_name(x) { if (x) run(); }
)js";
template<class T>
T Get(T value)
{
    return value;
}
struct Api
{
    virtual bool Do() = 0;
    IMPLEMENT_REFCOUNTING(Api);
};
""")
        self.assertEqual([f for f in findings if f["level"] != "format"], [])

    def test_aliases_and_raw_string(self):
        findings = self.scan(
            r"""using Callback = int (*)(int);
typedef void (*Bad)(int);
using OkFunc = void (*)(int);
TEST(Stuff, Paths)
{
    EXPECT_EQ(R"(C:\temp)", text);
    EXPECT_EQ(R"(plain)", text);
}
""",
            name="file.cpp",
        )
        self.assertEqual(
            [(i["rule"], i["line"]) for i in findings if i["level"] != "format"],
            [("func-alias", 1), ("func-alias", 2), ("raw-assert", 6)],
        )

    def test_header_and_hunks(self):
        findings = self.scan("struct Bad {\r\n  int value = 0;\r\n  int other = 0;\r\n};\r\n", [(3, 3)], new=False)
        self.assertEqual({f["line"] for f in findings}, {3})
        self.assertIn("field-zero", {f["rule"] for f in findings})
        self.assertNotIn("pragma", {f["rule"] for f in findings})
        self.assertEqual(self.scan("int old = 0;", [], new=False), [])

    def test_resets_are_distinct_from_typed_initializers(self):
        source = "void Reset()\n{\n    Data data = {};\n    data = {};\n    data = Data{};\n}\n"
        findings = self.scan(source, name="unit.cpp")
        self.assertEqual(
            [(f["line"], f["level"]) for f in findings if f["rule"] == "empty-assignment"], [(4, "review")]
        )

    def test_parser_error_is_visible(self):
        findings = self.scan("void Broken( { ;\n", name="broken.cpp")
        self.assertIn("parse", {f["rule"] for f in findings if f["level"] == "gap"})


class GitTests(unittest.TestCase):
    def git(self, *args):
        return subprocess.check_output(
            [
                "git",
                "-c",
                "user.name=Test",
                "-c",
                "user.email=test@example.invalid",
                "-c",
                "commit.gpgsign=false",
                *args,
            ],
            cwd=self.repo,
        )

    def run_audit(self, *args, code=0):
        proc = subprocess.run(
            [sys.executable, str(HERE / "audit.py"), "--base", self.base, "--out", str(self.out), *args],
            cwd=self.repo,
            capture_output=True,
            check=False,
        )
        self.assertEqual(proc.returncode, code, proc.stdout + proc.stderr)
        if code != 2:
            return json.loads((self.out / "report.json").read_text(encoding="utf-8"))

    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.repo = Path(folder.name) / "project"
        self.repo.mkdir()
        self.out = self.repo.parent / "output"
        self.git("init", "-q")
        self.rules_path = self.repo / "tools/style_audit/rules.json"
        self.rules_path.parent.mkdir(parents=True)
        self.rules_path.write_bytes((HERE / "rules.json").read_bytes())
        (self.repo / ".clang-format").write_text("BasedOnStyle: LLVM\n", encoding="utf-8")
        (self.repo / "AGENTS.md").write_text("Rules\n", encoding="utf-8")
        self.source = self.repo / "some dir" / "demo.cpp"
        self.source.parent.mkdir()
        self.source.write_bytes(b"void Old() { f(); }\nint old;\n")
        self.git("add", ".")
        self.git("commit", "-qm", "base")
        self.base = self.git("rev-parse", "HEAD").decode().strip()

    def test_rules_snapshot_and_review_key(self):
        self.source.write_bytes(b"void Old() { f(); }\nint changed;\n")
        self.git("commit", "-qam", "change")
        original = self.run_audit("--head", "HEAD")
        row = json.loads((self.out / "queue.jsonl").read_text(encoding="utf-8"))
        row["note"] = "Checked the renamed variable."
        (self.out / "reviews.jsonl").write_text(json.dumps(row) + "\n", encoding="utf-8")
        self.run_audit("--worktree", "--require-review")

        config = json.loads(self.rules_path.read_bytes())
        config["manual"].append("Check the declaration against its callers.")
        self.rules_path.write_text(json.dumps(config), encoding="utf-8")
        changed = self.run_audit("--worktree", "--require-review", code=1)
        cpp = next(f for f in changed["files"] if f["scope"] == "cpp")
        self.assertEqual(cpp["findings"], [])
        self.assertNotEqual(cpp["key"], row["key"])
        self.assertEqual(changed["summary"]["pending"], 1)
        self.assertEqual(changed["manual"], config["manual"])
        self.assertIn(config["manual"][-1], (self.out / "report.md").read_text(encoding="utf-8"))
        snapshot = self.run_audit("--head", "HEAD", "--require-review")
        self.assertEqual(snapshot["manual"], original["manual"])
        self.assertEqual(snapshot["files"][0]["key"], row["key"])

    def test_configured_checks_and_reporting(self):
        config = json.loads(self.rules_path.read_bytes())
        config["headers"].append(".custom")
        config["sources"].append(".source")
        config["rules"]["constant"].update(required_pattern="C[A-Z].*", level="review", description="Use C names.")
        config["rules"]["local-name"]["flag_pattern"] = "count"
        order = config["member_order"]
        order.remove("public_fields")
        order.insert(0, "public_fields")
        self.rules_path.write_text(json.dumps(config), encoding="utf-8")
        (self.repo / "api.custom").write_text(
            "#pragma once\nstruct Data {\n  int x;\nprivate:\n  int y;\n};\n", encoding="utf-8"
        )
        (self.repo / "impl.source").write_text(
            "constexpr int kCount = 1;\nvoid Run() {\n  int count = 0;\n}\n", encoding="utf-8"
        )
        report = self.run_audit("--worktree")
        self.assertEqual(report["summary"]["cpp"], 2)
        self.assertEqual(report["rules"]["constant"], "Use C names.")
        findings = {f["rule"]: f["level"] for row in report["files"] for f in row.get("findings", [])}
        self.assertEqual(findings["constant"], "review")
        self.assertIn("local-name", findings)
        self.assertNotIn("member-order", findings)
        self.assertIn("Use C names.", (self.out / "report.md").read_text(encoding="utf-8"))
        (self.repo / "empty.custom").touch()
        self.assertEqual(self.run_audit("--worktree", code=1)["summary"]["per_rule"]["pragma"], 1)

    def test_invalid_rules_fail_before_scanning(self):
        original = self.rules_path.read_bytes()
        for field, value in [("level", "typo"), ("required_pattern", "["), ("description", "")]:
            with self.subTest(field=field):
                config = json.loads(original)
                config["rules"]["constant"][field] = value
                self.rules_path.write_text(json.dumps(config), encoding="utf-8")
                self.run_audit("--worktree", code=2)
        config = json.loads(original)
        config["member_order"].append("public_fields")
        self.rules_path.write_text(json.dumps(config), encoding="utf-8")
        self.run_audit("--worktree", code=2)
        self.assertFalse((self.out / "report.json").exists())

    def test_missing_snapshot_rules_do_not_use_local_settings(self):
        self.git("rm", "--cached", "tools/style_audit/rules.json")
        self.git("commit", "-qm", "remove rules from snapshot")
        self.assertTrue(self.rules_path.is_file())
        self.run_audit("--head", "HEAD", code=2)
        self.assertFalse((self.out / "report.json").exists())

    def test_snapshot_isolation_and_review_invalidation(self):
        self.source.write_bytes(b"void Old() { f(); }\nint changed;\n")
        rules = self.source.parent / "AGENTS.md"
        rules.write_bytes(b"Local rules\n")
        self.git("add", ".")
        self.git("commit", "-qm", "change")
        self.source.write_bytes(b"void Old() { f(); }\nint unsaved;\n")
        report = self.run_audit("--head", "HEAD", "--require-review", code=1)
        cpp = next(f for f in report["files"] if f["scope"] == "cpp")
        self.assertEqual(cpp["ranges"], [[2, 2]])
        self.assertEqual(cpp["rules"], ["AGENTS.md", "some dir/AGENTS.md"])
        self.assertEqual(cpp["findings"], [])
        row = json.loads((self.out / "queue.jsonl").read_text(encoding="utf-8"))
        row["note"] = "Read the declaration and its use."
        (self.out / "reviews.jsonl").write_text(json.dumps(row) + "\n", encoding="utf-8")
        self.run_audit("--head", "HEAD", "--require-review")
        self.run_audit("--worktree", "--require-review", code=1)
        self.assertEqual(self.source.read_bytes(), b"void Old() { f(); }\nint unsaved;\n")
        self.source.write_bytes(b"void Old() { f(); }\nint changed;\n")
        self.run_audit("--worktree", "--require-review")
        rules.write_bytes(b"Different rules\n")
        self.run_audit("--worktree", "--require-review", code=1)

    def test_strict_check_rejects_empty_scope_and_missing_revisions(self):
        self.run_audit("--head", "HEAD", "--require-review", code=1)
        self.run_audit("--worktree", "--require-review", code=1)
        self.run_audit("--head", "", code=2)
        self.run_audit("--base", "", "--worktree", code=2)

    def test_staged_unstaged_and_untracked_are_all_required(self):
        self.source.write_bytes(b"int first;\nint old;\n")
        self.git("add", ".")
        self.source.write_bytes(b"int first;\nint second;\n")
        (self.repo / "new.cpp").write_bytes(b"void Run();\n")
        report = self.run_audit("--worktree", "--require-review", code=1)
        self.assertEqual(report["summary"]["pending"], 2)
        self.assertEqual(report["summary"]["lines"], 3)

    def test_rename_and_untracked(self):
        self.git("mv", "some dir/demo.cpp", "renamed.cpp")
        (self.repo / "added.h").write_bytes(b"int value;")
        result = self.run_audit("--worktree", code=1)
        self.assertEqual(result["summary"]["cpp"], 2)
        added, renamed = result["files"]
        self.assertIn("pragma", {f["rule"] for f in added["findings"]})
        self.assertEqual(renamed["ranges"], [])
        self.assertEqual(renamed["previous_path"], "some dir/demo.cpp")

    def test_deletion_and_invalid_configuration(self):
        self.source.write_bytes(b"int old;\n")
        report = self.run_audit("--worktree")
        self.assertEqual(report["files"][0]["ranges"], [])
        (self.repo / ".clang-format").write_bytes(b"UnknownKey: true\n")
        (self.repo / "extra.h").write_bytes(b"#pragma once\n")
        self.run_audit("--worktree", code=2)
