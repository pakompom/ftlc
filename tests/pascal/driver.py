import json
import os
import subprocess

from pascal.support import check, reject
from separate_support import macos


def test_transitive_unit_path(compiler, work):
    source = "program Main; uses Reader, Data in 'dir/Data.pas'; begin WriteLn(N, ' ', Data.X) end."
    files = {
        "Reader.pas": "unit Reader; interface uses Data; const N=Data.X+1; implementation end.",
        "Data.pas": "unit Data; interface const X=99; implementation end.",
        "dir/Data.pas": "unit Data; interface const X=41; implementation end.",
    }
    for flags in ([], ["--separate"]):
        check(compiler, work, source, "42 41\n", flags=flags, files=files)


def test_short_unit_name(compiler, work):
    source = """
program Example;
uses Reader, Short in 'dir/LongNames.pas', Alt in 'dir/LongNames.pas';
begin WriteLn(Reader.Read, ' ', Short.N, ' ', Alt.Value) end.
"""
    files = {
        "Reader.pas": """
unit Reader;
interface
uses Short;
function Read: Integer;
implementation
function Read: Integer;
begin Result := Short.Value + 1 end;
end.
""",
        "dir/LongNames.pas": """
unit LongNames;
interface
const N = 41;
function Value: Integer;
implementation
function Value: Integer;
begin Result := LongNames.N end;
end.
""",
    }
    check(compiler, work, source, "42 41 41\n", files=files)
    check(compiler, work, source, "42 41 41\n", files=files, flags=("--separate",))
    files["dir/LongNames.pas"] = files["dir/LongNames.pas"].replace("N = 41", "N = 6")
    check(compiler, work, source, "7 6 6\n", files=files, flags=("--separate",))
    reject(compiler, work, source.replace("Short.N", "LongNames.N"), "unknown identifier 'LongNames'", files=files)
    reject(compiler, work, source.replace("Alt in", "LongAlias in"), "expected unit 'longalias'", files=files)


def test_driver(compiler, work):
    check(compiler, work, """
program Hello;
uses Sample;
begin
  WriteLn(Value);
end.
""", "42\n", name="hello.DPR", files={
        "units/Sample.pas": """
unit Sample;
interface
{$I number.inc}
implementation
end.
""",
        "includes/number.inc": """
{$IFDEF UseValue}
  {$IFDEF Enabled}
    {$IFNDEF Old}
      const Value = 42;
    {$ENDIF}
  {$ENDIF}
{$ENDIF}
"""
    }, flags=("-Mdelphi", "-FcUTF8", "-Fuunits", "-Fi", "includes", "-dusevalue",
              "-DEnabled", "-dOLD", "-Uold"))


def test_run(compiler, work):
    # Changes to Pascal includes must invalidate cached runs.
    (work / "show.lpr").write_text("""
program Show;
{$IFDEF FPC_OBJFPC}
  {$I value.inc}
{$ENDIF}
begin WriteLn(N) end.
""")
    headers = work / "includes"
    headers.mkdir()
    for value in (11, 22):
        (headers / "value.inc").write_text(f"const N = {value};")
        cmd = [compiler, "run", "--cache", "-Mobjfpc", "-I", "includes", "show.lpr"]
        output = subprocess.check_output(cmd, cwd=work, text=True)
        assert output == f"{value}\n", output
    assert subprocess.check_output(cmd, cwd=work, text=True) == "22\n"
    stats = subprocess.check_output([compiler, "--cache=stats"], cwd=work, text=True)
    assert "1 of 3 lookups" in stats, stats


def test_emit_cpp(compiler, work):
    # Keep begin on the declaration line so the first #line directive for
    # the include must supply its own newline after the prologue.
    check(compiler, work, """
program Demo;
function Scale(X, Y: Integer): Integer; begin
  {$I first.inc}
end;
begin WriteLn(Scale(9, 2)) end.
""", "33\n", name="demo.pp", files={"first.inc": "Result := (X + Y) * (X div (Y + 1));\n"})
    cmd = [compiler, "--emit-cpp", "demo.pp"]
    text = subprocess.check_output(cmd, cwd=work)
    subprocess.run([*cmd, "-o", "demo.cpp"], cwd=work, check=True)
    assert text and (work / "demo.cpp").read_bytes() == text
    subprocess.run([compiler, "-O0", "demo.cpp", "-o", "demo"], cwd=work, check=True)
    assert subprocess.check_output([work / "demo"], cwd=work, text=True) == "33\n"


def test_driver_modes(compiler, work):
    (work / "foo.pas").write_text("int main() { return 0; }")
    subprocess.run([compiler, "-x", "c++", "-fsyntax-only", "foo.pas"], cwd=work, check=True)
    for flag in ("-c", "--fix"):
        result = subprocess.run([compiler, flag, "foo.pas"], cwd=work, capture_output=True, text=True)
        assert result.returncode == 2 and flag in result.stderr, result
    check(compiler, work, "program Other; begin WriteLn(7) end.", "7\n",
          name="program.txt", flags=("-x", "pascal"))


def test_source_diagnostics(compiler, work):
    (work / "main.pas").write_text("""program Test;
type TCounter = record Remaining: Integer end;
var CurrentIndex: Integer; Counter: TCounter;
{$I broken.inc}
begin CurrentIndex := 'six' end.
""")
    (work / "broken.inc").write_text("""procedure Bump;
begin Inc(CurrentIndxe) end;
procedure Reset;
begin Counter.Remaning := 0 end;
""")
    for mode in ("-fsyntax-only", "--separate"):
        cmd = [compiler, mode, "--diagnostics-format=json", "main.pas"]
        run = subprocess.run(cmd, cwd=work, text=True, capture_output=True)
        assert run.returncode == 1, run
        errors = [json.loads(line) for line in run.stderr.splitlines()]
        assert [(d["line"], d["col"]) for d in errors] == [(2, 11), (4, 15), (5, 23)], errors
        for d, name, line in zip(errors, ("CurrentIndex", "Remaining"), (3, 2)):
            assert d["file"].endswith("broken.inc") and name in d["help"], d
            note, = d["notes"]
            assert note["file"].endswith("main.pas") and note["line"] == line, note
        assert "incompatible types" in errors[-1]["message"], errors
    run = subprocess.run([compiler, "-fsyntax-only", "main.pas"], cwd=work, text=True, capture_output=True)
    assert "begin Inc(CurrentIndxe) end;" in run.stderr and "var CurrentIndex:" in run.stderr, run


def test_pascal_warnings(compiler, work):
    (work / "main.pas").write_text("""program Demo;
uses Store;
begin Run end.
""")
    (work / "Store.pas").write_text("""unit Store;
interface
procedure Run;
implementation
procedure Run;
var Count, Spare: Integer;
  procedure Print; begin WriteLn(Count) end;
begin
  Count := 42;
  Count := Count;
  Print
end;
end.
""")
    for flags in ([], ["--separate"]):
        cmd = [compiler, *flags, "-O3", "--diagnostics-format=json", "main.pas", "-o", "app"]
        run = subprocess.run(cmd, cwd=work, text=True, capture_output=True)
        assert run.returncode == 0, run
        warnings = [json.loads(line) for line in run.stderr.splitlines()]
        assert all(w["severity"] == "warning" and w["file"].lower().endswith("store.pas")
                   for w in warnings), warnings
        assert sorted((w["line"], w["col"], w["message"]) for w in warnings) == [
            (6, 12, "unused variable 'Spare'"), (10, 3, "'Count' is assigned to itself")], warnings
        assert subprocess.check_output([work / "app"], cwd=work, text=True) == "42\n"
        strict = subprocess.run([*cmd, "-Wno-unused-variable", "-Werror"], cwd=work,
                                text=True, capture_output=True)
        assert strict.returncode == 1 and json.loads(strict.stderr)["severity"] == "error", strict
        quiet = subprocess.run([*cmd, "-w"], cwd=work, text=True, capture_output=True)
        assert quiet.returncode == 0 and not quiet.stderr, quiet


