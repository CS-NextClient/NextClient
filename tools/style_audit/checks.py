"""NextClient C++ checks. Inspect syntax nodes, never rewrite the input."""

import bisect
import json
import os
import re
import subprocess
import xml.etree.ElementTree as ET
from pathlib import Path

import clang_format
import tree_sitter_cpp
from tree_sitter import Language, Parser

CPP = Language(tree_sitter_cpp.language())
FORMATTER = (
    Path(clang_format.__file__).parent / "data/bin" / ("clang-format.exe" if os.name == "nt" else "clang-format")
)
TYPES = {"class_specifier", "struct_specifier", "enum_specifier", "union_specifier"}
CONTROLS = {"while_statement", "do_statement", "for_statement", "for_range_loop_statement", "switch_statement"}
RULE_IDS = {
    "auto-literal", "braces", "constant", "empty-assignment", "field-zero", "format", "format-incomplete",
    "func-alias", "header-body", "local-name", "member-order", "one-line", "parent-include", "parse",
    "pointer-cast", "pragma", "predicate", "raw-assert", "setter", "type-order",
}
MEMBER_GROUPS = {
    "private_types", "public_types", "private_fields", "private_static_fields", "public_fields",
    "private_methods", "public_methods", "private_static_methods", "public_static_methods",
}
PATTERN_FIELDS = {
    "constant": "required_pattern",
    "func-alias": "required_pattern",
    "local-name": "flag_pattern",
    "predicate": "flag_pattern",
    "setter": "flag_pattern",
}


def unique_keys(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"duplicate key {key!r}")
        result[key] = value
    return result


def require_keys(obj, expected, name):
    if not isinstance(obj, dict):
        raise ValueError(f"{name} must be an object")
    if obj.keys() != expected:
        raise ValueError(f"{name}: missing {sorted(expected - obj.keys())}, unknown {sorted(obj.keys() - expected)}")


class RuleSet:
    def __init__(self, data):
        config = json.loads(data, object_pairs_hook=unique_keys)
        require_keys(config, {"headers", "sources", "member_order", "manual", "rules"}, "configuration")
        for key in ("headers", "sources", "member_order", "manual"):
            items = config[key]
            if not isinstance(items, list) or not all(isinstance(item, str) and item.strip() for item in items):
                raise ValueError(f"{key} must be an array of nonempty strings")
            if len(items) != len(set(items)):
                raise ValueError(f"duplicate entry in {key}")

        self.manual = config["manual"]
        self.headers = set(config["headers"])
        self.sources = self.headers.union(config["sources"])
        if self.headers.intersection(config["sources"]):
            raise ValueError("headers and sources must have distinct extensions")
        for suffix in self.sources:
            if not re.fullmatch(r"\.[a-z0-9_+-]+", suffix):
                raise ValueError(f"invalid file extension {suffix!r}")

        order = config["member_order"]
        if set(order) != MEMBER_GROUPS:
            raise ValueError(f"invalid member_order groups: {sorted(set(order) ^ MEMBER_GROUPS)}")
        self.ranks = {group: rank for rank, group in enumerate(order)}

        require_keys(config["rules"], RULE_IDS, "rules")
        self.descriptions = {}
        self.levels = {}
        self.patterns = {}
        for name, rule in config["rules"].items():
            pattern = PATTERN_FIELDS.get(name)
            fields = {"level", "description"}
            if pattern:
                fields.add(pattern)
            require_keys(rule, fields, name)
            if not all(isinstance(value, str) and value.strip() for value in rule.values()):
                raise ValueError(f"{name} requires nonempty strings")
            if rule["level"] not in ("violation", "review", "format", "gap"):
                raise ValueError(f"invalid level for {name}: {rule['level']!r}")
            self.descriptions[name] = rule["description"]
            self.levels[name] = rule["level"]
            if pattern:
                try:
                    self.patterns[name] = re.compile(rule[pattern])
                except (re.error, OverflowError) as error:
                    raise ValueError(f"invalid {pattern} for {name}: {error}") from error


def walk(node):
    yield node
    for child in node.named_children:
        yield from walk(child)


def line(node):
    return node.start_point.row + 1


def text(node):
    return node.text.decode("utf-8", "replace") if node else ""


def field(node, name):
    return node.child_by_field_name(name)


def qualifiers(node):
    return {c.text for c in node.named_children if c.type in ("type_qualifier", "storage_class_specifier")}


