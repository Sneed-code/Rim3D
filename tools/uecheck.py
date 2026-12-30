#!/usr/bin/env python3
"""Cloud check of the Unreal-side C++ (game/Source) for the mistakes that most often broke PR builds on the PC.

The cloud can't run Unreal's compiler, so this reads the code with a C++ parser (tree-sitter) and flags, in MSVC's words:
  C4456 / C4457 / C4458  a local, lambda or parameter name that hides an outer local, a parameter or a class member
                         (members of our own classes and of the Unreal base classes in tools/uecheck_ue_members.json);
  C2027-include          a sim type (colony::X) used without including the sim header that defines it, including the
                         `Sim->things().spawn(...)` kind where an accessor returns a type its header only forward-declares
                         (it compiled on main only because a unity blob happened to include the header earlier);
  unity-clash            two .cpp files of one module that define the same name in an anonymous namespace or as
                         file-static (a unity build pastes them into one file);
  C2065                  a name a function or lambda uses but only another function or lambda of the file declares
                         (a merge moved the local; 667);
  braces                 unbalanced { } ( ) [ ] in a file.
It also runs tools/check_lessons.py: mistakes that failed a PC test once (its own list says which).

Usage:
    python3 tools/uecheck.py                 # every file under game/Source; exit 1 on any finding
    python3 tools/uecheck.py --base origin/main   # only report findings in files changed since origin/main
    python3 tools/uecheck.py --make-ue-members <dir with engine headers>   # rebuild tools/uecheck_ue_members.json
    python3 tools/uecheck.py --add-ue-members <engine header or dir>...    # add the classes a new Unreal base brings

Needs `pip install tree-sitter==0.25.2 tree-sitter-cpp==0.23.4` (CI installs it). It can't see everything the compiler
sees (no Unreal headers), so the PC still compiles every PR; this catches the common one-liners before a push.
"""

import argparse
import json
import re
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check_lessons  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "game" / "Source"
LIVE_GAS = ROOT / "game" / "Plugins" / "LiveGas" / "Source"  # Unreal code too, unlike the sim's plugin
WILD_FIRE = ROOT / "game" / "Plugins" / "WildFire" / "Source"
SIM_INC = ROOT / "game" / "Plugins" / "ColonySim" / "Source" / "ColonySim" / "Public"
UE_MEMBERS = Path(__file__).resolve().parent / "uecheck_ue_members.json"

try:
    import tree_sitter_cpp
    from tree_sitter import Language, Parser
except ImportError:  # pragma: no cover - told to the user below
    Parser = None

# Unreal macros that confuse a plain C++ parser: blanked (same length, newlines kept) before parsing.
UE_MACROS = re.compile(
    rb"\b(UCLASS|USTRUCT|UENUM|UPROPERTY|UFUNCTION|UMETA|UINTERFACE|UPARAM|UDELEGATE|GENERATED_BODY|GENERATED_UCLASS_BODY|"
    rb"GENERATED_USTRUCT_BODY|GENERATED_IINTERFACE_BODY|GENERATED_UINTERFACE_BODY|UE_DEPRECATED|DECLARE_[A-Z_]+|"
    rb"DEFINE_[A-Z_]+|IMPLEMENT_[A-Z_]+|ENUM_CLASS_FLAGS|PRAGMA_[A-Z_]+|THIRD_PARTY_INCLUDES_[A-Z]+|"
    rb"UE_INLINE_GENERATED_CPP_BY_NAME|ENUM_RANGE_BY_[A-Z_]+|UE_NONCOPYABLE|UE_DECLARE_[A-Z_]+|UE_DEFINE_[A-Z_]+)\s*\(")
UE_WORDS = re.compile(rb"\b[A-Z0-9]+_API\b|\bFORCEINLINE\b|\bFORCENOINLINE\b|\bFORCEINLINE_DEBUGGABLE\b|"
                      rb"\bUE_NODISCARD\b|\bCONSTEXPR\b|\bUE_AUTORTFM_[A-Z_]+\b(?!\s*\()|\bvirtual\s+(?=~)")
ENDS_WITH_SEMI = (b"DECLARE", b"DEFINE", b"IMPLEMENT", b"ENUM_CLASS", b"UE_DE", b"ENUM_RANGE")


def ucBlank(b):
    return bytes(c if c == 10 else 32 for c in b)


def ucPrep(src):
    """Unreal macros blanked out so tree-sitter sees plain C++; offsets and line numbers stay the same."""
    out = bytearray(src)
    for m in UE_MACROS.finditer(src):
        i, depth = m.end(), 1
        while i < len(src) and depth:
            c = src[i]
            depth += (c == 40) - (c == 41)
            i += 1
        if src[i:i + 1] == b";" and m.group(1).startswith(ENDS_WITH_SEMI):
            i += 1
        out[m.start():i] = ucBlank(src[m.start():i])
    for m in UE_WORDS.finditer(src):
        out[m.start():m.end()] = b" " * (m.end() - m.start())
    return bytes(out)


