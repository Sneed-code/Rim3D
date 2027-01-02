#!/usr/bin/env python3
"""Compiles the game's Unreal side in the cloud against the REAL sim headers (docs/setup/simcheck.md). Unreal itself isn't here, so its
classes are stand-ins (ue.h, imgui.h and what is made up below) and most of what clang then says is about them and is thrown away. What
is reported is a name that isn't there: one of the sim, one of our own, or one that neither our code nor engine_names.txt has (a new name of
Unreal's goes into that list once somebody has seen that it exists).
It also reports what compiles and then can't be linked: a call from game/Source to a sim function without COLONY_API whose body stands in a
.cpp (notExported below), also through an inline function of a sim header.

  python tools/simcheck/simcheck.py [--tree <checkout>] [--only A.cpp,B.cpp] [--all <file: every message, for a new stand-in>]

About 7 minutes on 4 cores for everything. Needs clang++. Exit 1 = at least one line that won't compile on the PC.
"""

import argparse
import concurrent.futures
import itertools
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
SIM = "game/Plugins/ColonySim"

# Whose child each stand-in is (all others: UObject).
CHILDREN = {
    "UObject": "AActor UActorComponent UStaticMesh UWorldSubsystem UPackage UEnum UWorld",
    "UActorComponent": "USceneComponent",
    "USceneComponent": "UPrimitiveComponent ULightComponent UDecalComponent UCameraComponent USpringArmComponent UAudioComponent",
    "UPrimitiveComponent": "UMeshComponent UBoxComponent UNiagaraComponent",
    "UMeshComponent": "USkinnedMeshComponent UStaticMeshComponent UProceduralMeshComponent UGroomComponent",
    "USkinnedMeshComponent": "USkeletalMeshComponent UPoseableMeshComponent",
    "UStaticMeshComponent": "UInstancedStaticMeshComponent",
    "UInstancedStaticMeshComponent": "UHierarchicalInstancedStaticMeshComponent",
    "ULocalLightComponent": "UPointLightComponent URectLightComponent",
    "ULightComponent": "ULocalLightComponent UDirectionalLightComponent",
    "UPointLightComponent": "USpotLightComponent",
    "UMaterialInterface": "UMaterial UMaterialInstance",
    "UMaterialInstance": "UMaterialInstanceDynamic UMaterialInstanceConstant",
    "UTexture": "UTexture2D UTextureRenderTarget2D UTextureCube UVolumeTexture",
    "USkinnedAsset": "USkeletalMesh",
    "UAnimSequenceBase": "UAnimSequence",
    "UAnimationAsset": "UAnimSequenceBase UBlendSpace",
    "AActor": "APawn AController APointLight ACameraActor ASkeletalMeshActor AStaticMeshActor",
    "APawn": "ACharacter",
    "AController": "APlayerController",
    "UWorldSubsystem": "UTickableWorldSubsystem",
    "UAnimInstance": "UAnimSingleNodeInstance",
}
BASES = {child: base for base, children in CHILDREN.items() for child in children.split()}

# What a stand-in can do, where a class of ours calls or overrides it.
MEMBERS = {
    "UWorld": (
        "template<class T>T*GetSubsystem()const{return nullptr;}template<class T,class...A>T*SpawnActor(A&&...){return nullptr;}"
        "struct APlayerController*GetFirstPlayerController()const;double GetTimeSeconds()const{return 0;}"
        "double GetRealTimeSeconds()const{return 0;}float GetDeltaSeconds()const{return 0;}bool IsGameWorld()const{return true;}"
    ),
    "AActor": (
        "FVector GetActorLocation()const{return {};}FRotator GetActorRotation()const{return {};}FQuat GetActorQuat()const{return {};}"
        "FTransform GetActorTransform()const{return {};}FVector GetActorForwardVector()const{return {};}"
        "FVector GetActorRightVector()const{return {};}FVector GetActorUpVector()const{return {};}virtual void Tick(float){}"
        "virtual void BeginPlay(){}bool Destroy(bool=false,bool=true){return true;}"
    ),
    "UTickableWorldSubsystem": (
        "virtual void Tick(float){}virtual TStatId GetStatId()const{return {};}virtual bool IsTickableInEditor()const{return false;}"
        "virtual bool IsTickable()const{return true;}"
    ),
    "UWorldSubsystem": (
        "virtual void Initialize(FSubsystemCollectionBase&){}virtual void Deinitialize(){}virtual void OnWorldBeginPlay(UWorld&){}"
        "virtual bool ShouldCreateSubsystem(UObject*)const{return true;}"
        "protected:virtual bool DoesSupportWorldType(const EWorldType::Type)const{return true;}public:"
    ),
}