def format_lines(path, data, ranges, style):
    args = [str(FORMATTER), "--style=file:" + str(style), "--assume-filename=" + path, "--output-replacements-xml"]
    args.extend(f"--lines={first}:{last}" for first, last in ranges)
    result = subprocess.run(args, input=data, capture_output=True, check=False)
    if result.returncode:
        raise RuntimeError(f"{path}: {result.stderr.decode(errors='replace')}")
    root = ET.fromstring(result.stdout)
    starts = [0] + [m.end() for m in re.finditer(b"\n", data)]
    for item in root.iter("replacement"):
        start = int(item.attrib["offset"])
        end = start + int(item.attrib["length"])
        yield ("format", bisect.bisect_right(starts, start), bisect.bisect_right(starts, end))
    if root.get("incomplete_format") == "true":
        yield ("format-incomplete", int(root.get("line", "1")), None)


def member_order(body, emit, ranks):
    public = body.parent.type != "class_specifier"
    previous = None
    for member in body.named_children:
        if member.type == "access_specifier":
            public = member.text == b"public"
            continue
        if member.type == "comment":
            continue
        if member.type not in ("field_declaration", "declaration", "function_definition", "alias_declaration"):
            previous = None
            continue
        decl = field(member, "declarator")
        ctype = field(member, "type")
        # Macros such as IMPLEMENT_REFCOUNTING can look like method declarations.
        if not ctype and re.match(rb"[A-Z][A-Z_0-9]+\s*\(", member.text):
            previous = None
            continue
        static = b"static" in qualifiers(member)
        if member.type == "alias_declaration" or (not decl and ctype and ctype.type in TYPES):
            group = "public_types" if public else "private_types"
        elif decl is None:
            continue
        elif member.type == "function_definition" or any(
            n.type == "function_declarator"
            and field(n, "declarator")
            and field(n, "declarator").type != "parenthesized_declarator"
            for n in walk(decl)
        ):
            if static:
                group = "public_static_methods" if public else "private_static_methods"
            else:
                group = "public_methods" if public else "private_methods"
        else:
            group = "public_fields" if public else ("private_static_fields" if static else "private_fields")
        rank = ranks[group]
        if previous and rank < previous[0]:
            emit("member-order", member, previous[1])
        previous = rank, member


def functions(node, is_header, emit, patterns):
    body = field(node, "body")
    decl = field(node, "declarator")
    if not body or not decl or body.type != "compound_statement":
        return
    if body.named_child_count and line(body) == body.end_point.row + 1:
        emit("one-line", body)
    if is_header and not qualifiers(node) & {b"constexpr", b"consteval"}:
        scope = node.parent
        while scope and scope.type != "template_declaration":
            scope = scope.parent
        if not scope:
            emit("header-body", decl)
    name = field(decl, "declarator")
    if not name:
        return
    name = text(name).split("::")[-1]
    if patterns["setter"].fullmatch(name):
        emit("setter", decl)
    if (
        patterns["predicate"].fullmatch(name)
        and text(field(node, "type")) == "bool"
        and text(field(decl, "parameters")) == "()"
        and re.fullmatch(rb"\{\s*return\s+!?[a-zA-Z_]\w*\s*;\s*\}", body.text)
    ):
        emit("predicate", decl, body.named_children[0])


def alias_name(node):
    decl = field(node, "type" if node.type == "alias_declaration" else "declarator")
    while decl:
        if decl.type in ("function_declarator", "abstract_function_declarator"):
            ptr = field(decl, "declarator")
            if not ptr or ptr.type not in ("parenthesized_declarator", "abstract_parenthesized_declarator"):
                return None
            if any(c.type in ("pointer_declarator", "abstract_pointer_declarator") for c in ptr.named_children):
                if node.type == "alias_declaration":
                    return field(node, "name")
                return next((n for n in walk(ptr) if n.type == "type_identifier"), None)
            break
        decl = field(decl, "declarator")


def check_names(node, emit, patterns):
    is_constant = b"constexpr" in qualifiers(node)
    local = node.parent.type in ("compound_statement", "for_statement")
    for decl in node.children_by_field_name("declarator"):
        name = decl
        while name and name.type in (
            "init_declarator",
            "pointer_declarator",
            "reference_declarator",
            "array_declarator",
        ):
            name = field(name, "declarator") or next(iter(name.named_children), None)
        if not name or name.type not in ("identifier", "field_identifier"):
            continue
        if is_constant:
            if not patterns["constant"].fullmatch(text(name)):
                emit("constant", name)
        elif local and patterns["local-name"].fullmatch(text(name)):
            emit("local-name", name)
        value = field(decl, "value")
        if (
            local
            and value
            and text(field(node, "type")) == "auto"
            and value.type in ("number_literal", "true", "false", "char_literal")
        ):
            emit("auto-literal", name, value)