def ucParser():
    if Parser is None:
        sys.exit("uecheck: needs the C++ parser: pip install tree-sitter==0.25.2 tree-sitter-cpp==0.23.4")
    return Parser(Language(tree_sitter_cpp.language()))


def ucText(node):
    return node.text.decode("utf-8", "replace")


def ucDeclName(d):
    """The identifier a declarator declares (x in `int* x = 1`, `T& x`, `x[3]`), or None."""
    while d is not None:
        t = d.type
        if t in ("identifier", "field_identifier"):
            return ucText(d)
        if t in ("init_declarator", "pointer_declarator", "reference_declarator", "array_declarator",
                 "attributed_declarator", "parenthesized_declarator", "optional_parameter_declaration",
                 "parameter_declaration", "variadic_parameter_declaration"):
            d = d.child_by_field_name("declarator") or next((c for c in d.named_children if c.type.endswith(
                "declarator") or c.type in ("identifier", "field_identifier")), None)
            continue
        return None
    return None


def ucBindingNames(d):
    """Names of a structured binding `auto [a, b] = ...`."""
    return [ucText(c) for c in d.named_children if c.type == "identifier"]


# ---------------------------------------------------------------- classes and their members

def ucClassMembers(tree, out, where=None):
    """Collects every class/struct in a parsed file: data member names and base class names.
    out: name -> list of definitions {"file", "bases", "members"} (two files may each have their own FLook)."""
    def walk(n):
        if n.type in ("class_specifier", "struct_specifier") and n.child_by_field_name("body") is not None:
            name = n.child_by_field_name("name")
            if name is not None:
                nm = ucText(name).split("::")[-1]
                rec = {"file": where, "bases": [], "members": []}
                out.setdefault(nm, []).append(rec)
                for c in n.named_children:
                    if c.type == "base_class_clause":
                        for b in c.named_children:
                            if b.type in ("type_identifier", "qualified_identifier", "template_type"):
                                bn = ucText(b).split("<")[0].split("::")[-1]
                                if bn not in rec["bases"]:
                                    rec["bases"].append(bn)
                for f in n.child_by_field_name("body").named_children:
                    if f.type != "field_declaration":
                        continue
                    for d in f.children_by_field_name("declarator"):
                        if d.type == "function_declarator":
                            continue
                        nm2 = ucDeclName(d)
                        if nm2 and nm2 not in rec["members"]:
                            rec["members"].append(nm2)
        for c in n.named_children:
            walk(c)
    walk(tree.root_node)


def ucPickClass(cls, classes, near):
    """The definition of cls seen from a file: its own, else one in the headers it includes, else the only one."""
    defs = classes.get(cls) or []
    for want in near:
        got = [d for d in defs if d["file"] is not None and str(d["file"]) in want]
        if got:
            return got[0]
    project = [d for d in defs if d["file"] is not None]
    if len(project) == 1:
        return project[0]
    engine = [d for d in defs if d["file"] is None]
    return engine[0] if engine and not project else None


def ucAllMembers(cls, classes, near, seen=None):
    seen = seen if seen is not None else set()
    if cls in seen:
        return set()
    seen.add(cls)
    d = ucPickClass(cls, classes, near)
    if d is None:
        return set()
    got = set(d["members"])
    for b in d["bases"]:
        got |= ucAllMembers(b, classes, near, seen)
    return got


def ucFileGlobals(tree):
    """Variables declared at file level outside named namespaces (global or anonymous namespace): C4459 material."""
    names = set()

    def scan(container):
        for c in container.named_children:
            if c.type == "namespace_definition":
                if c.child_by_field_name("name") is None and c.child_by_field_name("body") is not None:
                    scan(c.child_by_field_name("body"))
            elif c.type == "declaration":
                for d in c.children_by_field_name("declarator"):
                    if d.type != "function_declarator":
                        nm = ucDeclName(d)
                        if nm:
                            names.add(nm)
    scan(tree.root_node)
    return names


# ---------------------------------------------------------------- C4456 / C4457 / C4458

