"""Inline variables and dynamic array values."""
from pascal.support import check, reject

BOTH = ((), ("--separate",))


def test_inline_variables(compiler, work):
    source = """
program Variables;
{$mode delphi}
uses SysUtils;
type
  TProc = reference to procedure;
  TColor = (cRed, cGreen, cBlue);
  TPair = record K: string; V: Integer; end;
  TArr = array of Integer;
  TSArr = array of string;
  TEnum = class
    FI: Integer;
    function GetCurrent: string;
    function MoveNext: Boolean;
    property Current: string read GetCurrent;
  end;
  TList = class function GetEnumerator: TEnum; end;
  TLife = class(TInterfacedObject) N: Integer; constructor Create(A: Integer); destructor Destroy; override; end;
function TEnum.GetCurrent: string; begin Result := 'e' + Chr(48 + FI) end;
function TEnum.MoveNext: Boolean; begin Inc(FI); Result := FI < 3 end;
function TList.GetEnumerator: TEnum; begin Result := TEnum.Create end;
constructor TLife.Create(A: Integer); begin N := A end;
destructor TLife.Destroy; begin WriteLn('free ', N); inherited end;
function Name: string; begin Result := 'name' end;
procedure Test(Limit: Integer);
var Log: array of TProc; Total: Integer;
begin
  Total := 0;
  for var J := 0 to Limit do Inc(Total, J);
  for var J: Byte := 3 downto 1 do Write(J, ' ');
  WriteLn(Total);
  var A, B: Integer;
  A := 4; B := A * 2;
  var S := 'text'; var T := Name; var D := 1.5; var Flag := A < B; var Big := 5000000000;
  WriteLn(S, T, D:0:2, Flag, Big, ' ', SizeOf(D), SizeOf(Big), SizeOf(A));
  const Fixed = 12; const Local = B + 1;
  WriteLn(Fixed + Local);
  for var C in S do Write(C, '.'); WriteLn;
  for var C in [cRed, cBlue] do Write(Ord(C)); for var C in TColor do Write(Ord(C)); WriteLn;
  for var X in TArr.Create(5, 6, 7) do Write(X, ' '); WriteLn;
  var L := TList.Create;
  for var X in L do Write(X, ' '); L.Free; WriteLn;
  for var I := 1 to 2 do begin
    var Life: IInterface := TLife.Create(I);
    var P: TPair; P.K := P.K + 'k' + IntToStr(I); P.V := I;
    if I = 1 then continue;
    WriteLn(P.K, P.V)
  end;
  SetLength(Log, 2);
  for var I := 0 to 1 do begin var Copy := I * 10; Log[I] := procedure begin Inc(Copy); WriteLn('copy ', Copy) end end;
  Log[0](); Log[1]();
  if Limit > 2 then begin var S := 5; WriteLn(S); Exit end;
  WriteLn('unreached')
end;
var Keep: TProc;
begin
  Test(3);
  var Hidden := 'main';
  Keep := procedure begin Hidden := Hidden + '!'; WriteLn(Hidden) end;
  Keep(); Keep();
  try
    raise Exception.Create('x')
  except on E: Exception do begin var M := E.Message; Keep := procedure begin WriteLn(E.Message, M) end; Keep() end end;
end.
"""
    expected = """\
3 2 1 6
textname1.50TRUE5000000000 884
21
t.e.x.t.
02012
5 6 7\x20
e1 e2\x20
free 1
k22
free 2
copy 11
copy 12
5
main!
main!!
xx
"""
    for flags in BOTH:
        check(compiler, work, source, expected, flags=flags)


def test_dynamic_array_values(compiler, work):
    source = """
program Arrays;
{$mode delphi}
type TI = array of Integer; TS = array of string; TM = array of TI;
  TOpt = record V: TI; end;
procedure Show(const A: TI); overload; var I: Integer; begin Write(Length(A), ':'); for I in A do Write(I, ' '); WriteLn end;
procedure Show(const A: array of string); overload; begin WriteLn('open ', Length(A)) end;
procedure Pick(const A: array of TObject); overload; begin WriteLn('open') end;
procedure Pick(const A: TArray<TObject>); overload; begin WriteLn('dynamic') end;
function Sum(const A: array of Integer): Integer; var I: Integer; begin Result := 0; for I in A do Inc(Result, I) end;
function Make: TI; begin Result := [7, 8] end;
var A, B: TI; S: TS; M: TM; O: TOpt;
begin
  A := [1, 2, 3]; Show(A); A := []; Show(A); A := TI.Create(4, 5); Show(A);
  B := A + [6] + Make; Show(B); Show(Concat(A, B)); Show([9]); Show(['x', 'yy']);
  S := ['a', 'bc']; WriteLn(S[1], Length(S)); M := [[1], [2, 3]]; Show(M[1]);
  O.V := TI.Create(); Show(O.V); WriteLn(Sum([1, 2]), Sum(B)); Show(TI.Create(1) + A);
  Insert(5, A, 1); Show(A); Pick([nil]); Pick(TArray<TObject>.Create(nil))
end.
"""
    expected = """\
3:1 2 3\x20
0:
2:4 5\x20
5:4 5 6 7 8\x20
7:4 5 4 5 6 7 8\x20
1:9\x20
open 2
bc2
2:2 3\x20
0:
330
3:1 4 5\x20
3:4 5 5\x20
open
dynamic
"""
    for flags in BOTH:
        check(compiler, work, source, expected, flags=flags)


def test_inline_variable_scope(compiler, work):
    head = "program Scope;\n{$mode delphi}\n"
    reject(compiler, work, head + "begin begin var I := 1; end; WriteLn(I) end.\n", "unknown identifier 'I'")
    reject(compiler, work, head + "begin for var I := 0 to 3 do I := 2 end.\n", "read-only")
    reject(compiler, work, head + "begin var P := nil end.\n", "cannot infer a type")
    reject(compiler, work, head + "begin const C = Length(ParamStr(0)); C := 1 end.\n", "read-only")
    reject(compiler, work, head + "label L;\nbegin goto L; var S := 'x'; L: WriteLn(S) end.\n", "goto skips the declaration of 'S'")
