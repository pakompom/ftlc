"""Source diagnostics on the bound Pascal control flow."""

import json
import subprocess

from pascal.support import check, reject


def test_nonlocal_jump(compiler, work):
    for flags in ((), ("--separate",)):
        check(compiler, work, """
program NonLocal;
{$mode objfpc}{$H+}
type
  TDecoder = record
    State: jmp_buf;
    Value: LongInt;
  end;
procedure Fail(var State: jmp_buf; Value: LongInt);
begin LongJmp(State,Value) end;
procedure Decode(P: pjmp_buf; Value: LongInt);
begin Fail(P^,Value) end;
procedure Run(Value: LongInt);
var D: TDecoder; Code: LongInt;
begin
  D.Value := Value;
  Code := SetJmp(D.State);
  if Code = 0 then Decode(@D.State,D.Value);
  WriteLn(D.Value, ' ', Code)
end;
begin
  Run(42);
  Run(-1)
end.
""", "42 42\n-1 -1\n", flags=flags)


def test_counted_loop_range(compiler, work):
    check(compiler, work, """
program CountedRange;
{$mode objfpc}
type TValues = array of LongInt;
var Values: TValues; Calls: LongInt;
function Sum(const A: TValues): LongInt;
var I: LongInt;
begin
  Result := 0;
  for I := 0 to High(A) do Inc(Result, A[I])
end;
function Limit(N: LongInt): Int64;
begin
  Inc(Calls);
  Result := N
end;
{$Q+}{$R+}
procedure Run;
var I, N: LongInt;
begin
  if Sum(Values) <> 0 then Halt(1);
  SetLength(Values, 67);
  for I := 0 to High(Values) do Values[I] := I - 32;
  if Sum(Values) <> 67 then Halt(2);
  SetLength(Values, 64);
  if Sum(Values) <> -32 then Halt(3);
  N := 0;
  for I := 0 to Limit(-2) do Halt(4);
  for I := High(LongInt) - 2 to Limit(High(LongInt)) do begin
    Inc(N);
    if N > 3 then Halt(5);
    Continue
  end;
  for I := -2 to Limit(1) do Inc(N);
  WriteLn(N, ' ', Calls)
end;
begin
  Run
end.
""", "7 3\n", levels=("-O0", "-O3"))


def test_assignment_flow(compiler, work):
    source = """
program Flow;
uses SysUtils;
function Fail: Integer;
begin
  try
    try raise Exception.Create('fail') finally WriteLn('inner') end
  finally WriteLn('outer') end
end;
function Compute(B: Boolean): Integer;
label Start, Count;
var X, Y, Z, N: Integer;
begin
  if TryStrToInt('8', X) and (X > 0) then WriteLn(X);
  if B then Exit(2) else Y := 5;
  goto Start;
  Count:
  repeat
    try
      Inc(Z);
      if Z = 10 then Break;
      Continue
    finally Inc(Y) end
  until False;
  try Exit(Z + Y) finally WriteLn(Y) end;
  Start:
  Z := SizeOf(N);
  Assert(N = 0);
  if Z = 4 then goto Count;
  Exit(0)
end;
begin
  WriteLn(Compute(False));
  try WriteLn(Fail) except on E: Exception do WriteLn(E.Message) end
end.
"""
    check(compiler, work, source, "8\n11\n21\ninner\nouter\nfail\n", flags=("-Werror",))


def test_flow_warnings(compiler, work):
    (work / "main.pas").write_text("""program Warnings;
function Empty: Integer;
begin
end;
procedure Probe(B: Boolean);
var X, Y, Z, N, I: Integer;
begin
  if B and (X > 0) then WriteLn(X);
  Y := Y + 1;
  if B then Exit else Z := 5;
  WriteLn(Z);
  Inc(N);
  for I := I to 3 do WriteLn(I)
end;
begin
end.
""")
    for mode in ("-fsyntax-only", "--separate", "--emit-cpp"):
        cmd = [compiler, mode, "--diagnostics-format=json", "main.pas", "-o", "out"]
        build = subprocess.run(cmd, cwd=work, text=True, capture_output=True)
        assert build.returncode == 0, build
        warnings = [json.loads(line) for line in build.stderr.splitlines()]
        assert sorted((d["line"], d["col"], d["flag"]) for d in warnings) == [
            (2, 10, "-Wreturn-type"), (8, 13, "-Wuninitialized"), (9, 8, "-Wuninitialized"),
            (12, 7, "-Wuninitialized"), (13, 12, "-Wuninitialized")], warnings
        assert all(w["severity"] == "warning" and w["file"].endswith("main.pas") for w in warnings)
        strict = subprocess.run([*cmd, "-Werror", "-Wno-uninitialized"], cwd=work,
                                text=True, capture_output=True)
        assert strict.returncode == 1 and "'Empty'" in json.loads(strict.stderr)["message"], strict
        quiet = subprocess.run([*cmd, "-Wno-uninitialized", "-Wno-return-type"], cwd=work,
                               text=True, capture_output=True)
        assert quiet.returncode == 0 and not quiet.stderr, quiet


def test_flow_large_scope(compiler, work):
    names = [f"V{i}" for i in range(75)]
    source = "program Wide; procedure Compute; var " + ",".join(names) + ": Integer;\nbegin\n"
    source += "".join(f"  {v} := {i};\n" for i, v in enumerate(names[:-1]))
    source += "  WriteLn(" + "+".join(names) + ")\nend;\nbegin end."
    reject(compiler, work, source, "'V74' is read before assignment", flags=("-Werror",))


def test_label_diagnostics(compiler, work):
    for stmt, kind in (("for I := 1 to 5 do Here: WriteLn(I)", "for"),
                       ("with R do Here: WriteLn(Field)", "with"),
                       ("case I of 1: Here: WriteLn(I) end", "case")):
        (work / "main.pas").write_text(f"""program Jump;
label Here;
var I: Integer; R: record Field: Integer end;
begin
  goto Here;
  {stmt}
end.
""")
        for mode in ("-fsyntax-only", "--emit-cpp", "--separate"):
            cmd = [compiler, mode, "--diagnostics-format=json", "main.pas"]
            run = subprocess.run(cmd, cwd=work, text=True, capture_output=True)
            assert run.returncode == 1, run
            error = json.loads(run.stderr)
            assert "goto into a '" + kind + "' statement" in error["message"], error
            assert error["line"] == 5 and error["col"] == 8, error
            note, = error["notes"]
            assert note["line"] == 6 and "'Here'" in note["message"], note
    reject(compiler, work, """program Handlers;
uses SysUtils;
label Other;
begin
  try raise Exception.Create('message') except
    on ERangeError do goto Other;
    on Exception do Other: WriteLn(1)
  end
end.
""", "goto crosses an exception block boundary")