def test_incremental_units(compiler, work):
    # Track failed lookups earlier in the search path so new files can shadow existing ones.
    (work / "lib").mkdir()
    (work / "inc").mkdir()
    (work / "main.dpr").write_text("""
program Pricing;
uses Rates;
begin Writeln(Price(7)) end.
""")
    unit = work / "lib" / "RaTes.pp"
    unit.write_text("""
unit Rates;
interface
function Price(N: Integer): Integer;
implementation
{$i tax.inc}
function Price(N: Integer): Integer;
begin Result := N + Tax end;
end.
""")
    tax = work / "inc" / "Tax.INC"
    tax.write_text("const Tax = 5;")
    cmd = [compiler, "--separate", "--time=json", "-O3", "-j4", "-Fulib", "-Fiinc", "main.dpr", "-o", "app"]

    def build(expected, compiled):
        run = subprocess.run(cmd, cwd=work, text=True, capture_output=True)
        assert run.returncode == 0, run
        stats = json.loads(run.stderr)
        assert stats["compiled"] == compiled and stats["inputs"] == 2, stats
        if not compiled:
            assert stats["pascal"] == 0, stats
        assert subprocess.check_output([work / "app"], cwd=work, text=True) == f"{expected}\n"
        return stats

    build(12, 2)
    (work / "unrelated.pas").write_text("unrelated")
    build(12, 0)
    tax.write_text("const Tax = 6;")
    stats = build(13, 1)
    assert stats["functions_reused"] and stats["functions_generated"], stats
    (work / "lib" / "TAX.inc").write_text("const Tax = 8;")
    build(15, 1)
    tax.write_text("ignored after shadowing")
    build(15, 0)
    unit.write_text(unit.read_text().replace("N + Tax", "N * Tax"))
    build(56, 1)
    shadow = work / "Rates.pas"
    shadow.write_text("unit Rates; interface invalid end.")
    failed = subprocess.run(cmd, cwd=work, text=True, capture_output=True)
    assert failed.returncode == 1 and "rates.pas:" in failed.stderr.lower(), failed
    shadow.write_text(unit.read_text().replace("{$i tax.inc}", "const Tax = 9;"))
    build(63, 1)
    build(63, 0)
    shadow.unlink()
    build(56, 1)


def test_separate_units(compiler, work):
    # Identify each unit's object by editing its source, independent of graph order.
    main = work / "main.pas"
    main.write_text("""
program Main;
uses State, User;
begin Run(7) end.
""")
    state = work / "State.pas"
    state.write_text("""
unit State;
interface
type TState = record Value: Integer end;
var Shared: TState;
procedure Add(I: Integer);
implementation
procedure Add(I: Integer);
begin Shared.Value := Shared.Value + I end;
initialization
  Shared.Value := 10
finalization
  WriteLn(Shared.Value)
end.
""")
    user = work / "User.pas"
    user.write_text("""
unit User;
interface
procedure Run(I: Integer);
implementation
uses State;
procedure Run(I: Integer);
begin Add(I); WriteLn(Shared.Value) end;
finalization
  Add(1)
end.
""")
    objects = {}

    def build(output, count, *flags):
        cmd = [compiler, "--separate", "--time=json", "-O3", *flags, main.name, "-o", "app"]
        run = subprocess.run(cmd, cwd=work, text=True, capture_output=True)
        assert not run.returncode, run
        stats = json.loads(run.stderr)
        assert (stats["compiled"], stats["inputs"]) == (count, 3), stats
        assert subprocess.check_output([work / "app"], cwd=work, text=True) == output
        changed = set()
        for path in (work / "app.ftlc").glob("*.o"):
            st = path.stat()
            stamp = (st.st_ino, st.st_mtime_ns)
            if objects.get(path) != stamp:
                changed.add(path)
            objects[path] = stamp
        assert len(objects) == 3 and len(changed) == count, (stats, changed)
        return changed

    all_objects = build("17\n18\n", 3, "-j4")
    build("17\n18\n", 0, "-j1")
    user.write_text(user.read_text().replace("Add(I)", "Add(I * 2)"))
    consumer = build("24\n25\n", 1)
    state.write_text(state.read_text().replace("+ I", "+ I + 1"))
    supplier = build("25\n27\n", 1)
    main.write_text(main.read_text().replace("Run(7)", "Run(9)"))
    owner = build("29\n31\n", 1)
    assert owner | supplier | consumer == all_objects
    # User and State start at equal size. Adding a private helper must preserve
    # User's public interface and object assignment.
    user.write_text(user.read_text().replace("uses State;", """uses State;
function Scale(V: Integer): Integer;
begin Result := V * 3 end;""").replace("I * 2", "Scale(I)"))
    assert build("38\n40\n", 1) == consumer
    # A nested declaration in State must not renumber User's private helper.
    state.write_text(state.read_text().replace("implementation\nprocedure Add(I: Integer);",
        """implementation
procedure Add(I: Integer);
  function Delta: Integer;
  begin Result := I + 2 end;""").replace("I + 1", "Delta"))
    assert build("39\n42\n", 1) == supplier
    next(iter(supplier)).unlink()
    assert build("39\n42\n", 1) == supplier
    # A layout edit must invalidate code that directly accesses the field.
    state.write_text(state.read_text().replace("record Value", "record Extra, Value"))
    build("39\n42\n", 3)
    build("39\n42\n", 0)
    build("39\n42\n", 3, "--cache=off")


def test_inline_order_rebuild(compiler, work):
    # Moving an inline function across its caller can change argument order.
    header = "{$mode delphi}{$delphiorder on}{$inline on}\n"
    smaller = """function Smaller(X, Y: Integer): Integer; inline;
begin if X < Y then Result := X else Result := Y end;
"""
    count = """var Steps, Count: Integer;
function Next(N: Integer): Integer; begin Steps := 10 * Steps + N; Inc(Count); Result := Count end;
function Show(X, Y: Integer): Integer; cdecl; begin Result := Steps * 100 + 10 * X + Y end;
"""
    outer = "begin Result := Show(Next(1), Smaller(Next(2), Next(3))) end;\n"

    def build(level="-O1", **units):
        for name, text in units.items():
            (work / f"{name}.pas").write_text(text)
        outputs = []
        for app, flags in (("app", ()), ("clean", ("--cache=off",))):
            subprocess.run([compiler, "--separate", level, "main.pas", "-o", app, *flags], cwd=work, check=True)
            outputs.append(subprocess.check_output([work / app], text=True))
        assert outputs[0] == outputs[1], outputs
        return outputs[0]

    unit = "unit U;\n" + header + """interface
function Smaller(X, Y: Integer): Integer; inline;
function Outer: Integer; inline;
implementation
""" + count
    outer_inline = "function Outer: Integer; inline;\n" + outer
    main = "program Main;\n" + header + "uses U;\nbegin WriteLn(Outer) end.\n"
    first = build(main=main, U=unit + smaller + outer_inline + "end.\n")
    assert build(U=unit + outer_inline + smaller + "end.\n") != first

    # Taking Alias's address keeps it out of line. Its callers still depend
    # on Smaller when deciding which argument to evaluate first.
    unit = "unit U;\n" + header + """interface
function Alias(X, Y: Integer): Integer; inline;
function Inspect(X: Integer): Integer;
type TFunc = function(X, Y: Integer): Integer;
const P: TFunc = @Alias;
implementation
""" + smaller + """function Alias(X, Y: Integer): Integer;
begin Result := Smaller(X, Y) end;
function Inspect(X: Integer): Integer;
begin Result := Alias(X, X + 1) end;
end.
"""
    main = "program Main;\n" + header + "uses U;\n" + count + \
        "begin WriteLn(Inspect(1)); WriteLn(Show(Next(1), Alias(Next(2), Next(3)))) end.\n"
    build("-O3", main=main, U=unit)
    # Checking whether Inspect can be inlined must not hide that dependency.
    unit = unit.replace("X + 1", "X + 2")
    first = build("-O3", main=main.replace("Inspect(1)", "Inspect(9)"), U=unit)
    assert build("-O3", U=unit.replace("if X < Y then Result := X else Result := Y", "Result := X")) != first

    # Two units that use each other follow the order in the program.
    a = "unit A;\n" + header + """interface
function Smaller(X, Y: Integer): Integer; inline;
procedure Touch;
implementation
uses B;
""" + smaller + "procedure Touch; begin Outer end;\nend.\n"
    b = "unit B;\n" + header + "interface\nfunction Outer: Integer;\nimplementation\nuses A;\n" + count + \
        "function Outer: Integer;\n" + outer + "end.\n"
    main = "program Main;\nuses %s;\nbegin WriteLn(Outer) end.\n"
    first = build(main=main % "A, B", A=a, B=b)
    assert build(main=main % "B, A") != first


def test_inline_operator_rebuild(compiler, work):
    header = """unit U;
{$mode objfpc}{$delphiorder on}
interface
type TNum = record N: Integer end;
operator Add(A, B: TNum): Integer;
function Outer: Integer; inline;
implementation
var Steps: Integer;
function Next(N: Integer): TNum;
begin Steps := 10 * Steps + N; Result.N := N end;
function Show(A: TNum; B: Integer): Integer; cdecl;
begin Result := Steps end;
"""
    add = """operator Add(A, B: TNum): Integer; inline;
begin if A.N < B.N then Result := A.N else Result := B.N end;
"""
    outer = "function Outer: Integer;\nbegin Result := Show(Next(1), Next(2) + Next(3)) end;\n"
    first, last = header + add + outer + "end.\n", header + outer + add + "end.\n"
    main, unit = work / "main.pas", work / "U.pas"
    build = _track_objects(compiler, work, 2)

    # Main calls Add through +. It must rebuild when Add becomes inline.
    main.write_text("program Main; uses U; var A: TNum; begin A.N := 7; WriteLn(A + A) end.\n")
    unit.write_text(header + add.replace("inline;", "") + outer + "end.\n")
    build(2, "7\n")
    unit.write_text(first)
    build(2, "7\n")

    # Only Delphi order depends on which body comes first.
    main.write_text("program Main; uses U; begin WriteLn(Outer) end.\n")
    build(1, "123\n")
    unit.write_text(last)
    build(2, "321\n")
    unit.write_text(last.replace("delphiorder on", "delphiorder off"))
    build(2, "123\n")
    unit.write_text(first.replace("delphiorder on", "delphiorder off"))
    build(1, "123\n")