class ucShadow:
    """Walks one function body with a stack of scopes, the way MSVC's /W4 shadow warnings see it."""

    def __init__(self, path, members, globals_, report):
        self.path, self.members, self.globals, self.report = path, members, globals_, report

    def hit(self, node, name, code):
        what = {"C4456": "hides previous local declaration", "C4458": "hides class member",
                "C4459": "hides global declaration (a file-level name in this or another file of the module: unity "
                         "builds put them together)"}[code]
        self.report(self.path, node.start_point[0] + 1, code, f"declaration of '{name}' {what}")

    def declare(self, node, name, scopes):
        if not name:
            return
        for s in reversed(scopes):
            if name in s["names"]:
                if s["names"][name] != "param":  # Unreal turns on 4456, 4458, 4459 but not 4457
                    self.hit(node, name, "C4456")
                break
        else:
            if name in self.members:
                self.hit(node, name, "C4458")
            elif name in self.globals:
                self.hit(node, name, "C4459")
        scopes[-1]["names"][name] = "local" if scopes[-1]["kind"] != "params" else "param"

    def params(self, plist, scopes):
        scope = {"kind": "params", "names": {}}
        scopes.append(scope)
        for p in plist.named_children if plist is not None else []:
            name = ucDeclName(p.child_by_field_name("declarator")) if p.child_by_field_name("declarator") else None
            if name:
                self.declare(p, name, scopes)
        return scope

    def run(self, fn):
        decl = fn.child_by_field_name("declarator")
        while decl is not None and decl.type != "function_declarator":
            decl = decl.child_by_field_name("declarator")
        scopes = []
        self.params(decl.child_by_field_name("parameters") if decl is not None else None, scopes)
        body = fn.child_by_field_name("body")
        if body is not None:
            self.block(body, scopes)

    def block(self, node, scopes, new_scope=True):
        if new_scope:
            scopes.append({"kind": "block", "names": {}})
        for c in node.named_children:
            self.stmt(c, scopes)
        if new_scope:
            scopes.pop()

    def stmt(self, n, scopes):
        t = n.type
        if t == "compound_statement":
            self.block(n, scopes)
        elif t == "declaration":
            for d in n.children_by_field_name("declarator"):
                if d.type == "function_declarator":
                    continue
                init = d.child_by_field_name("value") if d.type == "init_declarator" else None
                if init is not None:
                    self.expr(init, scopes)
                if d.type == "structured_binding_declarator" or (
                        d.type == "init_declarator" and d.child_by_field_name("declarator") is not None
                        and d.child_by_field_name("declarator").type == "structured_binding_declarator"):
                    sb = d if d.type == "structured_binding_declarator" else d.child_by_field_name("declarator")
                    for nm in ucBindingNames(sb):
                        self.declare(d, nm, scopes)
                else:
                    self.declare(d, ucDeclName(d), scopes)
        elif t in ("for_statement", "for_range_loop", "if_statement", "while_statement", "switch_statement"):
            scopes.append({"kind": "block", "names": {}})
            for c in n.named_children:
                if c.type == "declaration":
                    self.stmt(c, scopes)
                elif t == "for_range_loop" and c == n.child_by_field_name("declarator"):
                    if c.type == "structured_binding_declarator":
                        for nm in ucBindingNames(c):
                            self.declare(c, nm, scopes)
                    else:
                        self.declare(c, ucDeclName(c), scopes)
                elif c.type == "condition_clause":
                    for cc in c.named_children:
                        if cc.type == "declaration":
                            self.stmt(cc, scopes)
                        elif cc.type == "init_statement":
                            for d in cc.named_children:
                                self.stmt(d, scopes)
                        else:
                            self.expr(cc, scopes)
                elif c.type in ("compound_statement",):
                    self.block(c, scopes)
                elif c.type == "else_clause":
                    for cc in c.named_children:
                        self.stmt(cc, scopes)
                else:
                    self.stmt(c, scopes)
            scopes.pop()
        elif t in ("class_specifier", "struct_specifier", "function_definition"):
            return  # a local class: its own scopes
        else:
            for c in n.named_children:
                self.stmt(c, scopes) if c.type.endswith("statement") or c.type == "declaration" else self.expr(c, scopes)

    def expr(self, n, scopes):
        if n.type == "lambda_expression":
            # MSVC checks a lambda on its own: outer locals don't count (main has that), class members count for its
            # parameters (vd8uyh: C4458 on a lambda parameter) but not for locals in its body (main has that too).
            decl = n.child_by_field_name("declarator")
            plist = decl.child_by_field_name("parameters") if decl is not None else None
            own = []
            ucShadow(self.path, self.members, self.globals, self.report).params(plist, own)
            body = n.child_by_field_name("body")
            if body is not None:
                ucShadow(self.path, set(), self.globals, self.report).block(body, own)
            return
        for c in n.named_children:
            if c.type in ("compound_statement",):
                self.block(c, scopes)
            else:
                self.expr(c, scopes)


# ---------------------------------------------------------------- C2065: a name only another function declares

UC_SCOPES = ("function_definition", "lambda_expression", "compound_statement", "for_statement", "for_range_loop",
             "if_statement", "while_statement", "switch_statement", "catch_clause")
