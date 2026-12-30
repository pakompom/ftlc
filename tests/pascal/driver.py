import json
import subprocess

from pascal.support import check
from separate_support import macos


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
    # The run command should see changed Pascal includes, even with --cache.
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


def test_emit_cpp(compiler, work):
    (work / "demo.pp").write_text("program Demo; begin WriteLn(33) end.")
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
    # The dependency graph covers the whole program, including searches
    # that missed a file earlier in the unit or include path.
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
    # Each small unit gets its own object. Identify them by which source
    # changes them, without depending on the order of the unit graph.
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
    # User and State originally tie in size. A private helper must neither
    # change the public declarations nor move User to a different object.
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
    # Adjust is private, but part of Twice's inline body. Other only uses
    # Offset, so its object and main's object must remain clean.
    unit.write_text(unit.read_text().replace("N + Offset", "N - Offset"))
    build(2, "8 3\n")
    unit.write_text(unit.read_text().replace("Result := 3", "Result := 4"))
    build(1, "6 4\n")
    build(0, "6 4\n")
    # Imported inline code calls a private, out-of-line function. A caller
    # needs its declaration but does not depend on its implementation.
    unit.write_text(unit.read_text().replace("function Adjust", """function Bias: Integer; noinline;
begin Result := 2 end;
function Adjust""").replace("N - Offset", "N - Bias"))
    build(2, "10 4\n")
    unit.write_text(unit.read_text().replace("Result := 2 end", "Result := 1 end"))
    build(1, "12 4\n")


def test_inline_interface_dispatch(compiler, work):
    # The only native reference to the implementation is its address in
    # the interface table, which is emitted in the program's object.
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


def test_c_callback(compiler, work):
    # A C library calls back into Pascal and writes to a Pascal caller's
    # record. This exercises native function addresses in both directions.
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
    # A private layout is visible to the storage owner and its own unit,
    # but must not renumber or expose declarations in the unrelated unit.
    storage.write_text(storage.read_text().replace("TPrivate = record Value", "TPrivate = record Extra, Value"))
    assert build(2, "17 10\n") == all_objects - unrelated
    storage.write_text(storage.read_text().replace("type TPrivate", "type TAdded = record X: Int64 end; TPrivate"))
    assert build(2, "17 10\n") == all_objects - unrelated
    build(0, "17 10\n")
    # Only startup needs the new entry point's declaration.
    storage.write_text(storage.read_text().replace("end.", "initialization State.Value := 1; end."))
    assert build(2, "18 10\n") == all_objects - unrelated
    # Even a public change only reaches units that can see the interface.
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
    # Both units see Shared. They mention different routines of it.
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
    # A better overload changes what an unedited caller means.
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
    # The implementations import each other. A private descendant still
    # changes the interval used by an unrelated unit's public ancestor test.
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
    # The warning belongs to the old spelling, even if both names denote
    # the very same record in an imported unit.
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
    # Both direct callers import this accessor, but Other stays clean.
    edit("Result := State end", "Result := State + 1 end")
    build(3, "6 9 7 8 7 7 9")
    # An automatic import never pulls a private inline call tree along.
    edit("State + 2", "State + 4")
    build(1, "6 9 9 8 7 7 9")
    edit("State + 3", "State + 6")
    build(1, "6 9 9 11 7 7 9")
    edit("State + N", "State - N")
    build(1, "6 9 9 11 3 7 9")
    edit("Result := 7 end", "Result := 10 end")
    build(1, "6 9 9 11 3 10 9")
    build(0, "6 9 9 11 3 10 9")
    # Debug separate builds keep the ordinary unit-body dependency.
    build(4, "6 9 9 11 3 10 9", "-O0")
    edit("State + 1 end", "State + 2 end")
    build(1, "7 10 9 11 3 10 9", "-O0")
    build(3, "7 10 9 11 3 10 9")
    # Moving in and out of the eligible set must not affect Other.
    edit("State + 2 end", "Hidden end")
    build(3, "9 12 9 11 3 10 9")
    edit("ReadValue: Integer;\nbegin Result := Hidden", "ReadValue: Integer;\nbegin Result := State")
    build(3, "5 8 9 11 3 10 9")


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
    # A virtual body remains owned by its unit, even for this tiny getter.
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
    # Many editors write a new file and rename it.
    (work / "next.pas").write_text(main.read_text())
    (work / "next.pas").replace(main)
    build(0, "11\n")
    (work / "next.pas").write_text(main.read_text().replace("Value)", "Value + 1)"))
    (work / "next.pas").replace(main)
    build(1, "12\n")


def test_specialization_ownership(compiler, work):
    # A declaration anywhere moves the storage of a specialization from the
    # objects that use it to the program, and back.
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
    # The program contains a copy of Value. It must notice when the same text
    # comes to mean something else.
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
    # The body decides whether a call returns, and the implementation's
    # directives whether the caller needs a copy of the body.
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
    # The same header takes its default from another constant.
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
    # Nothing in the inline body names the helper that replaces a method.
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
    # Specialized methods depend on the units that declare their arguments,
    # and not on the private declarations of any other.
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
    # Another private method does not move its unit or any other.
    names = [f"U{i}" for i in range(12)]
    for name in names:
        (work / f"{name}.pas").write_text(
            f"unit {name};\ninterface\nfunction Get{name}: Integer;\nimplementation\n"
            f"function Get{name}: Integer; begin Result := 1 end;\nend.\n")
    (work / "main.pas").write_text(
        f"program Main; uses {', '.join(names)}; begin WriteLn({' + '.join('Get' + n for n in names)}) end.\n")
    build = _track_objects(compiler, work, 5)
    build(5, "12\n")
    edited = work / "U7.pas"
    text = edited.read_text()
    for count in 1, 2, 3:
        extra = "".join(f"type T{i} = class procedure Act; end;\nprocedure T{i}.Act; begin end;\n" for i in range(count))
        edited.write_text(text.replace("implementation\n", "implementation\n" + extra))
        # The new class also changes the tables that the program owns.
        build(2, "12\n")


def test_published_property_dependencies(compiler, work):
    # The program's object has the tables of every class, with the properties
    # of those that another unit keeps private.
    def shapes(default):
        (work / "Shapes.pas").write_text(f"""unit Shapes;
{{$mode objfpc}}
interface
uses Classes;
function NewShape: TPersistent;
implementation
type
  TShape = class(TPersistent)
  private
    FSides: Integer;
    function GetSides: Integer;
  published
    property Sides: Integer read GetSides default {default};
  end;
function TShape.GetSides: Integer;
begin Result := FSides + 3 end;
function NewShape: TPersistent;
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
uses Shapes, Plain, Classes{units};
var P: TPersistent;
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


def test_late_interface_dispatch(compiler, work):
    # Only the interface table of a class that a generic body specializes
    # refers to the inline method, which belongs to another object.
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