def test_separate_object(compiler, work):
    source = work / "test.pas"
    source.write_text("program Test; uses SysUtils; begin WriteLn(IntToStr(17)) end.")
    cmd = [compiler, "--separate", "-O3", "-j4"]
    subprocess.run([*cmd, "-c", source.name, "-o", "test.o"], cwd=work, check=True)
    source.unlink()
    subprocess.run([*cmd, "test.o", "-o", "app"], cwd=work, check=True)
    assert subprocess.check_output([work / "app"], cwd=work, text=True) == "17\n"


def test_inline_dependencies(compiler, work):
    (work / "main.pas").write_text("""
program Main;
uses Compute, Other;
begin WriteLn(Calculate(7), ' ', Lookup) end.
""")
    (work / "Compute.pas").write_text("""
unit Compute;
interface
function Calculate(N: Integer): Integer;
implementation
uses Arithmetic;
function Calculate(N: Integer): Integer;
begin Result := Twice(N) end;
end.
""")
    (work / "Other.pas").write_text("""
unit Other;
interface
function Lookup: Integer;
implementation
uses Arithmetic;
function Lookup: Integer;
begin Result := Offset end;
end.
""")
    unit = work / "Arithmetic.pas"
    unit.write_text("""
unit Arithmetic;
interface
function Twice(N: Integer): Integer; inline;
function Offset: Integer; noinline;
implementation
function Offset: Integer;
begin Result := 3 end;
function Adjust(N: Integer): Integer; inline;
begin Result := N + Offset end;
function Twice(N: Integer): Integer;
begin Result := 2 * Adjust(N) end;
end.
""")

    def build(compiled, output):
        cmd = [compiler, "--separate", "-O3", "--time=json", "-j4", "main.pas", "-o", "app"]
        run = subprocess.run(cmd, cwd=work, text=True, capture_output=True)
        assert run.returncode == 0, run
        stats = json.loads(run.stderr)
        assert (stats["compiled"], stats["inputs"]) == (compiled, 4), stats
        assert subprocess.check_output([work / "app"], cwd=work, text=True) == output

    build(4, "20 3\n")
    # Twice inlines the private Adjust routine. Other uses only Offset,
    # so Other and main should reuse their objects.
    unit.write_text(unit.read_text().replace("N + Offset", "N - Offset"))
    build(2, "8 3\n")
    unit.write_text(unit.read_text().replace("Result := 3", "Result := 4"))
    build(1, "6 4\n")
    build(0, "6 4\n")
    # Inlining a call to a private out-of-line function adds a dependency on its signature only.
    unit.write_text(unit.read_text().replace("function Adjust", """function Bias: Integer; noinline;
begin Result := 2 end;
function Adjust""").replace("N - Offset", "N - Bias"))
    build(2, "10 4\n")
    unit.write_text(unit.read_text().replace("Result := 2 end", "Result := 1 end"))
    build(1, "12 4\n")


def test_inline_interface_dispatch(compiler, work):
    # Only the interface table in the main object references the method.
    (work / "main.pas").write_text("""
program Main;
uses Readers;
var R: IRead;
begin R := OpenReader; WriteLn(R.Value) end.
""")
    unit = work / "Readers.pas"
    unit.write_text("""
unit Readers;
interface
type IRead = interface
  ['{11223344-2222-3333-4444-555555555555}']
  function Value: Integer;
end;
function OpenReader: IRead;
implementation
type TReader = class(TInterfacedObject, IRead)
  function Value: Integer; inline;
end;
function ReadData: Integer; noinline;
begin Result := 8 end;
function TReader.Value: Integer;
begin Result := ReadData + 5 end;
function OpenReader: IRead;
begin Result := TReader.Create end;
end.
""")

    def build(compiled, output):
        run = subprocess.run([compiler, "--separate", "-O3", "--time=json", "main.pas", "-o", "app"],
                             cwd=work, text=True, capture_output=True)
        assert run.returncode == 0, run
        stats = json.loads(run.stderr)
        assert (stats["compiled"], stats["inputs"]) == (compiled, 2), stats
        assert subprocess.check_output([work / "app"], cwd=work, text=True) == output

    build(2, "13\n")
    unit.write_text(unit.read_text().replace("ReadData + 5", "ReadData + 7"))
    build(2, "15\n")
    unit.write_text(unit.read_text().replace("Result := 8", "Result := 10"))
    build(1, "17\n")


def test_mixed_overflow(compiler, work):
    source = """
program Wrap;
{$Q-}
function PlusOne(X: LongInt): LongInt; cdecl; external name 'plus_one';
var N: LongInt;
begin
  N := High(LongInt) - ParamCount;
  Inc(N);
  if ParamCount > 0 then N := PlusOne(N);
  WriteLn(N)
end.
"""
    files = {"add.c": "int plus_one(int n) { return n+1; }\n"}
    for mode in ((), ("--separate",)):
        check(compiler, work, source, "-2147483648\n", flags=(*mode, "-ftrapv", "add.c"), files=files)
        run = subprocess.run([work / "app", "overflow"], cwd=work, text=True, capture_output=True)
        assert run.returncode == 1 and "add.c:" in run.stderr and "signed integer overflow" in run.stderr, run


def test_mixed_sources(compiler, work):
    inc = work / "inc"
    inc.mkdir()
    unit = inc / "local.pas"
    unit.write_text("""
unit Local;
interface
function Value: LongInt;
implementation
function Value: LongInt;
begin Value := 20 end;
end.
""")
    (work / "app.lpr").write_text("""
program Mixed;
uses Local;
{$if not defined(amount) or not defined(PasOnly)} {$error missing symbol} {$endif}
type TMap = function(N: LongInt): LongInt; cdecl;
function CallMap(N: LongInt; F: TMap): LongInt; cdecl; external name 'call_map';
function Twice(N: LongInt): LongInt; cdecl;
begin Result := N * 2 end;
begin WriteLn(CallMap(Value, @Twice)) end.
""")
    forced = inc / "config.h"
    forced.write_text("#define BASE 1\n#define main renamed\n")
    (inc / "common.h").write_text("""
#ifdef PasOnly
#error Pascal symbol leaked to native code
#endif
#ifdef __cplusplus
extern "C"
#endif
int offset(void);
""")
    (work / "call.c").write_text("""
#ifdef __cplusplus
#error expected C
#endif
#include "common.h"
int call_map(int n, int (*map)(int)) { return map(n) + offset(); }
""")
    cpp = work / "offset.cpp"
    cpp.write_text("""
#include "common.h"
template<int N> constexpr int add() { return N + BASE; }
extern "C" int offset(void) { return add<Amount>(); }
""")
    flags = [compiler, "-O3", "-j2", "-I", "inc", "-DAmount=1", "-dPasOnly", "-include", "config.h", "-o", "app"]

    def build(files, expected, compiled=None):
        cmd = [*flags, *files]
        if compiled is not None:
            cmd.extend(["--separate", "--time=json"])
        run = subprocess.run(cmd, cwd=work, text=True, capture_output=True)
        assert run.returncode == 0, (cmd, run.stderr)
        assert subprocess.check_output([work / "app"], cwd=work, text=True) == f"{expected}\n"
        if compiled is not None:
            times = json.loads(run.stderr)
            assert times["compiled"] == compiled, times
            return times

    files = ["call.c", "app.lpr", "offset.cpp"]
    build(files, 42)
    (work / "source.txt").write_text((work / "app.lpr").read_text())
    build(["-x", "pascal", "source.txt", "-x", "none", "offset.cpp", "call.c"], 42)
    build(files, 42, 4)
    build(files, 42, 0)
    cpp.write_text(cpp.read_text().replace("N + BASE", "N + 4 * BASE"))
    assert build(files, 45, 1)["pascal"] == 0
    forced.write_text(forced.read_text().replace("BASE 1", "BASE 2"))
    assert build(files, 49, 2)["pascal"] == 0
    unit.write_text(unit.read_text().replace("20", "21"))
    build(files, 51, 1)
    build(["call.c", "offset.cpp", "app.lpr"], 51, 0)