# Unreal names a function sees from engine headers (log verbosities and the like)
UC_UE_GLOBALS = {"Log", "Display", "Warning", "Error", "Fatal", "Verbose", "VeryVerbose", "All", "NoLogging",
                 "SetColor"}
UC_DECLS = ("declaration", "parameter_declaration", "optional_parameter_declaration", "variadic_parameter_declaration")


def ucScopeNames(scope):
    """Names a scope declares itself (not inside a nested scope): locals, parameters, loop variables, init-captures."""
    names = set()

    def walk(n):
        for c in n.named_children:
            if c.type in UC_SCOPES:
                if c.type == "function_definition":  # a local class's method
                    d = c.child_by_field_name("declarator")
                    while d is not None and d.type != "function_declarator":
                        d = d.child_by_field_name("declarator")
                    if d is not None and d.child_by_field_name("declarator") is not None:
                        names.add(ucText(d.child_by_field_name("declarator")))
                continue
            if c.type in UC_DECLS:
                for d in c.children_by_field_name("declarator"):
                    if d.type == "function_declarator":  # `FFoo Name(Arg);` in a body reads as a function declaration
                        d = d.child_by_field_name("declarator")
                    nm = ucDeclName(d)
                    if nm:
                        names.add(nm)
            elif c.type == "structured_binding_declarator":
                names.update(ucBindingNames(c))
            elif c.type == "field_declaration":  # a local class's members (its own functions use them)
                for d in c.children_by_field_name("declarator"):
                    if d.type == "function_declarator":
                        d = d.child_by_field_name("declarator")
                    nm = ucDeclName(d)
                    if nm:
                        names.add(nm)
            elif c.type == "lambda_capture_initializer" and c.named_children:
                names.add(ucText(c.named_children[0]))
            if c.type == "for_range_loop":
                continue
            walk(c)
    if scope.type == "for_range_loop":
        d = scope.child_by_field_name("declarator")
        if d is not None:
            if d.type == "structured_binding_declarator" or any(
                    x.type == "structured_binding_declarator" for x in d.named_children):
                sb = d if d.type == "structured_binding_declarator" else next(
                    x for x in d.named_children if x.type == "structured_binding_declarator")
                names.update(ucBindingNames(sb))
            else:
                nm = ucDeclName(d)
                if nm:
                    names.add(nm)
    walk(scope)
    return names


def ucOutsideNames(node, out):
    """Names a function can see without declaring them: everything declared at namespace level (globals, functions,
    types, enumerators, macros) in any file. Class members are added per function (its own class and bases)."""
    t = node.type
    if t == "function_definition":
        decl = node.child_by_field_name("declarator")
        while decl is not None and decl.type != "function_declarator":
            decl = decl.child_by_field_name("declarator")
        name = decl.child_by_field_name("declarator") if decl is not None else None
        if name is not None:
            out.add(ucText(name).split("::")[-1])
        return
    if t in ("field_declaration_list",):
        for c in node.named_children:  # methods, nested types and enumerators of a class are reachable by name too
            if c.type in ("enum_specifier", "class_specifier", "struct_specifier", "function_definition"):
                ucOutsideNames(c, out)
            elif c.type in ("field_declaration", "declaration"):
                for d in c.children_by_field_name("declarator"):
                    if d.type == "function_declarator" and d.child_by_field_name("declarator") is not None:
                        out.add(ucText(d.child_by_field_name("declarator")).split("::")[-1])
        return
    if t == "enum_specifier" and any(c.type in ("class", "struct") for c in node.children):
        return  # `enum class` values are only seen as EFoo::Value
    if t == "parameter_list":  # a prototype's parameter names are not visible anywhere
        return
    if t == "identifier":  # (type names are left out: a local `Mesh` is not excused by some header's struct Mesh)
        out.add(ucText(node))
    for c in node.named_children:
        ucOutsideNames(c, out)


def ucUndeclared(path, tree, outside, members_of, report):
    """C2065: a name used in a function or lambda that no enclosing scope declares, but that another function or
    lambda of the same file declares as a local. A merge that moves a local into another lambda (667: Asset and Mesh
    moved into OnFrame while Verify still used them) compiles nowhere, and only the PC compiler would say so."""
    locals_ = set()
    uses = []

    def walk(n, stack):
        if n.type in UC_SCOPES:
            own = ucScopeNames(n)
            locals_.update(own)
            stack = stack + [own]
        elif n.type == "identifier":
            p = n.parent
            if p is not None and p.type == "template_function" and p.parent is not None:
                p = p.parent  # FMath::Max<int64>(...)
            if p is not None and p.type not in ("qualified_identifier", "lambda_capture_initializer"):
                nm = ucText(n)
                if not any(nm in s for s in stack):
                    uses.append((n, nm))
            return
        for c in n.named_children:
            walk(c, stack)

    def top(n):
        for c in n.named_children:
            if c.type == "function_definition":
                walk(c, [members_of(c)])
            else:
                top(c)
    top(tree.root_node)
    seen = set()
    for n, nm in uses:
        if nm in locals_ and nm not in outside and (n.start_point[0], nm) not in seen:
            seen.add((n.start_point[0], nm))
            report(path, n.start_point[0] + 1, "C2065",
                   f"'{nm}' is not declared here: only another function or lambda in this file declares it")


