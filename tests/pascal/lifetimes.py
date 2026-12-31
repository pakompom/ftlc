"""Records with the operators Initialize, Finalize, AddRef and Copy."""

from pascal.driver import _track_objects
from pascal.support import check, reject

BOTH = ((), ("--separate",))

HANDLES = """
program Handles;
{$mode objfpc}{$H+}
{$modeswitch advancedrecords}
uses SysUtils;
type
  THandle = record
    P: PInteger;
    S: string;
    class operator Initialize(var H: THandle);
    class operator Finalize(var H: THandle);
    class operator Copy(constref A: THandle; var B: THandle);
    class operator AddRef(var H: THandle);
  end;
  TPair = record A: THandle; L: array[1..2] of THandle; Z: string end;
  TPairs = array of TPair;
  TOwner = class H: TPair end;
  generic TBox<T> = record
    type PT = ^T;
    var V: PT;
    class operator Initialize(var B: TBox);
    class operator Finalize(var B: TBox);
    class operator Copy(constref A: TBox; var B: TBox);
  end;
  TIntBox = specialize TBox<Integer>;
var Live: Integer = 0;
class operator THandle.Initialize(var H: THandle); begin New(H.P); H.P^ := 0; Inc(Live) end;
class operator THandle.Finalize(var H: THandle); begin Dispose(H.P); H.P := nil; Dec(Live) end;
class operator THandle.Copy(constref A: THandle; var B: THandle); begin B.P^ := A.P^; B.S := A.S end;
class operator THandle.AddRef(var H: THandle);
var Q: PInteger;
begin New(Q); Q^ := H.P^; H.P := Q; Inc(Live) end;
class operator TBox.Initialize(var B: TBox); begin New(B.V); B.V^ := Default(T); Inc(Live) end;
class operator TBox.Finalize(var B: TBox); begin Dispose(B.V); Dec(Live) end;
class operator TBox.Copy(constref A: TBox; var B: TBox); begin B.V^ := A.V^ end;
function Make(I: Integer): THandle; begin Result.P^ := I; Result.S := IntToStr(I) end;
function Take(H: THandle): Integer; begin Result := H.P^; H.P^ := -1 end;
function Deep(N: Integer; H: THandle): Integer;
begin if N = 0 then Exit(Take(H)); Result := Deep(N - 1, H) + 1 end;
procedure Fill(out H: THandle; out P: TPair); begin H.P^ := 9; P.L[2].P^ := 8 end;
procedure Work;
var A, B: THandle; P, Q: TPair; D, E: TPairs; X, Y: TIntBox; O: TOwner; R: ^TPair; I: Integer; S: array of THandle;
begin
  A := Make(5); B := A; A.P^ := 77;
  WriteLn(Take(A), ' ', Take(B), ' ', B.S, ' ', Deep(3, B), ' ', Take(Make(12)));
  Fill(A, P); Q := P; WriteLn(Take(A), ' ', Take(Q.L[2]));
  SetLength(D, 3); D[2].A := Make(33); D[2].Z := 'z'; SetLength(D, 5);
  E := Copy(D, 1, 3); Delete(D, 0, 2); Insert(P, D, 1);
  WriteLn(Take(D[0].A), ' ', D[0].Z, ' ', Take(E[1].A), ' ', Length(D));
  E := Concat(D, E); D := E; SetLength(E, Length(E) - 1); WriteLn(Length(E), Length(D));
  SetLength(S, 2); S[0] := Make(4); Insert(S[0], S, 1); WriteLn(Take(S[0]), Take(S[1]));
  X.V^ := 6; Y := X; Inc(X.V^); WriteLn(X.V^, Y.V^);
  O := TOwner.Create; O.H := Q; WriteLn(Take(O.H.L[2])); O.Free;
  New(R); R^ := Q; Dispose(R);
  GetMem(R, SizeOf(TPair)); Initialize(R^); R^ := Q; Finalize(R^); FreeMem(R);
  for I := 1 to 3 do
    try
      A := Make(I);
      if I = 1 then Continue;
      raise Exception.Create('no')
    except WriteLn('caught ', Take(A)) end
end;
begin
  Work; WriteLn(Live)
end.
"""

TRACE = """
unit Traced;
{$mode objfpc}
{$modeswitch advancedrecords}
interface
type
  TItem = record
    Id: Integer;
    class operator Initialize(var R: TItem);
    class operator Finalize(var R: TItem);
  end;
var Shared: TItem;
implementation
var Next: Integer = 0;
class operator TItem.Initialize(var R: TItem); begin Inc(Next); R.Id := Next; Write('+', R.Id, ' ') end;
class operator TItem.Finalize(var R: TItem); begin Write('-', R.Id, ' ') end;
initialization
  Write('start ')
finalization
  Write('end ')
end.
"""