def test_c_callback(compiler, work):
    # Test a C callback into Pascal that updates the caller's record.
    (work / "probe.c").write_text("""
struct Pair { int first, second; };
typedef int (*Fill)(int, struct Pair *);
int invoke(Fill fill, struct Pair *out) {
    int result = fill(20, out);
    return result + out->first + out->second;
}
""")
    if macos:
        build = ["cc", "-dynamiclib", "-Wl,-install_name,@rpath/libprobe.dylib", "-o", "libprobe.dylib"]
    else:
        build = ["cc", "-shared", "-fPIC", "-o", "libprobe.so"]
    subprocess.run([*build, "probe.c"], cwd=work, check=True)
    check(compiler, work, """
program Callback;
type
  TPair = record First, Second: Integer end;
  TFill = function(N: Integer; out P: TPair): Integer; cdecl;
function InvokeFromC(Fill: TFill; out P: TPair): Integer; cdecl; external 'probe' name 'invoke';
function FillPair(N: Integer; out P: TPair): Integer; cdecl;
begin
  P.First := N;
  P.Second := N + 1;
  Result := 1
end;
var Pair: TPair;
begin
  WriteLn(InvokeFromC(@FillPair, Pair));
  WriteLn(Pair.Second)
end.
""", "42\n21\n", flags=("-L.", "-lprobe", "-Wl,-rpath," + ("@loader_path" if macos else "$ORIGIN")))


def _track_objects(compiler, work, total):
    stamps = {}

    def build(compiled, output):
        run = subprocess.run([compiler, "--separate", "-O3", "--time=json", "-j2", "main.pas", "-o", "app"],
                             cwd=work, text=True, capture_output=True)
        assert run.returncode == 0, run
        stats = json.loads(run.stderr)
        assert (stats["compiled"], stats["inputs"]) == (compiled, total), stats
        assert subprocess.check_output([work / "app"], cwd=work, text=True) == output
        changed = set()
        for path in (work / "app.ftlc").glob("*.o"):
            st = path.stat()
            stamp = (st.st_ino, st.st_mtime_ns)
            if stamps.get(path) != stamp:
                changed.add(path)
            stamps[path] = stamp
        assert len(changed) == compiled, (stats, changed)
        return changed

    return build


def test_private_type_dependencies(compiler, work):
    (work / "main.pas").write_text("program Main; uses Storage, Other; begin WriteLn(ReadValue, ' ', OtherValue) end.")
    storage = work / "Storage.pas"
    storage.write_text("""unit Storage;
interface
type TPublic = record Value: Integer end;
function ReadValue: Integer;
implementation
type TPrivate = record Value: Integer end;
var State: TPrivate;
procedure Inspect(constref Item: TPrivate); cdecl; external name 'inspect_item';
function ReadValue: Integer;
begin Result := State.Value + 17 end;
end.
""")
    other = work / "Other.pas"
    other.write_text("""unit Other;
interface
function OtherValue: Integer;
implementation
type TOther = record Value: Integer end;
var State: TOther;
function OtherValue: Integer;
begin State.Value := 9; Result := State.Value end;
end.
""")
    build = _track_objects(compiler, work, 3)
    all_objects = build(3, "17 9\n")
    other.write_text(other.read_text().replace("State.Value := 9", "State.Value := 10"))
    unrelated = build(1, "17 10\n")
    # Private layout changes affect only the defining unit and the object owning global storage.
    storage.write_text(storage.read_text().replace("TPrivate = record Value", "TPrivate = record Extra, Value"))
    assert build(2, "17 10\n") == all_objects - unrelated
    storage.write_text(storage.read_text().replace("type TPrivate", "type TAdded = record X: Int64 end; TPrivate"))
    assert build(2, "17 10\n") == all_objects - unrelated
    build(0, "17 10\n")
    # Only startup needs the new entry point's declaration.
    storage.write_text(storage.read_text().replace("end.", "initialization State.Value := 1; end."))
    assert build(2, "18 10\n") == all_objects - unrelated
    # Public changes invalidate only units with access to the interface.
    storage.write_text(storage.read_text().replace("TPublic = record Value", "TPublic = record Extra, Value"))
    assert build(2, "18 10\n") == all_objects - unrelated
    storage.write_text(storage.read_text().replace("function ReadValue: Integer;\nimpl",
        "const Added = 1;\nfunction First: Integer;\nfunction ReadValue: Integer;\nimpl").replace(
        "initialization", "function First: Integer; begin Result := Added end;\ninitialization"))
    assert build(2, "18 10\n") == all_objects - unrelated


def test_exported_routine_dependencies(compiler, work):
    (work / "main.pas").write_text("""program Main;
uses First, Second;
begin WriteLn(FirstValue, ' ', SecondValue) end.
""")
    shared = work / "Shared.pas"
    shared.write_text("""unit Shared;
interface
function Pick(N: Int64): Integer; overload;
function Other: Integer; overload;
implementation
function Pick(N: Int64): Integer; begin Result := 1 end;
function Other: Integer; begin Result := 2 end;
end.
""")
    # The two units import different routines from Shared.
    for name, value in ("First", "pick(5)"), ("Second", "Other"):
        (work / f"{name}.pas").write_text(f"""unit {name};
interface
function {name}Value: Integer;
implementation
uses Shared;
function {name}Value: Integer; begin Result := {value} end;
end.
""")

    def add(header, body):
        text = shared.read_text().replace("\nimplementation", f"\n{header}\nimplementation")
        shared.write_text(text.replace("\nend.", f"\n{header} {body}\nend."))

    build = _track_objects(compiler, work, 4)
    everything = build(4, "1 2\n")
    shared.write_text(shared.read_text().replace("function Other", "{ Reads\n nothing. }\nfunction Other"))
    build(0, "1 2\n")
    add("function Unused: Integer;", "begin Result := 3 end;")
    own = build(1, "1 2\n")
    # Adding a better overload changes resolution in existing callers.
    add("function Pick(N: Integer): Integer; overload;", "begin Result := 4 end;")
    caller = build(2, "4 2\n") - own
    add("function other(N: Integer): Integer; overload;", "begin Result := 5 end;")
    assert build(2, "4 2\n") - own != caller
    assert own < everything and caller < everything


def test_inline_private_type_dependencies(compiler, work):
    (work / "main.pas").write_text("program Main; uses Consumer, Other; begin WriteLn(ReadValue, ' ', OtherValue) end.")
    (work / "Consumer.pas").write_text("""unit Consumer; interface function ReadValue: Integer;
implementation uses Storage; function ReadValue: Integer; begin Result := Value end; end.
""")
    other = work / "Other.pas"
    other.write_text("""unit Other; interface function OtherValue: Integer;
implementation function OtherValue: Integer; begin Result := 9 end; end.
""")
    storage = work / "Storage.pas"
    storage.write_text("""unit Storage;
interface
function Value: Integer; inline;
implementation
type PPrivate = ^TPrivate;
     TPrivate = record Next: PPrivate; Value: Integer end;
var State: TPrivate;
function Value: Integer;
begin State.Value := 12; State.Next := @State; Result := State.Next^.Value + SizeOf(State) end;
end.
""")
    build = _track_objects(compiler, work, 4)
    all_objects = build(4, "28 9\n")
    other.write_text(other.read_text().replace("Result := 9", "Result := 10"))
    unrelated = build(1, "28 10\n")
    storage.write_text(storage.read_text().replace("Next: PPrivate; Value", "Next: PPrivate; Extra: Int64; Value"))
    # Metadata/storage, the defining unit, and the importing inline caller.
    assert build(3, "36 10\n") == all_objects - unrelated
    build(0, "36 10\n")


def test_private_class_hierarchy_dependencies(compiler, work):
    # A private subclass changes the ID range used by an external ancestor
    # test even with cyclic implementation imports.
    (work / "main.pas").write_text("program Main; uses Reader; begin WriteLn(ReadValue) end.")
    (work / "Reader.pas").write_text("""unit Reader;
interface
type TBase = class Value: Integer end;
function ReadValue: Integer;
implementation
uses Factory;
function ReadValue: Integer;
var Item: TObject;
begin Item := NewItem; Result := Ord(Item is TBase) * TBase(Item).Value; Item.Free end;
end.
""")
    factory = work / "Factory.pas"
    factory.write_text("""unit Factory;
interface
function NewItem: TObject;
implementation
uses Reader;
type TChild = class(TBase) end;
function NewItem: TObject;
var Item: TChild;
begin Item := TChild.Create; Item.Value := 42; Result := Item end;
end.
""")

    build = _track_objects(compiler, work, 3)
    build(3, "42\n")
    factory.write_text(factory.read_text().replace("TChild = class(TBase) end;",
        "TChild = class(TBase) end; TAdded = class(TBase) end;")
        .replace("Item: TChild", "Item: TAdded").replace("Item := TChild.Create", "Item := TAdded.Create"))
    build(3, "42\n")
    build(0, "42\n")