def ucFunctionClass(fn, file_classes):
    """The class a member function belongs to: `void AFoo::Bar()` or defined inside the class body."""
    decl = fn.child_by_field_name("declarator")
    while decl is not None and decl.type != "function_declarator":
        decl = decl.child_by_field_name("declarator")
    if decl is not None:
        name = decl.child_by_field_name("declarator")
        if name is not None and name.type == "qualified_identifier":
            scope = name.child_by_field_name("scope")
            if scope is not None:
                return ucText(scope).split("<")[0].split("::")[-1]
    p = fn.parent
    while p is not None:
        if p.type in ("class_specifier", "struct_specifier") and p.child_by_field_name("name") is not None:
            return ucText(p.child_by_field_name("name")).split("::")[-1]
        p = p.parent
    return None


def ucFunctions(node):
    if node.type == "function_definition":
        yield node
    for c in node.named_children:
        if c.type == "function_definition":
            yield c
            for d in c.named_children:  # local classes inside functions
                if d.type == "compound_statement":
                    for e in ucLocalClassFns(d):
                        yield e
        else:
            yield from ucFunctions(c)


def ucLocalClassFns(node):
    for c in node.named_children:
        if c.type in ("class_specifier", "struct_specifier"):
            yield from ucFunctions(c)
        elif c.type not in ("lambda_expression",):
            yield from ucLocalClassFns(c)


# ---------------------------------------------------------------- includes of sim types

def ucIncludes(src):
    return re.findall(r'^\s*#\s*include\s*"([^"]+)"', src, re.M)


def ucResolve(inc, here):
    for base in (here.parent, SIM_INC, here.parent.parent):
        p = (base / inc)
        if p.exists():
            return p.resolve()
    for mod in SRC.iterdir() if SRC.exists() else []:
        p = mod / inc
        if p.exists():
            return p.resolve()
    return None


class ucSimIndex:
    """Where each sim type and free function is defined, and which accessors return a forward-declared-only type."""

    def __init__(self, parser):
        self.defined = {}  # name -> header (relative to SIM_INC)
        self.accessor = {}  # method name -> sim type it returns by reference/pointer, if its header only declares it
        acc_seen = {}
        for h in sorted((SIM_INC / "ColonySim").glob("*.h")):
            rel = "ColonySim/" + h.name
            text = h.read_text(encoding="utf-8", errors="replace")
            body = re.sub(r"//[^\n]*|/\*.*?\*/", " ", text, flags=re.S)
            for m in re.finditer(r"^(?:\s*)(?:class|struct|enum\s+class|enum)\s+(?:COLONY_API\s+)?([A-Z]\w*)\b[^;(]*?\{",
                                 body, re.M):
                self.defined.setdefault(m.group(1), rel)
            for m in re.finditer(r"^\s*using\s+([A-Z]\w*)\s*=", body, re.M):
                self.defined.setdefault(m.group(1), rel)
            fwd = set(re.findall(r"^\s*(?:class|struct)\s+([A-Z]\w*)\s*;", body, re.M))
            for m in re.finditer(r"^\s*(?:const\s+)?([A-Z]\w*)\s*[&*]\s*([a-z]\w*)\s*\(\s*\)", body, re.M):
                if m.group(1) in fwd:
                    acc_seen.setdefault(m.group(2), set()).add(m.group(1))
        self.accessor = {k: next(iter(v)) for k, v in acc_seen.items() if len(v) == 1}
        self._closure = {}

    def closure(self, path):
        """Project and sim headers a file includes, directly or through other project headers."""
        path = Path(path).resolve()
        if path in self._closure:
            return self._closure[path]
        self._closure[path] = set()
        got = set()
        try:
            text = path.read_text(encoding="utf-8", errors="replace")
        except OSError:
            return got
        for inc in ucIncludes(text):
            p = ucResolve(inc, path)
            if p is None:
                continue
            got.add(p)
            got |= self.closure(p)
        self._closure[path] = got
        return got

    def check(self, path, report):
        text = path.read_text(encoding="utf-8", errors="replace")
        code = re.sub(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"', lambda m: re.sub(r"[^\n]", " ", m.group(0)), text,
                      flags=re.S)
        have = {str(p) for p in self.closure(path)}
        own = path.resolve()

        def has(rel):
            target = (SIM_INC / rel).resolve()
            return str(target) in have or target == own

        done = set()
        for m in re.finditer(r"\bcolony::([A-Z]\w*)(\s*[*&](?![&=]))?", code):
            name, ptr = m.group(1), m.group(2)
            rel = self.defined.get(name)
            if rel is None or ptr or (name, rel) in done:
                continue
            if re.search(r"(TWeakPtr|TSharedPtr|TSharedRef|TUniquePtr|std::unique_ptr|std::shared_ptr)<\s*(const\s+)?$",
                         code[max(0, m.start() - 40):m.start()]):
                continue  # a smart pointer member only needs a declaration where it is declared
            # A use like `class colony::Foo;` or a friend declaration needs no definition.
            if re.search(r"\b(class|struct|friend)\s*$", code[max(0, m.start() - 20):m.start()]):
                continue
            if not has(rel):
                done.add((name, rel))
                line = code.count("\n", 0, m.start()) + 1
                report(path, line, "C2027-include", f"colony::{name} is used but \"{rel}\" isn't included "
                                                    f"(add #include \"{rel}\")")
        for m in re.finditer(r"\b([a-z]\w*)\s*\(\s*\)\s*(\.|->)", code):
            typ = self.accessor.get(m.group(1))
            rel = self.defined.get(typ) if typ else None
            if rel is None or (typ, rel) in done or has(rel):
                continue
            done.add((typ, rel))
            line = code.count("\n", 0, m.start()) + 1
            report(path, line, "C2027-include", f"{m.group(1)}() returns colony::{typ}, which needs \"{rel}\" "
                                                f"(add #include \"{rel}\")")