def test_record_lifetime(compiler, work):
    for flags in BOTH:
        check(compiler, work, HANDLES, "77 5 5 8 12\n9 8\n33 z 33 4\n67\n44\n76\n8\ncaught 2\ncaught 3\n0\n", flags=flags)


def test_temporary_finalizer_and_local_assignment(compiler, work):
    # A temporary's finalizer can reach the assignment destination through a pointer.
    check(compiler, work, """
program LocalAssignment;
{$mode objfpc}{$modeswitch advancedrecords}
type TItem = record
  Id: Integer;
  class operator Finalize(var R: TItem);
end;
var Target: ^Integer;
class operator TItem.Finalize(var R: TItem); begin Target^ := 99 end;
function Make: TItem; begin Result.Id := 3 end;
function Sum(const R: TItem; N: Integer): Integer; begin Result := R.Id + N end;
function Leave: Integer;
begin
  Target := @Result;
  with Make do Exit(Id)
end;
procedure Work;
var A, B: Integer;
begin
  A := 10; B := 4;
  Target := @A;
  A := Sum(Make, B);
  WriteLn(A)
end;
begin Work; WriteLn(Leave) end.
""", "7\n99\n")


def test_lifetime_order(compiler, work):
    # Unit globals outlive the finalization block. Locals finalize in declaration order.
    (work / "Traced.pas").write_text(TRACE)
    for flags in BOTH:
        check(compiler, work, """
program Order;
{$mode objfpc}
uses Traced;
var Global: TItem;
    Preset: TItem = (Id: 50);
procedure Work; var A, B: TItem; begin Write('work ') end;
begin
  Work; Write('main ')
end.
""", "+1 start +2 +3 +4 +5 work -4 -5 main -2 -50 end -1 ", flags=flags)


def test_lifetime_declarations(compiler, work):
    source = """program Wrong;
{$mode objfpc}{$modeswitch advancedrecords}
type T = record N: Integer; class operator %s end;
%sbegin end.
"""
    for header in ("Initialize(R: T);", "Finalize(var R: Integer);", "AddRef(var R: T; X: Integer);", "Copy(var A: T; var B: T);"):
        reject(compiler, work, source % (header, ""), "var parameter of the record type")
    reject(compiler, work, source % ("Initialize(var R: T): Integer;", ""), "has no result")
    reject(compiler, work, source % ("Initialize(var R: T);", "class operator T.Initialize(var R: T); begin end;\n"
           "type V = record case Byte of 0: (A: T); 1: (B: Byte) end;\n"), "a variant arm cannot contain managed fields")


def test_lifetime_rebuild(compiler, work):
    # Changing the lifetime operator invalidates record users. Editing only
    # its body invalidates the defining object.
    (work / "main.pas").write_text("program Main; {$mode objfpc} uses Store, Other;\n"
                                   "procedure Work; var R: TItem; begin WriteLn(R.N) end;\nbegin Work; Hello end.\n")
    (work / "Other.pas").write_text("unit Other; interface procedure Hello; implementation\n"
                                    "procedure Hello; begin WriteLn('hello') end; end.\n")
    build = _track_objects(compiler, work, 3)
    for count, name, value in (3, "Finalize", 0), (2, "Initialize", 7), (1, "Initialize", 8), (0, "Initialize", 8):
        (work / "Store.pas").write_text(f"""unit Store;
{{$mode objfpc}}{{$modeswitch advancedrecords}}
interface
type TItem = record N: Integer; class operator {name}(var R: TItem); end;
implementation
class operator TItem.{name}(var R: TItem); begin R.N := {value} end;
end.
""")
        build(count, f"{value}\nhello\n")


def test_variant_after_section(compiler, work):
    # A variant part can follow a var section, after methods.
    check(compiler, work, """
program Tagged;
{$mode objfpc}{$modeswitch advancedrecords}
type
  TTagged = record
    function Odd: Boolean;
    const Mask = 1;
    var
    case UInt32 of
      0: (Bits: PtrUInt);
      1: (Data: Pointer);
  end;
function TTagged.Odd: Boolean; begin Result := Bits and Mask <> 0 end;
var T: TTagged;
begin
  T.Data := Pointer(5);
  WriteLn(T.Odd, T.Bits, ' ', BitSizeOf(T), ' ', BitSizeOf(Word))
end.
""", "TRUE5 64 16\n")