def test_deprecated_type_names(compiler, work):
    # Deprecation applies to the imported alias independently of the underlying record.
    files = {"items.pas": """
unit Items;
{$mode objfpc}
interface
type TItem = record Value: Integer end;
     TOld = TItem deprecated 'Use TItem';
implementation
end.
"""}
    source = """program AliasUse;
uses Items;
var A: Items.TOld; B: TItem;
begin A.Value := 42; B := A; WriteLn(B.Value, ' ', SizeOf(TOld)) end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "42 4\n", flags=(*flags, "-Werror", "-Wno-deprecated-declarations"),
              files=files, levels=("-O3",))
        result = subprocess.run([compiler, *flags, "-Werror", "--diagnostics-format=json", "main.pas"],
                                cwd=work, text=True, capture_output=True)
        assert result.returncode == 1, result
        errors = [json.loads(line) for line in result.stderr.splitlines()]
        assert [(d["line"], d["severity"], d["message"]) for d in errors] == [
            (3, "error", "'TOld' is deprecated (Use TItem)"),
            (4, "error", "'TOld' is deprecated (Use TItem)")], errors


def test_property_hints(compiler, work):
    source = """program PropertyHints;
{$mode objfpc}
type TBox = class
  Value: Integer;
  function Get(Index: Integer): Integer;
  property Current: Integer read Value write Value; platform;
  property Old: Integer read Value; deprecated 'Use Current';
  property Items[Index: Integer]: Integer read Get; default; deprecated;
end;
function TBox.Get(Index: Integer): Integer;
begin Result := Value + Index end;
var B: TBox;
begin
  B := TBox.Create;
  B.Current := 40;
  WriteLn(B.Old, ' ', B[2]);
  B.Free
end.
"""
    check(compiler, work, source, "40 42\n", flags=("-Wno-deprecated-declarations",))
    result = subprocess.run([compiler, "-Werror", "--diagnostics-format=json", "main.pas"],
                            cwd=work, text=True, capture_output=True)
    assert result.returncode == 1, result
    assert [json.loads(line)["message"] for line in result.stderr.splitlines()] == [
        "'Old' is deprecated (Use Current)", "'Items' is deprecated"]


def test_pascal_message_directives(compiler, work):
    source = """program Messages;
{$info This is informational}
{$ifdef Check}
{$warning Review this setting}
{$endif}
begin WriteLn(42) end.
"""
    check(compiler, work, source, "42\n", flags=("-Werror",))
    result = subprocess.run([compiler, "-dCheck", "-Werror", "main.pas"], cwd=work,
                            text=True, capture_output=True)
    assert result.returncode == 1 and "Review this setting" in result.stderr, result
    assert "This is informational" not in result.stderr, result


def test_accessor_import_dependencies(compiler, work):
    (work / "main.pas").write_text("""
program Main;
uses Accessors, Consumer, Other;
begin
  State := 5;
  WriteLn(ReadValue, ' ', Consume(3), ' ', Wrapped, ' ', Frozen, ' ',
          WithArgument(2), ' ', ConstantValue, ' ', OtherValue)
end.
""")
    unit = work / "Accessors.pas"
    unit.write_text("""
unit Accessors;
interface
var State: Integer;
function ReadValue: Integer;
function Wrapped: Integer;
function Frozen: Integer; noinline;
function WithArgument(N: Integer): Integer;
function ConstantValue: Integer;
implementation
function Hidden: Integer; inline;
begin Result := State + 2 end;
function ReadValue: Integer;
begin Result := State end;
function Wrapped: Integer;
begin Result := Hidden end;
function Frozen: Integer;
begin Result := State + 3 end;
function WithArgument(N: Integer): Integer;
begin Result := State + N end;
function ConstantValue: Integer;
begin Result := 7 end;
end.
""")
    (work / "Consumer.pas").write_text("""
unit Consumer;
interface
function Consume(N: Integer): Integer;
implementation
uses Accessors;
function Consume(N: Integer): Integer;
begin Result := ReadValue + N end;
end.
""")
    (work / "Other.pas").write_text("""
unit Other;
interface
function OtherValue: Integer;
implementation
function OtherValue: Integer;
begin Result := 9 end;
end.
""")

    def build(compiled, output, level="-O3"):
        name = "debug" if level == "-O0" else "app"
        run = subprocess.run([compiler, "--separate", level, "--time=json", "-j4",
                              "main.pas", "-o", name], cwd=work, text=True, capture_output=True)
        assert run.returncode == 0, run
        stats = json.loads(run.stderr)
        assert (stats["compiled"], stats["inputs"]) == (compiled, 4), stats
        assert subprocess.check_output([work / name], cwd=work, text=True) == output + "\n"

    def edit(before, after):
        source = unit.read_text()
        assert before in source
        unit.write_text(source.replace(before, after))

    build(4, "5 8 7 8 7 7 9")
    build(0, "5 8 7 8 7 7 9")
    # Both direct callers import the accessor. Other should reuse its object.
    edit("Result := State end", "Result := State + 1 end")
    build(3, "6 9 7 8 7 7 9")
    # Automatic imports exclude transitive private inline calls.
    edit("State + 2", "State + 4")
    build(1, "6 9 9 8 7 7 9")
    edit("State + 3", "State + 6")
    build(1, "6 9 9 11 7 7 9")
    edit("State + N", "State - N")
    build(1, "6 9 9 11 3 7 9")
    edit("Result := 7 end", "Result := 10 end")
    build(1, "6 9 9 11 3 10 9")
    build(0, "6 9 9 11 3 10 9")
    # Debug builds disable automatic accessor imports.
    build(4, "6 9 9 11 3 10 9", "-O0")
    edit("State + 1 end", "State + 2 end")
    build(1, "7 10 9 11 3 10 9", "-O0")
    build(3, "7 10 9 11 3 10 9")
    # Changes in accessor eligibility must not invalidate Other.
    edit("State + 2 end", "Hidden end")
    build(3, "9 12 9 11 3 10 9")
    edit("ReadValue: Integer;\nbegin Result := Hidden", "ReadValue: Integer;\nbegin Result := State")
    build(3, "5 8 9 11 3 10 9")


def test_accessor_rebinding(compiler, work):
    # Rechecking a changed accessor must not allocate its temporaries twice.
    (work / "main.pas").write_text("program Main; uses Values; begin WriteLn(ReadValue) end.")
    unit = work / "Values.pas"
    unit.write_text("""unit Values;
{$mode objfpc}
interface
function ReadValue: Integer;
implementation
type TNumbers = array of Integer;
function ValuesOf: TNumbers;
begin SetLength(Result,1); Result[0] := 40 end;
function ReadValue: Integer;
begin Result := ValuesOf[0]+1 end;
end.
""")
    build = _track_objects(compiler, work, 2)
    build(2, "41\n")
    unit.write_text(unit.read_text().replace("+1", "+2"))
    build(1, "42\n")


def test_accessor_import_order(compiler, work):
    check(compiler, work, """
program Main;
uses Values;
function Pair(A, B: Integer): Integer;
begin Result := A * 10 + B end;
begin
  State := 1;
  WriteLn(Pair(ReadValue, Advance));
  WriteLn(ViaCall, ' ', State)
end.
""", "12\n3 3\n", flags=("--separate",), files={"Values.pas": """
unit Values;
interface
var State: Integer;
function ReadValue: Integer;
function Advance: Integer;
function ViaCall: Integer;
implementation
function ReadValue: Integer;
begin Exit(State) end;
function Advance: Integer;
begin Inc(State); Result := State end;
function ViaCall: Integer;
begin Result := Advance end;
end.
"""})


def test_indexed_accessor_imports(compiler, work):
    (work / "main.pas").write_text("""
program Main;
uses Storage, Other;
var Box: TValues;
begin
  Box := TValues.Create;
  Box.Data[0] := 4; Box.Data[1] := 9;
  WriteLn(Box.ReadAt(0), ' ', ReadField(Box, 1), ' ', Box.VirtualRead, ' ', OtherValue);
  Box.Free
end.
""")
    unit = work / "Storage.pas"
    unit.write_text("""
unit Storage;
interface
type TValues = class
  Data: array[0..1] of Integer;
  function ReadAt(Index: Integer): Integer;
  function VirtualRead: Integer; virtual;
end;
function ReadField(Box: TValues; Index: Integer): Integer;
implementation
function TValues.ReadAt(Index: Integer): Integer;
begin Result := Data[Index] end;
function ReadField(Box: TValues; Index: Integer): Integer;
begin Exit(Box.Data[Index]) end;
function TValues.VirtualRead: Integer;
begin Result := Data[0] end;
end.
""")
    (work / "Other.pas").write_text("""