def check(path, data, ranges, new, style, rules):
    touched = {n for a, b in ranges for n in range(a, b + 1)}
    lines = data.split(b"\n")
    header = Path(path).suffix.lower() in rules.headers
    results = {}

    def add(rule, number):
        results[rule, number] = {
            "rule": rule,
            "line": number,
            "level": rules.levels[rule],
            "excerpt": lines[number - 1].decode("utf-8", "replace").strip()[:150],
        }

    def emit(rule, *anchors):
        for anchor in anchors:
            if anchor and line(anchor) in touched:
                add(rule, line(anchor))
                return

    if not touched:
        if new and header:
            add("pragma", 1)
        return list(results.values())

    for rule, start, end in format_lines(path, data, ranges, style):
        if end is None:
            add(rule, min(max(start, 1), len(lines)))
        else:
            changed = next((n for n in range(start, end + 1) if n in touched), None)
            if changed:
                add(rule, changed)

    root = Parser(CPP).parse(data).root_node
    has_pragma = False
    for node in walk(root):
        kind = node.type
        if node.is_error or node.is_missing:
            changed = next((n for n in range(line(node), node.end_point.row + 2) if n in touched), None)
            if changed:
                add("parse", changed)
        if kind == "preproc_call" and re.match(rb"#\s*pragma\s+once\b", node.text):
            has_pragma = True
        elif kind == "preproc_include":
            path_node = field(node, "path")
            if ".." in text(path_node).strip('<>"').replace("\\", "/").split("/"):
                emit("parent-include", node, path_node)
        elif kind == "function_definition":
            functions(node, header, emit, rules.patterns)
        elif kind in CONTROLS | {"if_statement", "else_clause"}:
            body = field(node, "consequence" if kind == "if_statement" else "body")
            if kind == "else_clause" and node.named_children:
                body = node.named_children[-1]
                if body.type == "if_statement":
                    continue
            if body and not body.has_error and body.type != "compound_statement":
                emit("braces", node, body)
            elif body and body.named_child_count and line(body) == body.end_point.row + 1:
                emit("one-line", body)
        elif kind in ("field_declaration", "declaration"):
            check_names(node, emit, rules.patterns)
            if kind == "field_declaration" and b"static" not in qualifiers(node):
                for value in node.children_by_field_name("default_value"):
                    if (
                        value.prev_sibling
                        and value.prev_sibling.type == "="
                        and re.fullmatch(rb"false|nullptr|0(?:\.0*)?[uUlLfF]*", value.text)
                        and not any(n.type == "function_declarator" for n in walk(node))
                    ):
                        emit("field-zero", value)
        elif kind == "assignment_expression":
            value = field(node, "right")
            if value and value.type == "initializer_list" and not value.named_child_count:
                emit("empty-assignment", node, value)
        elif kind in ("alias_declaration", "type_definition"):
            name = alias_name(node)
            if name and not rules.patterns["func-alias"].fullmatch(text(name)):
                emit("func-alias", name)
        elif kind == "cast_expression":
            target = field(node, "type")
            if target and any(c.type == "abstract_pointer_declarator" for c in walk(target)):
                emit("pointer-cast", node)
        elif kind == "raw_string_literal" and b"\\" in node.text:
            parent = node.parent
            while parent and parent.type != "compound_statement":
                if parent.type == "call_expression" and re.match(
                    r"(ASSERT|EXPECT)_", text(field(parent, "function"))
                ):
                    emit("raw-assert", node, parent)
                    break
                parent = parent.parent
        elif kind == "field_declaration_list":
            member_order(node, emit, rules.ranks)
        elif kind in ("translation_unit", "declaration_list"):
            function = None
            for child in node.named_children:
                if child.type == "function_definition":
                    function = child
                elif function and child.type in TYPES and field(child, "body"):
                    emit("type-order", child, function)

    if new and header and not has_pragma:
        add("pragma", 1)
    return sorted(results.values(), key=lambda item: (item["line"], item["rule"]))