KNOWN = set(re.sub(r"#[^\n]*", "", (HERE / "engine_names.txt").read_text(encoding="utf-8")).split())
NO_TYPE = {"return", "else", "case", "new", "delete", "goto", "throw", "typename", "class", "struct", "enum", "if", "while", "sizeof", "namespace"}

ENUMS = (
    "namespace EWorldType{enum Type{None,Game,Editor,PIE,EditorPreview,GamePreview,GameRPC,Inactive};}"
    "namespace ECollisionEnabled{enum Type{NoCollision,QueryOnly,PhysicsOnly,QueryAndPhysics};}"
    "namespace EComponentMobility{enum Type{Static,Stationary,Movable};}"
)


def quiet(text):
    """The code without comments and strings, line for line."""
    return re.sub(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"', lambda m: re.sub(r"[^\n]", " ", m.group(0)), text, flags=re.S)


def bodies(text):
    """GENERATED_BODY() replaced by the little of it the code uses."""
    out, pos = [], 0
    for m in re.finditer(r"\bGENERATED_(?:UCLASS_)?BODY\(\)", text):
        heads = list(re.finditer(r"\b(class|struct)\s+(?:\w+_API\s+)?(\w+)\s*(?:final\s*)?(?::\s*public\s+([\w:]+))?[^;{}]*\{", text[:m.start()]))
        out.append(text[pos:m.start()])
        pos = m.end()
        if heads:
            kind, name, base = heads[-1].groups()
            out.append("public: " + (f"typedef {base} Super; " if base else "") + f"typedef {name} ThisClass; static UClass* StaticClass(); " +
                       ("private:" if kind == "class" else ""))
    return "".join(out) + text[pos:]


def declared(code):
    """Names that stand in a file as something declared there: clang loses those behind a type it doesn't know."""
    return {name for kind, name in re.findall(r"([\w>\]*&]+)\s+(?:[*&]\s*(?:const\s+)?)*(\w+)\s*(?=[=;,:\[{()])", code) if kind not in NO_TYPE}


class Source:
    """The game's code copied out for clang, and the names it uses and makes."""

    def __init__(self, tree, out):
        self.src = Path(tree) / "game" / "Source"
        self.dst = Path(out) / "src"
        self.files, self.used, self.made, self.includes = [], set(), set(), set()
        self.macros, self.spaces, self.classes, self.local = set(), {"colony"}, {}, {}
        self.simTypes = {n for h in (Path(tree) / SIM).glob("Source/ColonySim/Public/**/*.h") for n in re.findall(
            r"\b(?:class|struct|enum(?:\s+class)?)\s+(?:\w+_API\s+)?([A-Z]\w*)", h.read_text(encoding="utf-8", errors="replace"))}
        for path in sorted(self.src.rglob("*")):
            if path.suffix not in (".h", ".cpp"):
                continue
            text = path.read_text(encoding="utf-8", errors="replace")
            code = quiet(text)
            self.used |= set(re.findall(r"\b([UAFITSE][A-Z]\w*)\b(?!\s*\()", code)) | set(re.findall(r"\b([UAF][A-Z]\w*)\b", code))
            for name, then in re.findall(r"\b(?:class|struct)\s+(?:\w+_API\s+)?(\w+)\s*(?:final\s*)?(:(?!:)|\{)", code):
                self.classes[name] = then
            self.made |= set(self.classes) | set(re.findall(r"\benum\s+(?:class\s+)?(\w+)", code)) | set(re.findall(r"\busing\s+(\w+)\s*=", code))
            self.includes |= set(re.findall(r'^\s*#\s*include\s+["<]([^">]+)[">]', text, re.M))
            if path.suffix == ".h":
                self.macros |= set(re.findall(r"^\s*#\s*define\s+(\w+)", code, re.M))
                self.spaces |= set(re.findall(r"^\s*namespace\s+(\w+)", code, re.M))
            self.local[path.relative_to(self.src).as_posix()] = declared(code)
            to = self.dst / path.relative_to(self.src)
            to.parent.mkdir(parents=True, exist_ok=True)
            to.write_text(bodies(text), encoding="utf-8")
            self.files.append(to)


def prelude(source):
    """Stand-ins for every engine class the code names and ue.h doesn't have."""
    stub = (HERE / "ue.h").read_text(encoding="utf-8")
    known = set(re.findall(r"\b(?:struct|class|enum(?: class)?)\s+(\w+)", stub)) | set(re.findall(r"#define (\w+)", stub)) | {"TEXT"}
    unknown = sorted(n for n in source.used - source.made - known if len(n) > 2)
    made, seen = [], set()

    def camel(name, first):
        return name[0] in first and name[1].isupper() and not name.isupper()

    def make(name):
        if name in seen or (name in known and name not in ("UWorld", "UPackage", "UEnum")):
            return
        seen.add(name)
        if camel(name, "UA"):
            base = BASES.get(name) or ("UMaterialExpression" if name.startswith("UMaterialExpression") and name != "UMaterialExpression" else
                                       "UFactory" if name.endswith(("Factory", "FactoryNew")) and name != "UFactory" else "UObject")
            if base != "UObject":
                make(base)
            made.append(f"struct {name} : {base} {{ static UClass* StaticClass(); {MEMBERS.get(name, '')}}};")
        elif camel(name, "F"):
            made.append(f"struct {name} {{{MEMBERS.get(name, '')}}};")
        elif camel(name, "I") and name[2:3].islower():
            made.append(f"struct {name} {{}};")

    for name in sorted(set(unknown) | set(BASES)):
        make(name)
    lines = ["#pragma once", f'#include "{(HERE / "ue.h").as_posix()}"']
    lines += [f"struct {re.match(r'struct (\w+)', m)[1]};" for m in made]
    lines.append(ENUMS)
    lines += [f"struct {n};" for n in unknown if camel(n, "UA")]
    if "FSubsystemCollectionBase" not in seen:
        lines.append("struct FSubsystemCollectionBase {};")
    return "\n".join(lines + made)


# Words of C++'s own types, as clang spells them.
PLAIN = set("const std string basic_string string_view char int float double bool unsigned long short signed vector pair array optional map "
            "unordered_map size_t uint8_t uint16_t uint32_t uint64_t int32_t int64_t colony".split())
MISFIT = re.compile(r"no viable conversion|no matching |cannot initialize |invalid operands|no viable overloaded|has incompatible initializer")


def misfit(message, source):
    """A type of the sim's put where another is wanted, with no stand-in on either side (a DefId given to a search by name, the last
    pack, 2026-12-31: clang said so and it was thrown away with the rest)."""
    if not MISFIT.search(message):
        return False
    words = {w for t in re.findall(r"'([^']*)'", message) for w in re.findall(r"[A-Za-z_]\w*", t)}
    return bool(words & source.simTypes) and words <= source.simTypes | PLAIN


def sure(path, message, source):
    """Whether a message is about a name that isn't there, and not about a stand-in. path is from game/Source."""
    message = message.split("; did you mean")[0]  # clang's guess may name the sim where only a stand-in is missing
    if "'colony::" in message or "namespace 'colony" in message:
        return True
    if misfit(message, source):
        return True
    m = re.search(r"(?:undeclared identifier|unknown type name|unknown class name|no type named|no template named) '(\w+)'", message)
    if m:
        ours = m[1] in source.macros or m[1] in source.spaces or m[1] in source.classes
        return ours or (m[1] not in KNOWN and m[1] not in source.local.get(path, ()))
    m = re.search(r"no member named '(\w+)' in (namespace )?'(\w+)", message)
    if not m:
        return False
    return m[3] in source.spaces if m[2] else m[3] in source.classes and m[1] not in KNOWN


ARITY = re.compile(r"candidate function.* not viable: (?:requires|allows) .*argument.* provided")


def miscounted(message, notes, root):
    """A call of one of our own functions with too many or too few arguments (TerrBuildChunkMeshes, the pack world, 2027-01-02: one branch took a
    parameter out, the other brought a new call with it, and git joined them without a word). notes: what clang says under the message. Only when
    every function it could mean stands in our own source and every one fails by the number alone, so that no stand-in has a part in it."""
    notes = [n for n in notes if "note:" in n]
    if not notes or not all(n.startswith(root) for n in notes):
        return False
    if message.startswith("no matching function for call to"):
        return all(ARITY.search(n) for n in notes)
    return bool(re.match(r"too (?:many|few) arguments to function call", message)) and "declared here" in notes[0]


NO_LINK = "has no COLONY_API and its body is in a .cpp of the sim: link error on the PC"


def readAst(text):
    """clang's JSON, one document after the other."""
    decoder, at = json.JSONDecoder(), text.find("{")
    while at >= 0:
        doc, at = decoder.raw_decode(text, at)
        yield doc
        at = text.find("{", at)


def notExported(docs):
    """The sim's functions and variables that only the sim's own DLL can link, as {(header, offset): name}. The game may not use them. And
    the functions with a body in a header, as (header, first offset, last offset, name)."""
    file, found, bodied, before, inline = "", {}, set(), {}, []

    def place(loc):
        """clang writes a file name only where it changes, so every place has to be read, in order."""
        nonlocal file
        if not isinstance(loc, dict):
            return None
        if "spellingLoc" in loc or "expansionLoc" in loc:
            at = None
            for part in ("spellingLoc", "expansionLoc"):
                at = place(loc.get(part))
            return at
        file = loc.get("file", file)
        return (file, loc["offset"]) if "offset" in loc else None

    def walk(node, exported, name, friend):
        place(node.get("loc"))
        span = node.get("range") or {}
        begin = place(span.get("begin"))
        end = place(span.get("end"))
        kind, inner = node.get("kind", ""), node.get("inner") or []
        if "previousDecl" in node:
            before[node["id"]] = node["previousDecl"]
        exported = exported or any(i.get("kind") == "AnnotateAttr" for i in inner)
        if kind in ("CXXRecordDecl", "ClassTemplateSpecializationDecl", "NamespaceDecl"):
            name = f"{name}{node.get('name', '')}::"
        inside = kind in FUNCTIONS
        if inside or kind == "VarDecl":
            shut = node.get("isImplicit") or node.get("pure") or node.get("explicitlyDeleted") or node.get("explicitlyDefaulted")
            if inside:
                own = any(i.get("kind") in ("CompoundStmt", "CXXTryStmt") for i in inner)
            else:
                own = node.get("storageClass") not in ("extern", "static") or node.get("inline") or node.get("constexpr") or "init" in node
            if own or shut:
                bodied.add(node["id"])
                if inside and own and begin and end:
                    inline.append((*begin, end[1], name + node.get("name", "")))
            elif begin and not exported and not friend:
                found[node["id"]] = (begin, name + node.get("name", ""))
        for child in inner:
            if child:
                walk(child, exported and not inside, "" if inside else name, kind == "FriendDecl")

    for doc in docs:
        walk(doc, False, "", False)
    for one in list(bodied):  # declared in the class, its body further down in the header
        while one in before:
            one = before[one]
            bodied.add(one)
    return {at: name for one, (at, name) in found.items() if one not in bodied}, inline


FUNCTIONS = ("FunctionDecl", "CXXMethodDecl", "CXXConstructorDecl", "CXXDestructorDecl", "CXXConversionDecl")


def markedHeaders(public, third, out):
    """A copy of the sim's headers in which clang warns of every use of what the game can't link. Returns the folder, and what is
    wrong with the headers if clang can't read them."""
    marked = Path(out) / "sim"
    shutil.copytree(public, marked)
    (Path(out) / "all.cpp").write_text("".join(f'#include "{f.relative_to(marked).as_posix()}"\n' for f in sorted(marked.rglob("*.h"))), encoding="utf-8")
    command = ["clang++", "-fsyntax-only", "-std=c++20", "-ferror-limit=0", "-fshow-overloads=all", "-Wno-everything", "-I", str(marked), "-I", str(third), "-I", str(third / "entt"),
               str(Path(out) / "all.cpp")]
    r = subprocess.run([*command, '-DCOLONYSIM_API=__attribute__((annotate("dll")))', "-Xclang", "-ast-dump=json", "-Xclang", "-ast-dump-filter=colony::"],
                       capture_output=True, encoding="utf-8", errors="replace")
    places, inline = notExported(readAst(r.stdout))
    errors = [x for x in r.stderr.splitlines() if "error:" in x]
    if errors:
        return marked, errors[0]
    if not places:
        return marked, ""
    places = {at: name for at, name in places.items() if Path(at[0]).is_relative_to(marked)}
    clean = {}

    def mark():
        by_file = {}
        for (file, offset), name in places.items():
            by_file.setdefault(file, {})[offset] = name
        for file, offsets in by_file.items():
            data = clean.setdefault(file, Path(file).read_bytes())
            parts, at = [], 0
            for offset in sorted(offsets):
                parts += [data[at:offset], f'[[deprecated("{offsets[offset]}")]] '.encode()]
                at = offset
            Path(file).write_bytes(b"".join(parts) + data[at:])

    # An inline function of a header that calls such a one takes the call into the game's code: it counts too, and what calls it.
    while True:
        mark()
        r = subprocess.run([*command, "-Wdeprecated-declarations", "-fno-caret-diagnostics"], capture_output=True, encoding="utf-8", errors="replace")
        new = 0
        for file, line, col, what in set(re.findall(r"^(\S+?):(\d+):(\d+): warning: '(.*?)' is deprecated", r.stderr, re.M)):
            if file not in clean and not Path(file).is_relative_to(marked):
                continue
            text = Path(file).read_bytes()
            at = sum(len(x) + 1 for x in text.split(b"\n")[:int(line) - 1]) + int(col) - 1
            at -= sum(len(x) for x in re.findall(rb'\[\[deprecated\("[^"]*"\)\]\] ', text[:at]))
            for owner in [f for f in inline if f[0] == file and f[1] <= at <= f[2]]:
                if owner[:2] not in places:
                    places[owner[:2]] = f"{owner[3]}, which calls {what}"
                    new += 1
        if not new:
            break
    return marked, ""


def check(tree, only=None, everything=None, say=print):
    """The lines that won't compile, as (file, line, message)."""
    tree = Path(tree).resolve()
    out = Path(tempfile.mkdtemp(prefix="simcheck"))
    try:
        source = Source(tree, out)
        head = out / "hdr"
        head.mkdir()
        (head / "prelude.h").write_text(prelude(source), encoding="utf-8")
        shutil.copy(HERE / "imgui.h", head / "imgui.h")
        plugins = [f for f in sorted((tree / "game/Plugins").glob("*/Source/*/Public")) if "ColonySim" not in f.parts]  # LiveGas
        for folder in plugins:
            for path in folder.rglob("*.h"):
                source.includes |= set(re.findall(r'^\s*#\s*include\s+["<]([^">]+)[">]', path.read_text(encoding="utf-8", errors="replace"), re.M))
        ours = {f.name for f in source.files} | {f.name for folder in plugins for f in folder.rglob("*.h")}
        for inc in source.includes:
            name = os.path.basename(inc)
            if inc.startswith(("ColonySim/", "entt", "nlohmann")) or (name in ours and "/" not in inc) or re.fullmatch(r"\w+", inc):
                continue
            to = head / inc
            if not to.exists() and not Path("/usr/include", inc).exists():
                to.parent.mkdir(parents=True, exist_ok=True)
                to.write_text("#pragma once\n", encoding="utf-8")
        third = tree / SIM / "ThirdParty"
        sim, broken = markedHeaders(tree / SIM / "Source/ColonySim/Public", third, out)
        folders = [source.dst / "Rim3D", source.dst / "Rim3DEditor", head, sim, third, third / "entt", *plugins]
        command = ["clang++", "-fsyntax-only", "-std=c++20", "-ferror-limit=0", "-fno-caret-diagnostics", "-Wno-everything", "-Wdeprecated-declarations", "-fms-extensions",
                   "-DCOLONY_API=", *[x for f in folders for x in ("-I", str(f))], "-include", str(head / "prelude.h")]
        todo = [f for f in source.files if f.suffix == ".cpp" and (not only or f.name in only)]

        def run(path):
            return subprocess.run([*command, str(path)], capture_output=True, encoding="utf-8", errors="replace").stderr

        # The stand-ins alone must compile. (An error in them that comes from one use of theirs is that use's.)
        (out / "empty.cpp").write_text('#include <imgui.h>\n', encoding="utf-8")
        found = {("a stand-in is broken", 0, line[-300:]) for line in run(out / "empty.cpp").splitlines() if "error:" in line}
        if broken:
            found.add(("the sim's headers don't compile by themselves, so link errors aren't seen", 0, broken[-300:]))
        links = set()
        counted = set()
        with concurrent.futures.ThreadPoolExecutor(os.cpu_count() or 4) as pool:
            for text in pool.map(run, todo):
                lines = text.splitlines()
                for at, line in enumerate(lines):
                    m = re.match(re.escape(str(source.dst)) + r"/(\S+?):(\d+):\d+: (?:fatal )?error: (.*)", line)
                    w = re.match(re.escape(str(source.dst)) + r"/(\S+?):(\d+):\d+: warning: '.*?' is deprecated: (.*?) \[-W", line)
                    if w:
                        links.add(("game/Source/" + w[1], int(w[2]), f"colony::{w[3]} {NO_LINK}"))
                    elif m:
                        found.add(("game/Source/" + m[1], int(m[2]), m[3]))
                        under = list(itertools.takewhile(lambda x: ": error: " not in x and ": warning: " not in x, lines[at + 1:]))
                        if miscounted(m[3], under, str(source.dst)):
                            counted.add(("game/Source/" + m[1], int(m[2]), m[3]))
                    elif "fatal error" in line:
                        found.add(("a header is missing", 0, line[-300:]))
        if everything:
            Path(everything).write_text("".join(f"{f}:{n}: {m}\n" for f, n, m in sorted(found)), encoding="utf-8")
        say(f"simcheck: {len(todo)} files compiled")
        return sorted(links) + sorted(f for f in found if f[1] == 0 or f in counted or sure(f[0].removeprefix("game/Source/"), f[2], source))
    finally:
        shutil.rmtree(out, ignore_errors=True)


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--tree", default=HERE.parents[1])
    p.add_argument("--only", help="file names, with commas")
    p.add_argument("--all", help="write every message here, also those about the stand-ins")
    args = p.parse_args(argv)
    faults = check(args.tree, set(args.only.split(",")) if args.only else None, args.all)
    for path, line, message in faults:
        print(f"{path}:{line}: {message}")
        if os.environ.get("GITHUB_ACTIONS"):
            print(f"::error file={path},line={line},title=Will not compile in Unreal::{message}")
    print(f"simcheck: {len(faults)} line(s) that won't compile on the PC")
    return 1 if faults else 0


if __name__ == "__main__":
    sys.exit(main())