unit Other;
interface
function OtherValue: Integer;
implementation
function OtherValue: Integer;
begin Result := 3 end;
end.
""")

    def build(compiled, output):
        run = subprocess.run([compiler, "--separate", "-O3", "--time=json", "-j4",
                              "main.pas", "-o", "app"], cwd=work, text=True, capture_output=True)
        assert run.returncode == 0, run
        stats = json.loads(run.stderr)
        assert (stats["compiled"], stats["inputs"]) == (compiled, 3), stats
        assert subprocess.check_output([work / "app"], cwd=work, text=True) == output + "\n"

    build(3, "4 9 4 3")
    unit.write_text(unit.read_text().replace("Data[Index]", "Data[1-Index]"))
    build(2, "9 4 4 3")
    # Virtual getters are ineligible for automatic import.
    unit.write_text(unit.read_text().replace("Result := Data[0]", "Result := Data[1]"))
    build(1, "9 4 9 3")
    build(0, "9 4 9 3")


def test_replaced_program_file(compiler, work):
    (work / "Calc.pas").write_text("""unit Calc;
{$mode delphi}
interface
function Value: Integer;
implementation
function Value: Integer;
begin Result := 11 end;
end.
""")
    main = work / "main.pas"
    main.write_text("""program Main;
{$mode delphi}
uses Calc;
begin WriteLn(Value) end.
""")
    build = _track_objects(compiler, work, 2)
    build(2, "11\n")
    main.write_text(main.read_text() + "{comment}\n")
    build(0, "11\n")
    # Simulate an editor's atomic save.
    (work / "next.pas").write_text(main.read_text())
    (work / "next.pas").replace(main)
    build(0, "11\n")
    (work / "next.pas").write_text(main.read_text().replace("Value)", "Value + 1)"))
    (work / "next.pas").replace(main)
    build(1, "12\n")


def test_specialization_ownership(compiler, work):
    # Adding a declaration transfers specialization storage from callers to
    # the main object. Removing it reverses the transfer.
    (work / "Defs.pas").write_text("""unit Defs;
{$mode delphi}
interface
var Calls: Integer;
type TBox<T> = class
  class var N: Integer;
  class constructor Init;
end;
implementation
class constructor TBox<T>.Init;
begin Inc(Calls); N := 17 end;
initialization
  Inc(Calls, 100)
end.
""")
    (work / "Other.pas").write_text("""unit Other;
{$mode delphi}
interface
procedure UseBox;
implementation
uses Defs;
procedure UseBox;
begin WriteLn(TBox<Integer>.N) end;
end.
""")
    main = work / "main.pas"
    main.write_text("""program Main;
{$mode delphi}
uses Defs, Other;
begin UseBox; WriteLn(Calls) end.
""")
    build = _track_objects(compiler, work, 3)
    build(3, "17\n101\n")
    body = main.read_text()
    main.write_text(body.replace("begin UseBox", "type TIntBox = TBox<Integer>;\nbegin UseBox"))
    build(3, "17\n101\n")
    build(0, "17\n101\n")
    main.write_text(body)
    build(3, "17\n101\n")


def test_copied_body_lookups(compiler, work):
    # Changing ReadData's default argument invalidates the inlined copy of Value.
    (work / "main.pas").write_text("""program Main;
{$mode delphi}
uses Calc;
begin WriteLn(Value) end.
""")
    calc = work / "Calc.pas"
    calc.write_text("""unit Calc;
{$mode delphi}
interface
function Value: Integer; inline;
function ReadData(N: Integer = 11): Integer;
implementation
function ReadData(N: Integer): Integer;
begin Result := N end;
function Value: Integer;
begin Result := ReadData() end;
end.
""")
    build = _track_objects(compiler, work, 2)
    build(2, "11\n")
    calc.write_text(calc.read_text().replace("= 11", "= 22"))
    build(2, "22\n")
    build(0, "22\n")


def test_copied_body_declaration_order(compiler, work):
    (work / "main.pas").write_text("""program Main;
{$mode delphi}
uses Calc;
begin WriteLn(Value) end.
""")
    (work / "Other.pas").write_text("""unit Other;
{$mode delphi}
interface
function ReadData: Integer;
implementation
function ReadData: Integer;
begin Result := 11 end;
end.
""")
    calc = work / "Calc.pas"
    calc.write_text("""unit Calc;
{$mode delphi}
interface
function Value: Integer; inline;
implementation
uses Other;
function Value: Integer;
begin Result := ReadData end;
function ReadData: Integer;
begin Result := 22 end;
end.
""")
    build = _track_objects(compiler, work, 3)
    build(3, "11\n")
    private = "function ReadData: Integer;\nbegin Result := 22 end;\n"
    text = calc.read_text()
    assert private in text
    calc.write_text(text.replace(private, "").replace("uses Other;\n", "uses Other;\n" + private))
    build(2, "22\n")
    build(0, "22\n")


def test_call_contracts(compiler, work):
    # Callers depend on inferred noreturn behavior and implementation-side inline directives.
    (work / "main.pas").write_text("""program Main;
{$mode delphi}
uses SysUtils, Actions;
begin
  try
    DoWork;
    WriteLn('returned')
  except
    WriteLn('caught')
  end
end.
""")

    def actions(directive, body):
        (work / "Actions.pas").write_text(f"""unit Actions;
{{$mode delphi}}
interface
procedure DoWork;
implementation
uses SysUtils;
procedure DoWork; {directive}
begin {body} end;
end.
""")

    build = _track_objects(compiler, work, 2)
    actions("", "raise Exception.Create('stop')")
    build(2, "caught\n")
    actions("", "WriteLn('working')")
    build(2, "working\nreturned\n")
    actions("inline;", "WriteLn('working')")
    build(2, "working\nreturned\n")
    actions("", "WriteLn('working')")
    build(2, "working\nreturned\n")
    actions("", "WriteLn('other')")
    build(1, "other\nreturned\n")


def test_external_binding_dependencies(compiler, work):
    (work / "main.pas").write_text("program Main; uses Client; begin Show end.\n")
    (work / "Client.pas").write_text("""unit Client;
interface
procedure Show;
implementation
uses Actions;
procedure Show; begin WriteLn(Convert(65), ' ', Convert(97)) end;
end.
""")
    build = _track_objects(compiler, work, 2)
    for count, name, expected in (2, "toupper", "65 65\n"), (2, "tolower", "97 97\n"), (0, "tolower", "97 97\n"):
        (work / "Actions.pas").write_text(f"""unit Actions;
interface
function Convert(N: LongInt): LongInt; cdecl;
implementation
function Convert(N: LongInt): LongInt; cdecl; external 'c' name '{name}';
end.
""")
        build(count, expected)


def test_moved_header(compiler, work):
    # Moving the header changes which Price constant supplies the default argument.
    (work / "main.pas").write_text("program Main; {$mode delphi} uses Calc; begin WriteLn(Value) end.\n")
    (work / "Rates.pas").write_text("unit Rates; interface const Price = 11; implementation end.\n")
    price, value = "const Price = 22;\n", "function Value(X: Integer = Price): Integer;\n"
    build = _track_objects(compiler, work, 2)
    for count, order, expected in (2, value + price, "11\n"), (2, price + value, "22\n"), (0, price + value, "22\n"):
        (work / "Calc.pas").write_text(f"""unit Calc;
{{$mode delphi}}
interface
uses Rates;
{order}implementation
function Value(X: Integer): Integer;
begin Result := X end;
end.
""")
        build(count, expected)


def test_copied_body_helpers(compiler, work):
    # A helper can change method resolution without appearing by name in the inline body.
    (work / "main.pas").write_text("program Main; {$mode delphi} uses Calc; begin WriteLn(Value) end.\n")
    value = "function Value: Integer;\nvar D: TData;\nbegin Result := D.ReadValue end;\n"
    helper = "type TOverride = record helper for TData\n  function ReadValue: Integer;\nend;\n"
    build = _track_objects(compiler, work, 2)
    for count, order, expected in ((2, value + helper, "11\n"), (2, helper + value, "22\n"),
                                   (0, helper + value, "22\n"), (2, value + helper, "11\n")):
        (work / "Calc.pas").write_text(f"""unit Calc;
{{$mode delphi}}
interface
type TData = record
  function ReadValue: Integer;