# ---------------------------------------------------------------- unity clashes and braces

def ucFileLocalNames(tree):
    """Names a .cpp defines at file level inside `namespace {` or as `static` (unity builds paste files together)."""
    names = {}

    def add(name, node):
        if name:
            names.setdefault(name, node.start_point[0] + 1)

    def topdecls(container, anon):
        for c in container.named_children:
            if c.type == "namespace_definition":
                inner = c.child_by_field_name("body")
                if inner is not None:
                    topdecls(inner, anon or c.child_by_field_name("name") is None)
                continue
            if c.type == "linkage_specification" or c.type == "declaration_list":
                continue
            is_static = any(ch.type == "storage_class_specifier" and ucText(ch) == "static" for ch in c.children)
            if not (anon or is_static):
                continue
            if c.type == "function_definition":
                d = c.child_by_field_name("declarator")
                while d is not None and d.type != "function_declarator":
                    d = d.child_by_field_name("declarator")
                if d is not None and d.child_by_field_name("declarator") is not None:
                    nm = ucText(d.child_by_field_name("declarator"))
                    if "::" not in nm and not nm.startswith("operator"):
                        add(nm, c)
            elif c.type == "declaration":
                for d in c.children_by_field_name("declarator"):
                    if d.type == "function_declarator":
                        continue
                    add(ucDeclName(d), c)
            elif anon and c.type in ("class_specifier", "struct_specifier", "enum_specifier"):
                nm = c.child_by_field_name("name")
                if nm is not None and c.child_by_field_name("body") is not None:
                    add(ucText(nm), c)
            elif anon and c.type in ("type_definition", "alias_declaration"):
                nm = c.child_by_field_name("name") or c.child_by_field_name("declarator")
                if nm is not None:
                    add(ucText(nm), c)
    topdecls(tree.root_node, False)
    return names


def ucBraces(path, src, report):
    code = re.sub(rb'//[^\n]*|/\*.*?\*/|R"([^(]*)\(.*?\)\1"|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])+\'',
                  lambda m: re.sub(rb"[^\n]", b" ", m.group(0)), src, flags=re.S)
    code = re.sub(rb"^\s*#[^\n]*(\\\n[^\n]*)*", lambda m: re.sub(rb"[^\n]", b" ", m.group(0)), code, flags=re.M)
    pairs = {ord(")"): ord("("), ord("]"): ord("["), ord("}"): ord("{")}
    stack = []
    line = 1
    for c in code:
        if c == 10:
            line += 1
        elif c in (40, 91, 123):
            stack.append((c, line))
        elif c in pairs:
            if not stack or stack[-1][0] != pairs[c]:
                report(path, line, "braces", f"unmatched '{chr(c)}'")
                return
            stack.pop()
    if stack:
        report(path, stack[-1][1], "braces", f"'{chr(stack[-1][0])}' is never closed")


# ---------------------------------------------------------------- driver