end;
function Value: Integer; inline;
implementation
function TData.ReadValue: Integer;
begin Result := 11 end;
{order}function TOverride.ReadValue: Integer;
begin Result := 22 end;
end.
""")
        build(count, expected)


def test_copied_body_operators(compiler, work):
    (work / "main.pas").write_text("program Main; {$mode objfpc} uses Calc; begin WriteLn(Value) end.\n")
    (work / "Numbers.pas").write_text("""unit Numbers;
{$mode objfpc}
interface
type TNum = record N: Integer end;
operator + (A: TNum; B: Int64): Integer;
implementation
operator + (A: TNum; B: Int64): Integer;
begin Result := 11 end;
end.
""")
    private = "operator + (A: TNum; B: Integer): Integer;\nbegin Result := %d end;\n"
    value = "function Value: Integer;\nvar A: TNum; B: Integer;\nbegin A.N := 0; B := 5; Result := A + B end;\n"
    build = _track_objects(compiler, work, 3)
    for count, text, expected in ((3, value, "11\n"), (2, private % 22 + value, "22\n"),
                                  (0, private % 22 + value, "22\n"), (1, private % 33 + value, "33\n"),
                                  (2, value + private % 33, "11\n")):
        (work / "Calc.pas").write_text(f"""unit Calc;
{{$mode objfpc}}
interface
function Value: Integer; inline;
implementation
uses Numbers;
{text}end.
""")
        build(count, expected)


def test_specialization_dependencies(compiler, work):
    # Specialized methods depend on type argument declarations. Unrelated
    # private edits must leave the cached object valid.
    for i in 1, 2:
        (work / f"Box{i}.pas").write_text(f"""unit Box{i};
{{$mode delphi}}
interface
type
  TBox{i}<T> = class
    class function Size: Integer; static;
  end;
implementation
class function TBox{i}<T>.Size: Integer;
begin Result := SizeOf(T) end;
end.
""")
    (work / "main.pas").write_text("""program Main;
{$mode delphi}
uses Box1, Box2, Rate, Data;
type
  TFirst = TBox1<Integer>;
  TSecond = TBox2<TArray<TItem>>;
  TThird = TBox2<TItem>;
begin WriteLn(TFirst.Size, ' ', TSecond.Size, ' ', TThird.Size, ' ', Price) end.
""")

    def rate(extra):
        (work / "Rate.pas").write_text(f"""unit Rate;
interface
function Price: Integer;
implementation
const Extra = {extra};
function Price: Integer;
begin Result := Extra end;
end.
""")

    def data(fields):
        (work / "Data.pas").write_text(f"""unit Data;
interface
type
  TPart = record {fields}: Integer end;
  TItem = record Part: TPart end;
implementation
end.
""")

    build = _track_objects(compiler, work, 4)
    rate(5)
    data("A")
    build(4, "4 8 4 5\n")
    rate(6)
    build(1, "4 8 4 6\n")
    data("A, B")
    build(2, "4 8 8 6\n")


def test_stable_groups(compiler, work):
    # Adding a private method must preserve group assignments.
    names = [f"U{i}" for i in range(12)]
    for name in names:
        (work / f"{name}.pas").write_text(
            f"unit {name};\ninterface\nfunction Get{name}: Integer;\nimplementation\n"
            f"function Get{name}: Integer; begin Result := 1 end;\nend.\n")
    (work / "main.pas").write_text(
        f"program Main; uses {', '.join(names)}; begin WriteLn({' + '.join('Get' + n for n in names)}) end.\n")
    build = _track_objects(compiler, work, 6)
    build(6, "12\n")
    edited = work / "U7.pas"
    text = edited.read_text()
    for count in 1, 2, 3:
        extra = "".join(f"type T{i} = class procedure Act; end;\nprocedure T{i}.Act; begin end;\n" for i in range(count))
        edited.write_text(text.replace("implementation\n", "implementation\n" + extra))
        # Adding a class also invalidates the runtime object's class tables.
        build(2, "12\n")


def test_published_property_dependencies(compiler, work):
    # Keep Classes out of the first build. Its collection support already imports
    # TypInfo, which would enable property metadata before the main program asks for it.
    def shapes(default):
        (work / "Shapes.pas").write_text(f"""unit Shapes;
{{$mode objfpc}}{{$M+}}
interface
function NewShape: TObject;
implementation
type
  TShape = class
  private
    FSides: Integer;
    function GetSides: Integer;
  published
    property Sides: Integer read GetSides default {default};
  end;
function TShape.GetSides: Integer;
begin Result := FSides + 3 end;
function NewShape: TObject;
begin Result := TShape.Create end;
end.
""")

    (work / "Plain.pas").write_text("""unit Plain;
interface
function One: Integer;
implementation
function One: Integer;
begin Result := 1 end;
end.
""")

    def main(body, units=""):
        (work / "main.pas").write_text(f"""program Main;
{{$mode objfpc}}
uses Shapes, Plain{units};
var P: TObject;
begin P := NewShape; {body} end.
""")

    build = _track_objects(compiler, work, 3)
    shapes(3)
    main("WriteLn(P.ClassName, One)")
    build(3, "TShape1\n")
    main("WriteLn(GetOrdProp(P, 'Sides'), ' ', GetPropInfo(P, 'Sides')^.Default, One)", ", TypInfo")
    build(3, "3 31\n")
    shapes(4)
    build(2, "3 41\n")
    build(0, "3 41\n")


def test_program_property_rebuild(compiler, work):
    # The program owns the class, but the runtime object defines the RTTI
    # for its published set and the enum used by that set.
    for name in "ABCD":
        (work / f"{name}.pas").write_text(f"unit {name}; interface implementation initialization end.")
    build = _track_objects(compiler, work, 6)
    for count, color, extra in ((6, "Red", ""), (2, "Green", ""), (1, "Green", "!")):
        (work / "main.pas").write_text(f"""program Main;
{{$mode objfpc}}{{$H+}}{{$M+}}
uses A, B, C, D, TypInfo;
type
  TColor = ({color}, Blue);
  TColors = set of TColor;
  TShape = class
  private FColors: TColors;
  published property Colors: TColors read FColors write FColors;
  end;
var Shape: TShape;
begin
  Shape := TShape.Create;
  Shape.Colors := [{color}];
  WriteLn(GetSetProp(Shape, 'Colors'), '{extra}');
  Shape.Free
end.
""")
        build(count, color + extra + "\n")


def test_late_interface_dispatch(compiler, work):
    # Only the late specialization's interface table references the imported inline method.
    check(compiler, work, "program Main; uses Bases, Lists; begin WriteLn(TMaker<Integer>.Make.Value) end.", "13\n",
          flags=("--separate",), files={"Bases.pas": """
unit Bases;
interface
type
  IRead = interface ['{11223344-2222-3333-4444-555555555556}'] function Value: Integer; end;
  TBase = class(TInterfacedObject)
    F: array[0..3] of Integer;
    procedure Fill(N: Integer);
    function Value: Integer; inline;
  end;
implementation
procedure TBase.Fill(N: Integer);
var I: Integer;
begin for I := 0 to 3 do F[I] := N + I end;
function TBase.Value: Integer;
begin Result := F[0] * F[1] + F[3] - F[2] end;
end.
""", "Lists.pas": """
unit Lists;
interface
uses Bases;
type
  TReader<T> = class(TBase, IRead) Item: T; end;
  TMaker<T> = class class function Make: IRead; static; end;
implementation
class function TMaker<T>.Make: IRead;
var O: TReader<TArray<T>>;
begin O := TReader<TArray<T>>.Create; O.Fill(3); Result := O end;
end.
"""})


def test_program_in_pieces(compiler, work):
    # Large programs are compiled while later routines are still being bound,
    # with expressions passed as trees. Declarations, specializations and
    # literals first used late must still precede their uses.
    count = 1200
    routine = """
function F%(i)d(N: Integer): Int64;
var R: TRec; S: string; W: UnicodeString; A: array of Integer; O: TBase; P: PInteger; D: Double; Kinds: TKinds;
begin
  R.X := N * %(i)d + Table[N and 3]; R.Next := @R;
  Inc(R.Next^.X, Ord(N > 2) - Ord(not Odd(%(i)d)));
  S := 'routine%(i)d'; S[1] := Chr(Ord('A') + %(i)d mod 26); W := UnicodeString(S) + '-%(i)d';
  SetLength(A, N + 2); A[N] := Length(S) shl 2; P := @A[N]; P^ := P^ xor -%(i)d;
  if Odd(N + %(i)d) then O := TLeft.Create(N) else O := TRight.Create(-N);
  try
    if (O is TLeft) and ((N > 0) or (A[0] <> 0)) then R.X := R.X + TLeft(O).Extra * 3
    else if O is TRight then Dec(R.X, (O as TRight).Value(%(i)d));
    Kinds := [kOne, TKind((N + %(i)d) mod 3)];
    if (kTwo in Kinds) <> (N = 1) then R.X := -R.X;
    D := ArcTan(1.0) * 4.0e-3 / -2.5e-3 + %(i)d;
    Result := Int64(R.X) * $100000001 + A[N] + Ord(S[1]) + Length(W) + Round(D * 1000) + Cardinal(-N) div 7;
  finally O.Free end;
  %(late)s
end;
"""
    late = "try if N = 3 then raise Exception.Create('late%(i)d') except on E: Exception do Inc(Result, Length(E.Message)) end;\n" \
           "  Inc(Result, TBox<TArr%(i)d>.Size + Trunc(Exp(Ln(8.0)) + 0.5));"

    def expected(i, n):
        wrap = lambda v, bits: (v + (1 << bits - 1)) % (1 << bits) - (1 << bits - 1)
        x = n * i + [5, -6, 7, 1 << 20][n & 3] + (n > 2) - (i % 2 == 0)
        name = len(f"routine{i}")
        a = (name << 2) ^ -i
        # A[0] is only the changed element when N is zero.
        left = (n + i) % 2 == 1
        if left and (n > 0 or a != 0): x += (n + 10) * 3
        elif not left: x -= -n * 2 + i
        if ((n + i) % 3 == 2) != (n == 1): x = -x
        d = 3.141592653589793 / 4 * 4.0e-3 / -2.5e-3 + i
        result = x * 0x100000001 + a + 65 + i % 26 + name + 1 + len(str(i)) + round(d * 1000) + (-n) % (1 << 32) // 7
        if i % 400 == 399: result += (len(f"late{i}") if n == 3 else 0) + 4 * i + 8
        return wrap(result, 64)

    types = "".join(f"  TArr{i} = array[1..{i}] of Integer;\n" for i in range(count) if i % 400 == 399)
    bodies = "".join(routine % {"i": i, "late": late % {"i": i} if i % 400 == 399 else ""} for i in range(count))
    calls = "".join(f"  Add(F{i}({i % 5}));\n" for i in range(count))
    source = f"""
program Pieces;
{{$mode delphi}}
uses SysUtils;
type
  TKind = (kZero, kOne, kTwo);
  TKinds = set of TKind;
  PRec = ^TRec;
  TRec = record X: Integer; Next: PRec end;
  TBase = class
    N: Integer;
    constructor Create(V: Integer);
    function Value(I: Integer): Integer; virtual; abstract;
  end;
  TLeft = class(TBase) function Extra: Integer; function Value(I: Integer): Integer; override; end;
  TRight = class(TBase) function Value(I: Integer): Integer; override; end;
  TBox<T> = class class function Size: Integer; static; end;
{types}
const Table: array[0..3] of Integer = (5, -6, 7, 1 shl 20);
var Total: Int64; Lines: Integer;
constructor TBase.Create(V: Integer); begin N := V end;
function TLeft.Extra: Integer; begin Result := N + 10 end;
function TLeft.Value(I: Integer): Integer; begin Result := I end;
function TRight.Value(I: Integer): Integer; begin Result := N * 2 + I end;
class function TBox<T>.Size: Integer; begin Result := SizeOf(T) end;
{bodies}
procedure Add(V: Int64);
begin
  Total := Total xor V + 1; Inc(Lines);
  if Lines mod 100 = 0 then WriteLn(Total)
end;
begin
{calls}end.
"""
    total, lines = 0, ""
    for i in range(count):
        total = (total ^ expected(i, i % 5)) + 1
        total = (total + (1 << 63)) % (1 << 64) - (1 << 63)
        if i % 100 == 99: lines += f"{total}\n"
    check(compiler, work, source, lines)
    # Trees must mean the same as the C++ they replace, with any number of threads.
    for folder, flags, env in (("text", "-j4", {"FTLC_PASCAL_TEXT": "1"}), ("serial", "-j1", {})):
        (work / folder).mkdir()
        subprocess.run([compiler, "-O3", flags, "main.pas", "-o", folder + "/app"], cwd=work, check=True,
                       env={**os.environ, **env})
        assert (work / folder / "app").read_bytes() == (work / "app").read_bytes(), folder


def test_streamed_diagnostics(compiler, work):
    # PsArray is in the initial runtime. Specialization in the program body
    # streams a new record declaration whose field exceeds the object size limit.
    (work / "main.pas").write_text("""program TooLarge;
type TBig<T> = record
  Data: array[0..$1fffffff] of T;
end;
begin
  WriteLn(SizeOf(TBig<QWord>))
end.
""")
    run = subprocess.run([compiler, "-j2", "-fsyntax-only", "-ferror-limit=1", "main.pas"],
                         cwd=work, text=True, capture_output=True)
    assert run.returncode == 1, run
    assert "T elements[N];" in run.stderr and "PsArray<uint64_t,536870912>" in run.stderr, run.stderr


def test_public_routine_aliases(compiler, work):
    # The Pascal and external declarations name the same function, even when
    # a callback initializer precedes the alias on its implementation.
    source = """program Aliases;
uses Worker;
function Other(X: Integer): Integer; external name 'transform_one';
function Local(X: Integer): Integer; external name 'transform_two';
begin
  WriteLn(Transform(5), ' ', Initial(3), ' ', Other(6), ' ', Local(9));
  WriteLn(Pointer(@Transform) = Pointer(@Other))
end.
"""
    files = {"Worker.pas": """unit Worker;
{$mode objfpc}
interface
function Transform(X: Integer): Integer;
type TTransform = function(X: Integer): Integer;
var Initial: TTransform = @Transform;
implementation
function Transform(X: Integer): Integer; [public, alias:'transform_one', inline];
begin Result := X+1 end;
function PrivateTransform(X: Integer): Integer; public name 'transform_two';
begin Result := X+2 end;
end.
"""}
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "6 4 7 11\nTRUE\n", flags=flags, files=files)


def test_environment_includes(compiler, work):
    (work / "main.pas").write_text("""
program BuildInfo;
begin WriteLn('[', {$I %Build_Label%}, ']') end.
""")
    for mode in (["--cache"], ["--separate"]):
        cmd = [compiler, *mode, "main.pas", "-o", "app"]
        env = dict(os.environ, Build_Label="wrong case")
        env.pop("BUILD_LABEL", None)
        for label in (None, "first", "next's", "next's"):
            if label is not None:
                env["BUILD_LABEL"] = label
            build = subprocess.run(cmd, env=env, cwd=work, capture_output=True, text=True, check=True)
            if label is None:
                assert "BUILD_LABEL" in build.stderr, build
            output = subprocess.check_output([work / "app"], cwd=work, text=True)
            assert output == f"[{label or ''}]\n", (cmd, build, output)
        if mode == ["--cache"]:
            stats = subprocess.check_output([compiler, "--cache=stats"], cwd=work, text=True)
            assert "1 of 4 lookups" in stats, stats


def test_long_string_switch(compiler, work):
    source = """program StringMode;
uses Classes, Other;
begin WriteLn(SizeOf(string), ' ', Other.Size, ' ', SizeOf(TStringList)) end.
"""
    files = {"other.pas": "unit Other; interface const Size = SizeOf(string); implementation end."}
    check(compiler, work, source, "8 8 8\n", flags=("-S2", "-Sh"), files=files)
    check(compiler, work, source, "256 256 8\n", flags=("-Sh", "-Mobjfpc"), files=files)
    check(compiler, work, source, "256 256 8\n", flags=("-Sh-",), files=files)
    check(compiler, work, "{$mode objfpc}\n" + source, "256 8 8\n", flags=("-Sh",), files=files)


def test_unicode_modes(compiler, work):
    wide_api = """
unit WideApi;
{$mode delphiunicode}
interface
{$ifndef UNICODE}{$fatal Missing Unicode define}{$endif}
{$ifndef FPC_DELPHI}{$fatal Missing Delphi define}{$endif}
type TLetter = Char;
function First(P: PChar): TLetter;
function Twice(const S: string): string;
implementation
function First(P: PChar): TLetter;
begin Result := P^ end;
function Twice(const S: string): string;
begin Result := S+S end;
end.
"""
    check(compiler, work, """
program MixedMode;
{$mode objfpc}{$H+}{$codepage utf8}
uses CWString, WideApi;
{$ifdef UNICODE}{$fatal Leaked Unicode dialect}{$endif}
var S: string; U: UnicodeString;
begin
  S := 'α';
  U := Twice(UTF8Decode(S));
  WriteLn(SizeOf(Char),' ',SizeOf(TLetter),' ',Length(S),' ',Length(U),' ',Ord(First(PWideChar(U))));
  WriteLn(UTF8Encode(U))
end.
""", "1 2 2 2 945\nαα\n", flags=("--separate",), files={"wideapi.pas": wide_api})

    source = """
var S: string; P: PChar; Q: PPChar; A: string[6];
begin
  WriteLn(SizeOf(S[1]),' ',SizeOf(Char),' ',SizeOf(P^),' ',SizeOf(Q^^),' ',SizeOf(A))
end.
"""
    check(compiler, work, source, "2 2 2 2 7\n", flags=("-Mdelphiunicode",))
    check(compiler, work, "{$mode objfpc}{$modeswitch unicodestrings}" + source, "1 2 2 2 7\n")
    check(compiler, work, "{$mode delphiunicode}{$modeswitch unicodestrings-}" + source, "1 1 1 1 7\n")