def ucModule(f):
    try:
        return Path(f).resolve().relative_to(SRC.resolve()).parts[0]
    except ValueError:
        return ""


def ucChangedFiles(base):
    out = subprocess.run(["git", "-C", str(ROOT), "diff", "--name-only", f"{base}...HEAD"], capture_output=True,
                         text=True)
    if out.returncode != 0:
        sys.exit(f"uecheck: git diff {base}...HEAD failed: {out.stderr.strip()}")
    extra = subprocess.run(["git", "-C", str(ROOT), "diff", "--name-only", "HEAD"], capture_output=True, text=True)
    files = set(out.stdout.split()) | set(extra.stdout.split())
    return {str((ROOT / f).resolve()) for f in files}


def ucRun(files=None, only=None):
    """All checks over game/Source. files: the files to read (default all); only: report findings only for these."""
    parser = ucParser()
    findings = []

    def report(path, line, code, msg):
        p = Path(path).resolve()
        if only is None or str(p) in only:
            findings.append((str(p.relative_to(ROOT)).replace("\\", "/"), line, code, msg))

    files = files or sorted(p for root in (SRC, LIVE_GAS, WILD_FIRE) for p in root.rglob("*") if p.suffix in (".cpp", ".h"))
    parsed = {}
    classes = {}
    try:
        ue = json.loads(UE_MEMBERS.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        ue = {}
    for k, v in ue.items():
        classes.setdefault(k, []).append({"file": None, "bases": list(v.get("bases", [])),
                                          "members": list(v.get("members", []))})
    for f in files:
        src = f.read_bytes()
        ucBraces(f, src, report)
        tree = parser.parse(ucPrep(src))
        parsed[f] = tree
        ucClassMembers(tree, classes, f.resolve())
    idx = ucSimIndex(parser)
    # file-level variables a local may hide (C4459): any header's, and any .cpp's of the same module (unity)
    header_globals, module_globals = set(), {}
    for f, tree in parsed.items():
        g = ucFileGlobals(tree)
        if f.suffix == ".h":
            header_globals |= g
        else:
            module_globals.setdefault(ucModule(f), set()).update(g)
    # shadowing
    for f, tree in parsed.items():
        near = [{str(f.resolve())}, {str(p) for p in idx.closure(f)}]
        if f.suffix == ".cpp":
            own_h = f.with_suffix(".h")
            near.insert(1, {str(own_h.resolve())})
        globals_ = header_globals | module_globals.get(ucModule(f), set())
        for fn in ucFunctions(tree.root_node):
            cls = ucFunctionClass(fn, classes)
            members = ucAllMembers(cls, classes, near) if cls else set()
            ucShadow(f, members, globals_, report).run(fn)
    # names only another function declares (C2065)
    outside = set(UC_UE_GLOBALS)
    for tree in parsed.values():
        ucOutsideNames(tree.root_node, outside)
    for f, tree in parsed.items():
        near = [{str(f.resolve())}, {str(p) for p in idx.closure(f)}]
        if f.suffix == ".cpp":
            near.insert(1, {str(f.with_suffix(".h").resolve())})

        def members_of(fn, near=near):
            cls = ucFunctionClass(fn, classes)
            return set(ucAllMembers(cls, classes, near)) if cls else set()
        ucUndeclared(f, tree, outside, members_of, report)
    # unity clashes, per module
    by_mod = {}
    for f, tree in parsed.items():
        if f.suffix != ".cpp":
            continue
        mod = ucModule(f)
        for name, line in ucFileLocalNames(tree).items():
            by_mod.setdefault((mod, name), []).append((f, line))
    for (mod, name), where in sorted(by_mod.items(), key=lambda kv: str(kv[0])):
        if len(where) > 1:
            others = ", ".join(Path(w[0]).name for w in where)
            for f, line in where:
                report(f, line, "unity-clash", f"'{name}' is file-local in several {mod} files ({others}): a unity build "
                                               f"puts them in one file; give it a file-unique name")
    # sim includes
    for f in parsed:
        idx.check(f, report)
    return sorted(set(findings))


UC_CLASS_HEAD = re.compile(rb"\b(?:class|struct)\s+(?:alignas\s*\([^)]*\)\s*)?(\w+)\s*(?:final\s*)?(?::\s*([^{;()]+))?\{")
UC_NOT_MEMBER = re.compile(r"^(typedef|using|friend|static_assert|enum|template|operator)\b|\boperator\b")


def ucRegexMembers(src, out):
    """A second, plainer reading of engine headers for ucMakeUeMembers: tree-sitter gives up on a whole class when its
    body has #if branches it can't parse (UAnimInstance), so this scans each class body for `Type Name;` statements.
    src: a header already passed through ucPrep."""
    text = re.sub(rb"//[^\n]*|/\*.*?\*/", lambda m: ucBlank(m.group(0)), src, flags=re.S)
    text = re.sub(rb"(?m)^[ \t]*#[^\n]*(?:\\\r?\n[^\n]*)*", lambda m: ucBlank(m.group(0)), text)
    for m in UC_CLASS_HEAD.finditer(text):
        name = m.group(1).decode()
        bases = [b.split("<")[0].split("::")[-1] for b in
                 re.findall(r"(?:public|protected|private)?\s*([\w:]+(?:<[^>]*>)?)", (m.group(2) or b"").decode())
                 if b and b not in ("public", "protected", "private", "virtual")]
        members, depth, paren, stmt, i = [], 0, 0, [], m.end()
        while i < len(text) and depth >= 0:
            c = text[i:i + 1]
            if c == b"{":
                depth += 1
                stmt = [] if depth == 1 else stmt
            elif c == b"}":
                depth -= 1
                if depth == 0:
                    stmt = []
            elif depth == 0 and c == b"(":
                paren += 1
                stmt.append(c)
            elif depth == 0 and c == b")":
                paren -= 1
                stmt.append(c)
            elif depth == 0 and c == b";" and paren == 0:
                st = re.sub(r"\b(public|protected|private)\s*:(?!:)", " ", b"".join(stmt).decode("utf-8", "replace"))
                st = " ".join(st.split())
                stmt = []
                head = st.split("=")[0]
                if st and "(" not in head and not UC_NOT_MEMBER.search(head):
                    level, part, parts = 0, "", []
                    for ch in head:
                        level += (ch == "<") - (ch == ">")
                        if ch == "," and level == 0:
                            parts.append(part)
                            part = ""
                        else:
                            part += ch
                    parts.append(part)
                    for k, part in enumerate(parts):
                        part = part.split(":")[0] if re.search(r"[^:]:\s*\d+\s*$", part) else part
                        part = re.sub(r"\[[^\]]*\]", "", part).strip()
                        ids = re.findall(r"[A-Za-z_]\w*", part)
                        if ids and (k > 0 or len(ids) > 1) and ids[-1] not in members:
                            members.append(ids[-1])
            elif depth == 0:
                stmt.append(c)
            i += 1
        rec = {"file": None, "bases": bases, "members": members}
        out.setdefault(name, []).append(rec)


def ucMakeUeMembers(header_dir, add=False):
    """Rebuilds tools/uecheck_ue_members.json from a folder of engine headers (or one header file); add=True keeps the
    classes already in it and only adds or replaces those the given headers define."""
    parser = ucParser()
    classes = {}
    hp = Path(header_dir)
    for h in [hp] if hp.is_file() else sorted(hp.rglob("*.h")):
        src = ucPrep(h.read_bytes())
        ucClassMembers(parser.parse(src), classes)
        ucRegexMembers(src, classes)
    keep = json.loads(UE_MEMBERS.read_text(encoding="utf-8")) if add and UE_MEMBERS.exists() else {}
    for k, defs in classes.items():
        if not re.match(r"^[AUFI][A-Z]", k):
            continue
        rec = {"bases": [], "members": []}
        for d in defs:
            rec["bases"] += [b for b in d["bases"] if b not in rec["bases"]]
            rec["members"] += [m for m in d["members"] if m not in rec["members"]]
        if rec["bases"] or rec["members"]:
            rec["members"].sort()
            keep[k] = rec
    UE_MEMBERS.write_text(json.dumps(keep, indent=1, sort_keys=True) + "\n", encoding="utf-8")
    print(f"wrote {UE_MEMBERS} ({len(keep)} classes)")


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--base", help="report only files changed since this commit (e.g. origin/main)")
    ap.add_argument("--make-ue-members", metavar="DIR", help="rebuild tools/uecheck_ue_members.json from engine headers")
    ap.add_argument("--add-ue-members", metavar="PATH", nargs="+",
                    help="add the classes of these engine headers (files or folders) to tools/uecheck_ue_members.json")
    a = ap.parse_args(argv)
    if a.make_ue_members:
        ucMakeUeMembers(a.make_ue_members)
        return 0
    if a.add_ue_members:
        for path in a.add_ue_members:
            ucMakeUeMembers(path, add=True)
        return 0
    only = ucChangedFiles(a.base) if a.base else None
    found = ucRun(only=only)
    found += [f for f in check_lessons.Lessons(ROOT).run() if only is None or str((ROOT / f[0]).resolve()) in only]
    for path, line, code, msg in found:
        print(f"{path}({line}): error {code}: {msg}")
    print(f"uecheck: {len(found)} problem(s)" + (f" in files changed since {a.base}" if a.base else ""))
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
