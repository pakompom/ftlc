from pascal.support import check, reject


def test_variant_encoding(compiler, work):
    check(compiler, work, """
program VString;
{$mode objfpc}{$H+}{$codepage utf8}
uses CWString, Variants;
var U: UTF8String; S: AnsiString; R: RawByteString; V: Variant;
begin
  U:='π'; S:='ABC'; R:='ABC';
  V:=U; WriteLn(VarType(V), ' ', Ord(UnicodeString(V)[1]));
  V:=S; WriteLn(VarType(V));
  V:=R; WriteLn(VarType(V));
  V:='ABC'; WriteLn(VarType(V));
  V:=UTF8String('ABC'); WriteLn(VarType(V))
end.
""", "8 960\n256\n256\n256\n8\n")


def test_variant_copy(compiler, work):
    check(compiler, work, """
program VariantCopy;
{$mode objfpc}{$H+}
uses Variants, SysUtils;
var
  A: Integer;
  Source, Dest: Variant;
begin
  A := 7;
  TVarData(Source).VType := varByRef or varInteger;
  TVarData(Source).VPointer := @A;
  VarCopyNoInd(Dest,Source);
  A := 9;
  WriteLn(VarType(Dest),' ',Integer(Dest));
  Source := 'copy';
  VarCopyNoInd(Dest,Source);
  Source := 1;
  WriteLn(string(Dest));
  try VarCastError except on E:Exception do WriteLn(E.ClassName,' ',E.Message) end
end.
""", """3 7
copy
EVariantTypeCastError Invalid variant type cast
""")


def test_variant_values(compiler, work):
    check(compiler, work, """{$mode objfpc}{$H+}
program VarStore;
uses SysUtils, Variants;
type
  IPart = interface ['{0A1B2C3D-1111-2222-3333-444455556666}'] function Id: Integer; end;
  TPart = class(TInterfacedObject, IPart)
    N: Integer;
    constructor Create(A: Integer);
    destructor Destroy; override;
    function Id: Integer;
  end;
  TColor = (Red, Green, Blue);
  TRow = record Name: string; Cell: Variant; Cells: array[0..1] of Variant; end;
constructor TPart.Create(A: Integer); begin N := A end;
destructor TPart.Destroy; begin WriteLn('free ', N); inherited end;
function TPart.Id: Integer; begin Result := N end;

function Next(var N: Integer): Integer; begin Inc(N); Result := N; Write('<', N, '>') end;
function Double2(V: Variant): Variant; begin V := V * 2; Result := V end;
procedure Swap(var A, B: Variant); var T: Variant; begin T := A; A := B; B := T end;
procedure Reset(out V: Variant); begin WriteLn('reset ', VarType(V)) end;
procedure Items(const A: array of const);
var I: Integer;
begin
  for I := 0 to High(A) do
    if A[I].VType = vtVariant then Write('v', VarToStr(A[I].VVariant^), ' ') else Write(A[I].VType, ' ');
  WriteLn
end;
procedure Interfaces;
var V, W: Variant; P: IPart; U: IUnknown;
begin
  P := TPart.Create(1);
  V := P; P := nil; W := V; V := 5;
  WriteLn(VarType(W), ' ', VarSupports(W, IPart), ' ', VarSupports(V, IPart));
  U := W; P := U as IPart; WriteLn(P.Id); U := nil; P := nil;
  W := Null; WriteLn('cleared');
end;
procedure Copies;
var V, W: Variant;
  procedure Fill;
  var P: IPart;
  begin P := TPart.Create(2); V[0] := P; W := V; V[0] := 0 end;
begin
  V := VarArrayCreate([0, 1], varVariant);
  Fill; WriteLn('copy lives ', VarType(W[0]))
end;
procedure Rows;
var A, B: TRow; D: array of Variant; E: array of Integer; V: Variant; I: Integer; C: TColor;
begin
  A.Name := 'a'; A.Cell := 'text'; A.Cells[0] := 1; A.Cells[1] := 2.5;
  B := A; B.Cell := B.Cell + '!'; B.Cells[1] := B.Cells[1] + B.Cells[0];
  WriteLn(A.Cell, ' ', B.Cell, ' ', A.Cells[1], ' ', B.Cells[1]);
  SetLength(D, 3); D[0] := 'x'; D[1] := 7; D[2] := D; WriteLn(D[2][1], ' ', VarType(D[2]), ' ', VarIsEmpty(D[2][2]));
  SetLength(D, 1); SetLength(D, 2); WriteLn(D[0], VarIsEmpty(D[1]));
  SetLength(E, 3); E[1] := 7; V := E; E := nil; V[0] := '5'; E := V; WriteLn(Length(E), E[0], E[1], ' ', VarType(V));
  V := VarArrayCreate([1, 2, -1, 1], varInteger); I := 0;
  V[Next(I), -1] := 3; V[Next(I), 1] := V[1, -1] + 0.6; WriteLn(V[1, -1], ' ', V[2, 1], ' ', V[2, 0]);
  try V[3, 0] := 1 except on X: Exception do WriteLn(X.Message) end;
  try V[1] := 1 except on X: Exception do WriteLn(X.Message) end;
  try V := 5; V[1] := 1 except on X: Exception do WriteLn(X.Message) end;
  V := Blue; C := V; WriteLn(VarType(V), ' ', Ord(C), ' ', Ord(TColor(V)));
end;
procedure Flow;
var V, W: Variant; I: Integer; S: string; H: string[4]; W8: Char; U: UnicodeString;
begin
  V := 1; while V < 100 do V := V * 3; WriteLn(V);
  if V then Write('yes '); V := False; if not V then WriteLn('no');
  repeat V := V + 1 until V >= 3; WriteLn(V);
  V := 3; case V of 1: WriteLn('one'); 3: WriteLn('three') end;
  for I := V to V + 2 do Write(I); WriteLn;
  W := Double2(V); Swap(V, W); WriteLn(V, W); Reset(V); WriteLn(VarType(V));
  V := 1.5; Items([V, 'a', 3, W, Null]);
  S := 'n=' + VarToStr(W); WriteLn(S); H := 'abcdef'; V := H; WriteLn(V, Length(V)); H := V + 'z' ; WriteLn(H);
  W8 := 'q'; V := W8; WriteLn(VarType(V), V); W8 := V; WriteLn(W8); U := V; WriteLn(Length(U)); V := U; WriteLn(VarType(V));
  WriteLn(V:4, '|'); V := 7; I := V; Inc(I, Integer(V)); WriteLn(I, ' ', Byte(V), ' ', string(V), ' ', Abs(V):0:1, ' ', TVarData(V).VType, TVarData(V).VShortInt);
  V := PChar(S); WriteLn(V); V := High(QWord); WriteLn(V); V := Low(Int64); WriteLn(V, VarType(V));
  V := Unassigned; WriteLn('[', V, ']'); V := Null; try WriteLn(V) except on X: Exception do WriteLn(X.Message) end;
  V := 'x'; try I := V except on X: EVariantError do WriteLn(X.ClassName, ' ', X.Message) end;
end;
begin
  Interfaces; Copies; WriteLn('done'); Rows; Flow
end.
""", """13 TRUE FALSE
1
cleared
free 1
copy lives 13
free 2
done
text text! 2.5 3.5
7 8204 TRUE
xTRUE
357 8195
<1><2>3 4 0
Variant array bounds error
Invalid argument
Invalid argument: ShortInt
20 2 2
243
yes no
3
three
345
63
reset 0
0
v1.5 2 0 v3 v\x20
n=3
abcd4
abcd
256q
q
1
8
   q|
14 7 7 7.0 167
n=3
18446744073709551615
-922337203685477580820
[]
Could not convert variant of type (Null) into type (AnsiString)
EVariantError Invalid variant type cast
""")


def test_variant_operators(compiler, work):
    check(compiler, work, """{$mode objfpc}{$H+}
uses cwstring, variants, sysutils;
const N=10; names: array[0..N-1] of string=('byte','int','i64','dbl','cur','bool','str','abc','null','empt');
var v: array[0..N-1] of variant; i,j,k: integer; r: variant;
const ops: array[0..11] of string=('+','-','*','/','div','mod','and','or','xor','shl','shr','**');
procedure show(const x: variant);
begin
  try write(vartype(x),':',vartostr(x)) except on e: exception do write('?',e.classname) end;
end;
begin
  defaultformatsettings.decimalseparator:='.';
  v[0]:=byte(5); v[1]:=longint(-100000); v[2]:=int64(3); v[3]:=double(2.25); v[4]:=currency(1.25); v[5]:=true; v[6]:='12'; v[7]:='abc'; v[8]:=null; v[9]:=unassigned;
  for k:=0 to 10 do begin
    writeln('== ',ops[k]);
    for i:=0 to N-1 do begin
      write(names[i],': ');
      for j:=0 to N-1 do begin
        try
          case k of 0: r:=v[i]+v[j]; 1: r:=v[i]-v[j]; 2: r:=v[i]*v[j]; 3: r:=v[i]/v[j]; 4: r:=v[i] div v[j]; 5: r:=v[i] mod v[j]; 6: r:=v[i] and v[j]; 7: r:=v[i] or v[j]; 8: r:=v[i] xor v[j]; 9: r:=v[i] shl v[j]; 10: r:=v[i] shr v[j]; end;
          show(r);
        except on e: exception do write('!',e.classname) end;
        write(' ');
      end; writeln;
    end;
  end;
end.
""", """== +
byte: 3:10 3:-99995 20:8 5:7.25 6:6.25 5:4 5:17 !EVariantError 1: 0:\x20
int: 3:-99995 3:-200000 20:-99997 5:-99997.75 6:-99998.75 5:-100001 5:-99988 !EVariantError 1: 0:\x20
i64: 20:8 20:-99997 20:6 5:5.25 6:4.25 20:2 5:15 !EVariantError 1: 0:\x20
dbl: 5:7.25 5:-99997.75 5:5.25 5:4.5 6:3.5 5:1.25 5:14.25 !EVariantError 1: 0:\x20
cur: 6:6.25 6:-99998.75 6:4.25 6:3.5 6:2.5 6:0.25 6:13.25 !EVariantError 1: 0:\x20
bool: 3:4 3:-100001 20:2 5:1.25 6:0.25 5:-2 5:11 !EVariantError 1: 0:\x20
str: 5:17 5:-99988 5:15 5:14.25 6:13.25 5:11 256:1212 256:12abc 1: 0:\x20
abc: !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError 256:abc12 256:abcabc 1: 0:\x20
null: 1: 1: 1: 1: 1: 1: 1: 1: 1: 0:\x20
empt: 0: 0: 0: 0: 0: 0: 0: 0: 0: 0:\x20
== -
byte: 3:0 3:100005 20:2 5:2.75 6:3.75 5:6 5:-7 !EVariantError 1: 0:\x20
int: 3:-100005 3:0 20:-100003 5:-100002.25 6:-100001.25 5:-99999 5:-100012 !EVariantError 1: 0:\x20
i64: 20:-2 20:100003 20:0 5:0.75 6:1.75 20:4 5:-9 !EVariantError 1: 0:\x20
dbl: 5:-2.75 5:100002.25 5:-0.75 5:0 6:1 5:3.25 5:-9.75 !EVariantError 1: 0:\x20
cur: 6:-3.75 6:100001.25 6:-1.75 6:-1 6:0 6:2.25 6:-10.75 !EVariantError 1: 0:\x20
bool: 3:-6 3:99999 20:-4 5:-3.25 6:-2.25 5:0 5:-13 !EVariantError 1: 0:\x20
str: 5:7 5:100012 5:9 5:9.75 6:10.75 5:13 5:0 !EVariantError 1: 0:\x20
abc: !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError 1: 0:\x20
null: 1: 1: 1: 1: 1: 1: 1: 1: 1: 0:\x20
empt: 0: 0: 0: 0: 0: 0: 0: 0: 0: 0:\x20
== *
byte: 3:25 3:-500000 20:15 5:11.25 6:6.25 5:-5 5:60 !EVariantError 1: 0:\x20
int: 3:-500000 20:10000000000 20:-300000 5:-225000 6:-125000 5:100000 5:-1200000 !EVariantError 1: 0:\x20
i64: 20:15 20:-300000 20:9 5:6.75 6:3.75 20:-3 5:36 !EVariantError 1: 0:\x20
dbl: 5:11.25 5:-225000 5:6.75 5:5.0625 6:2.8125 5:-2.25 5:27 !EVariantError 1: 0:\x20
cur: 6:6.25 6:-125000 6:3.75 6:2.8125 6:1.5625 6:-1.25 6:15 !EVariantError 1: 0:\x20
bool: 3:-5 3:100000 20:-3 5:-2.25 6:-1.25 5:1 5:-12 !EVariantError 1: 0:\x20
str: 5:60 5:-1200000 5:36 5:27 6:15 5:-12 5:144 !EVariantError 1: 0:\x20
abc: !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError 1: 0:\x20
null: 1: 1: 1: 1: 1: 1: 1: 1: 1: 0:\x20
empt: 0: 0: 0: 0: 0: 0: 0: 0: 0: 0:\x20
== /
byte: 5:1 5:-0.00005 5:1.66666666666667 5:2.22222222222222 5:4 5:-5 5:0.416666666666667 !EVariantError 1: !EZeroDivide\x20
int: 5:-20000 5:1 5:-33333.3333333333 5:-44444.4444444444 5:-80000 5:100000 5:-8333.33333333333 !EVariantError 1: !EZeroDivide\x20
i64: 5:0.6 5:-0.00003 5:1 5:1.33333333333333 5:2.4 5:-3 5:0.25 !EVariantError 1: !EZeroDivide\x20
dbl: 5:0.45 5:-0.0000225 5:0.75 5:1 5:1.8 5:-2.25 5:0.1875 !EVariantError 1: !EZeroDivide\x20
cur: 6:0.25 6:0 6:0.4167 6:0.5556 6:1 6:-1.25 6:0.1042 !EVariantError 1: !EZeroDivide\x20
bool: 5:-0.2 5:0.00001 5:-0.333333333333333 5:-0.444444444444444 5:-0.8 5:1 5:-0.0833333333333333 !EVariantError 1: !EZeroDivide\x20
str: 5:2.4 5:-0.00012 5:4 5:5.33333333333333 5:9.6 5:-12 5:1 !EVariantError 1: !EZeroDivide\x20
abc: !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError 1: !EVariantError\x20
null: 1: 1: 1: 1: 1: 1: 1: 1: 1: 1:\x20
empt: 5:0 5:0 5:0 5:0 5:0 5:0 5:0 !EVariantError 1: !EZeroDivide\x20
== div
byte: 3:1 3:0 20:1 3:2 3:5 3:-5 3:0 !EVariantError 1: !EDivByZero\x20
int: 3:-20000 3:1 20:-33333 3:-50000 3:-100000 3:100000 3:-8333 !EVariantError 1: !EDivByZero\x20
i64: 20:0 20:0 20:1 3:1 3:3 20:-3 3:0 !EVariantError 1: !EDivByZero\x20
dbl: 3:0 3:0 3:0 3:1 3:2 3:-2 3:0 !EVariantError 1: !EDivByZero\x20
cur: 3:0 3:0 3:0 3:0 3:1 3:-1 3:0 !EVariantError 1: !EDivByZero\x20
bool: 3:0 3:0 20:0 3:0 3:-1 3:1 3:0 !EVariantError 1: !EDivByZero\x20
str: 3:2 3:0 3:4 3:6 3:12 3:-12 3:1 !EVariantError 1: !EDivByZero\x20
abc: !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError 1: !EVariantError\x20
null: 1: 1: 1: 1: 1: 1: 1: 1: 1: 1:\x20
empt: 3:0 3:0 20:0 3:0 3:0 3:0 3:0 !EVariantError 1: !EDivByZero\x20
== mod
byte: 3:0 3:5 20:2 3:1 3:0 3:0 3:5 !EVariantError 1: !EDivByZero\x20
int: 3:0 3:0 20:-1 3:0 3:0 3:0 3:-4 !EVariantError 1: !EDivByZero\x20
i64: 20:3 20:3 20:0 3:1 3:0 20:0 3:3 !EVariantError 1: !EDivByZero\x20
dbl: 3:2 3:2 3:2 3:0 3:0 3:0 3:2 !EVariantError 1: !EDivByZero\x20
cur: 3:1 3:1 3:1 3:1 3:0 3:0 3:1 !EVariantError 1: !EDivByZero\x20
bool: 3:-1 3:-1 20:-1 3:-1 3:0 3:0 3:-1 !EVariantError 1: !EDivByZero\x20
str: 3:2 3:12 3:0 3:0 3:0 3:0 3:0 !EVariantError 1: !EDivByZero\x20
abc: !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError 1: !EVariantError\x20
null: 1: 1: 1: 1: 1: 1: 1: 1: 1: 1:\x20
empt: 3:0 3:0 20:0 3:0 3:0 3:0 3:0 !EVariantError 1: !EDivByZero\x20
== and
byte: 3:5 3:0 20:1 3:0 3:1 11:True 3:4 !EVariantError 1: 0:\x20
int: 3:0 3:-100000 20:0 3:0 3:0 11:True 3:0 !EVariantError 1: 0:\x20
i64: 20:1 20:0 20:3 3:2 3:1 20:3 3:0 !EVariantError 1: 0:\x20
dbl: 3:0 3:0 3:2 3:2 3:0 3:2 3:0 !EVariantError 1: 0:\x20
cur: 3:1 3:0 3:1 3:0 3:1 3:1 3:0 !EVariantError 1: 0:\x20
bool: 3:5 3:-100000 20:3 3:2 3:1 11:True 11:True !EVariantError 1: 0:\x20
str: 3:4 3:0 3:0 3:0 3:0 11:True 3:12 !EVariantError 1: 0:\x20
abc: !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError 0:\x20
null: 1: 1: 1: 1: 1: 1: 1: !EVariantError 1: 0:\x20
empt: 0: 0: 0: 0: 0: 0: 0: 0: 0: 0:\x20
== or
byte: 3:5 3:-99995 20:7 3:7 3:5 11:True 3:13 !EVariantError 17:5 0:\x20
int: 3:-99995 3:-100000 20:-99997 3:-99998 3:-99999 11:True 3:-99988 !EVariantError 3:-100000 0:\x20
i64: 20:7 20:-99997 20:3 3:3 3:3 20:-1 3:15 !EVariantError 20:3 0:\x20
dbl: 3:7 3:-99998 3:3 3:2 3:3 3:-1 3:14 !EVariantError 5:2.25 0:\x20
cur: 3:5 3:-99999 3:3 3:3 3:1 3:-1 3:13 !EVariantError 6:1.25 0:\x20
bool: 3:-1 3:-1 20:-1 3:-1 3:-1 11:True 11:True !EVariantError 11:True 0:\x20
str: 3:13 3:-99988 3:15 3:14 3:13 11:True 3:12 !EVariantError 256:12 0:\x20
abc: !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError 0:\x20
null: 17:5 3:-100000 20:3 5:2.25 6:1.25 11:True 256:12 !EVariantError 1: 0:\x20
empt: 0: 0: 0: 0: 0: 0: 0: 0: 0: 0:\x20
== xor
byte: 3:0 3:-99995 20:6 3:7 3:4 11:False 3:9 !EVariantError 1: 0:\x20
int: 3:-99995 3:0 20:-99997 3:-99998 3:-99999 11:False 3:-99988 !EVariantError 1: 0:\x20
i64: 20:6 20:-99997 20:0 3:1 3:2 20:-4 3:15 !EVariantError 1: 0:\x20
dbl: 3:7 3:-99998 3:1 3:0 3:3 3:-3 3:14 !EVariantError 1: 0:\x20
cur: 3:4 3:-99999 3:2 3:3 3:0 3:-2 3:13 !EVariantError 1: 0:\x20
bool: 3:-6 3:99999 20:-4 3:-3 3:-2 11:False 11:False !EVariantError 1: 0:\x20
str: 3:9 3:-99988 3:15 3:14 3:13 11:False 3:0 !EVariantError 1: 0:\x20
abc: !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError 1: 0:\x20
null: 1: 1: 1: 1: 1: 1: 1: 1: 1: 0:\x20
empt: 0: 0: 0: 0: 0: 0: 0: 0: 0: 0:\x20
== shl
byte: 3:160 3:5 20:40 3:20 3:10 3:-2147483648 3:20480 !EVariantError 1: 0:\x20
int: 3:-3200000 3:-100000 20:-800000 3:-400000 3:-200000 3:0 3:-409600000 !EVariantError 1: 0:\x20
i64: 20:96 20:12884901888 20:24 3:12 3:6 20:-9223372036854775808 3:12288 !EVariantError 1: 0:\x20
dbl: 3:64 20:8589934592 3:16 3:8 3:4 3:0 3:8192 !EVariantError 1: 0:\x20
cur: 3:32 20:4294967296 3:8 3:4 3:2 20:-9223372036854775808 3:4096 !EVariantError 1: 0:\x20
bool: 3:-32 3:-1 20:-8 3:-4 3:-2 3:-2147483648 3:-4096 !EVariantError 1: 0:\x20
str: 3:384 20:51539607552 3:96 3:48 3:24 3:0 3:49152 !EVariantError 1: 0:\x20
abc: !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError 1: 0:\x20
null: 1: 1: 1: 1: 1: 1: 1: 1: 1: 0:\x20
empt: 0: 0: 0: 0: 0: 0: 0: 0: 0: 0:\x20
== shr
byte: 3:0 3:5 20:0 3:1 3:2 3:0 3:0 !EVariantError 1: 0:\x20
int: 3:134214603 3:-100000 20:2305843009213681452 20:4611686018427362904 20:9223372036854725808 3:1 20:4503599627370471 !EVariantError 1: 0:\x20
i64: 20:0 20:0 20:0 3:0 3:1 20:0 3:0 !EVariantError 1: 0:\x20
dbl: 3:0 3:0 3:0 3:0 3:1 3:0 3:0 !EVariantError 1: 0:\x20
cur: 3:0 3:0 3:0 3:0 3:0 3:0 3:0 !EVariantError 1: 0:\x20
bool: 3:134217727 3:-1 20:2305843009213693951 20:4611686018427387903 20:9223372036854775807 3:1 3:1048575 !EVariantError 1: 0:\x20
str: 3:0 3:0 3:1 3:3 3:6 3:0 3:0 !EVariantError 1: 0:\x20
abc: !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError !EVariantError 1: 0:\x20
null: 1: 1: 1: 1: 1: 1: 1: 1: 1: 0:\x20
empt: 0: 0: 0: 0: 0: 0: 0: 0: 0: 0:\x20
""")


def test_variant_comparison(compiler, work):
    check(compiler, work, """{$mode objfpc}{$H+}
uses cwstring, variants, sysutils, typinfo;
const N=11;  names: array[0..N-1] of string=('byte5','int-7','cur5','bool','str12','sabc','wstr3','null','empt','date','sEmp');
var v: array[0..N-1] of variant; i,j: integer; a,b,c: variant; s: string; x: tvariantrelationship;
function r(const x,y: variant): string;
begin
  result:='';
  try if x=y then result:=result+'=' ; if x<>y then result:=result+'#'; if x<y then result:=result+'<'; if x>y then result:=result+'>'; if x<=y then result:=result+'l'; if x>=y then result:=result+'g' except on e: exception do result:=result+'!'+copy(e.classname,1,12) end;
end;
procedure t(const n: string; const x: variant); begin try writeln(n,' ',vartype(x),' ',vartypeastext(vartype(x)),' ',vartostr(x)) except on e: exception do writeln(n,' ',vartype(x),' ',e.classname,' ',e.message) end end;
begin
  defaultformatsettings.decimalseparator:='.';
  v[0]:=byte(5); v[1]:=-7; v[2]:=currency(5); v[3]:=true; v[4]:='12'; v[5]:='abc'; v[6]:=widestring('3'); v[7]:=null; v[8]:=unassigned; v[9]:=encodedate(2024,3,5); v[10]:='';
  for i:=0 to N-1 do begin write(names[i],': '); for j:=0 to N-1 do write(r(v[i],v[j]),' '); writeln end;
  for i:=0 to N-1 do begin write(names[i],': '); for j:=0 to N-1 do try write(varsamevalue(v[i],v[j]),getenumname(typeinfo(tvariantrelationship),ord(varcomparevalue(v[i],v[j]))),' ') except on e: exception do write('!',e.classname,' ') end; writeln end;
  a:=vararraycreate([0,3],varinteger); for i:=0 to 3 do a[i]:=i*i; writeln(a[2],' ',vararraydimcount(a),' ',vararraylowbound(a,1),' ',vararrayhighbound(a,1),' ',vartype(a),' ',vartypeastext(vartype(a)));
  b:=a; b[1]:=77; writeln(a[1],' ',b[1]); vararrayredim(a,5); writeln(vararrayhighbound(a,1),' ',a[5]);
  c:=vararrayof([1,'two',3.5,null]); writeln(c[0],' ',c[1],' ',c[2],' ',vartype(c),' ',varisnull(c[3])); c[1]:=vararrayof([7,8]); writeln(c[1][1]);
  a:=vararraycreate([1,2,0,2],varvariant); a[1,2]:='q'; a[2,0]:=4; writeln(a[1,2],a[2,0],vararraydimcount(a),varisempty(a[2,1]));
  try writeln(a[3,0]) except on e: exception do writeln(e.classname,' ',e.message) end; try writeln(a[1]) except on e: exception do writeln(e.classname,' ',e.message) end; a:=5; try writeln(a[1]) except on e: exception do writeln(e.classname,' ',e.message) end;
  t('astype',varastype('12',varinteger)); t('astype',varastype(3.7,varinteger)); t('astype',varastype(65,varstring)); t('astype',varastype('1.5',vardouble)); t('astype',varastype(1,varboolean)); try t('astype',varastype('x',varinteger)) except on e: exception do writeln(e.classname,' ',e.message) end;
  t('fromdate',vartodatetime(encodedate(2024,1,2))); writeln(vartostrdef(null,'def'),' ',vartounicodestr(5)); t('empty',unassigned); t('emptyparam',emptyparam);\x20
  varclear(a); writeln(varisempty(a)); a:='x'; s:=a+'y'; writeln(s);\x20
end.
""", """byte5: =lg #>g =lg =lg #<l !EVariantErro #>g #>g #>g #<l !EVariantErro\x20
int-7: #<l =lg #<l =lg #<l !EVariantErro #<l #>g #>g #<l !EVariantErro\x20
cur5: =lg #>g =lg #>g #<l !EVariantErro #>g #>g #>g #<l !EVariantErro\x20
bool: #<l #>g #<l =lg #>g #<l #>g #>g #>g #<l #>g\x20
str12: #>g #>g #>g #<l =lg #<l #<l #>g #>g #>g #>g\x20
sabc: !EVariantErro !EVariantErro !EVariantErro #>g #>g =lg #>g #>g #>g !EVariantErro #>g\x20
wstr3: #<l #>g #<l #<l #>g #<l =lg #>g #>g #>g #>g\x20
null: #<l #<l #<l #<l #<l #<l #<l =lg #>g #<l #<l\x20
empt: #<l #<l #<l #<l #<l #<l #<l #<l =lg #<l #<l\x20
date: #>g #>g #>g #>g #<l !EVariantErro #<l #>g #>g =lg !EVariantErro\x20
sEmp: !EVariantErro !EVariantErro !EVariantErro #<l #<l #<l #<l #>g #>g !EVariantErro =lg\x20
byte5: TRUEvrEqual FALSEvrGreaterThan TRUEvrEqual TRUEvrEqual FALSEvrLessThan !EVariantError FALSEvrGreaterThan FALSEvrNotEqual FALSEvrNotEqual FALSEvrLessThan !EVariantError\x20
int-7: FALSEvrLessThan TRUEvrEqual FALSEvrLessThan TRUEvrEqual FALSEvrLessThan !EVariantError FALSEvrLessThan FALSEvrNotEqual FALSEvrNotEqual FALSEvrLessThan !EVariantError\x20
cur5: TRUEvrEqual FALSEvrGreaterThan TRUEvrEqual FALSEvrGreaterThan FALSEvrLessThan !EVariantError FALSEvrGreaterThan FALSEvrNotEqual FALSEvrNotEqual FALSEvrLessThan !EVariantError\x20
bool: FALSEvrLessThan FALSEvrGreaterThan FALSEvrLessThan TRUEvrEqual FALSEvrGreaterThan FALSEvrLessThan FALSEvrGreaterThan FALSEvrNotEqual FALSEvrNotEqual FALSEvrLessThan FALSEvrGreaterThan\x20
str12: FALSEvrGreaterThan FALSEvrGreaterThan FALSEvrGreaterThan FALSEvrLessThan TRUEvrEqual FALSEvrLessThan FALSEvrLessThan FALSEvrNotEqual FALSEvrNotEqual FALSEvrGreaterThan FALSEvrGreaterThan\x20
sabc: !EVariantError !EVariantError !EVariantError FALSEvrGreaterThan FALSEvrGreaterThan TRUEvrEqual FALSEvrGreaterThan FALSEvrNotEqual FALSEvrNotEqual !EVariantError FALSEvrGreaterThan\x20
wstr3: FALSEvrLessThan FALSEvrGreaterThan FALSEvrLessThan FALSEvrLessThan FALSEvrGreaterThan FALSEvrLessThan TRUEvrEqual FALSEvrNotEqual FALSEvrNotEqual FALSEvrGreaterThan FALSEvrGreaterThan\x20
null: FALSEvrNotEqual FALSEvrNotEqual FALSEvrNotEqual FALSEvrNotEqual FALSEvrNotEqual FALSEvrNotEqual FALSEvrNotEqual TRUEvrEqual FALSEvrNotEqual FALSEvrNotEqual FALSEvrNotEqual\x20
empt: FALSEvrNotEqual FALSEvrNotEqual FALSEvrNotEqual FALSEvrNotEqual FALSEvrNotEqual FALSEvrNotEqual FALSEvrNotEqual FALSEvrNotEqual TRUEvrEqual FALSEvrNotEqual FALSEvrNotEqual\x20
date: FALSEvrGreaterThan FALSEvrGreaterThan FALSEvrGreaterThan FALSEvrGreaterThan FALSEvrLessThan !EVariantError FALSEvrLessThan FALSEvrNotEqual FALSEvrNotEqual TRUEvrEqual !EVariantError\x20
sEmp: !EVariantError !EVariantError !EVariantError FALSEvrLessThan FALSEvrLessThan FALSEvrLessThan FALSEvrLessThan FALSEvrNotEqual FALSEvrNotEqual !EVariantError TRUEvrEqual\x20
4 1 0 3 8195 Array of Integer
1 77
5 0
1 two 3.5 8204 TRUE
8
q42TRUE
EVariantBadIndexError Variant array bounds error
EVariantInvalidArgError Invalid argument
EVariantInvalidArgError Invalid argument: ShortInt
astype 3 Integer 12
astype 3 Integer 4
astype 256 AnsiString 65
astype 5 Double 1.5
astype 11 Boolean True
EVariantError Invalid variant type cast
fromdate 7 Date 2-1-24
def 5
empty 0 Empty\x20
emptyparam 10 Error emptyparam 10 EVariantError Invalid variant type cast
TRUE
xy
""")


def test_variant_routines(compiler, work):
    check(compiler, work, """{$mode objfpc}{$H+}
program v7;
uses SysUtils, Variants;
var r: TNullCompareRule; i,j: Integer; a: array[0..3] of Variant; v,w: Variant; k: Integer; s: string; d: Double;
procedure T(const n: string; f: Integer);
var b: Boolean;
begin
  try
    b := False;
    case f of
      0: b := a[i] = a[j]; 1: b := a[i] <> a[j]; 2: b := a[i] < a[j]; 3: b := a[i] <= a[j]; 4: b := a[i] > a[j]; 5: b := a[i] >= a[j];
    end;
    write(' ',n,Ord(b));
  except on E: Exception do write(' ',n,E.ClassName,':',E.Message) end;
end;
begin
  a[0] := Unassigned; a[1] := Null; a[2] := 5; a[3] := 'x';
  for r := Low(r) to High(r) do begin
    NullEqualityRule := r; NullMagnitudeRule := r;
    for i := 0 to 3 do for j := 0 to 3 do if (i<2) or (j<2) then begin
      write(Ord(r),' ',i,j,':'); T('=',0); T('<>',1); T('<',2); T('<=',3); T('>',4); T('>=',5);
      write(' ',Ord(VarCompareValue(a[i],a[j])),VarSameValue(a[i],a[j]));
      writeln;
    end;
  end;
  NullEqualityRule := ncrLoose; NullMagnitudeRule := ncrLoose;
  NullStrictConvert := False;
  v := Null; k := v; s := v; d := v; writeln(k,'[',s,']',d:0:1);
  NullAsStringValue := 'NUL'; s := v; writeln(s,VarToStr(v)); NullAsStringValue := '';
  NullStrictConvert := True;
  { power }
  v := 5; w := v**2; writeln(VarType(w),' ',w);
  v := 5; w := v**(-1); writeln(VarType(w),' ',w);
  v := 2.5; w := v**2; writeln(VarType(w),' ',w);
  v := '3'; w := v**2; writeln(VarType(w),' ',w);
  v := Int64(5); w := v**2; writeln(VarType(w),' ',w);
  v := Currency(5); w := v**2; writeln(VarType(w),' ',w);
  v := True; w := v**2; writeln(VarType(w),' ',w);
  v := Null; w := v**2; writeln(VarType(w));
  v := Unassigned; w := v**2; writeln(VarType(w));
  v := 10; w := v**20; writeln(VarType(w),' ',w);
  { utilities }
  v := VarArrayOf([1,2,3]); writeln(VarIsArray(v),VarIsArray(v,False),VarArrayDimCount(v),VarArrayLowBound(v,1),VarArrayHighBound(v,1));
  VarArrayRedim(v,4); writeln(VarArrayHighBound(v,1),' ',VarType(v[4]),' ',string(v[2]));
  VarArrayRedim(v,1); writeln(VarArrayHighBound(v,1));
  v := VarArrayCreate([1,2,0,3],varDouble); writeln(VarArrayDimCount(v),VarArrayLowBound(v,1),VarArrayHighBound(v,2)); v[2,3] := '4.5'; writeln(string(v[2,3]),string(v[1,0]));
  VarArrayPut(v,7,[1,1]); writeln(string(VarArrayGet(v,[1,1])));
  v := VarArrayCreate([0,3],varByte); PByte(VarArrayLock(v))[2] := 9; VarArrayUnlock(v); writeln(string(v[2]));
  VarCast(w,'12',varInteger); writeln(VarType(w),' ',w);
  v := 5; writeln(VarInRange(v,1,5),VarInRange(v,6,7),VarEnsureRange(v,6,7),VarEnsureRange(v,1,3),VarEnsureRange(v,1,30));
  writeln(VarIsType(v,varShortInt),VarIsType(v,[varByte,varShortInt]),VarIsByRef(v),VarIsClear(v),VarIsCustom(v),VarIsError(v));
  v := VarFromDateTime(EncodeDate(2020,1,2)); writeln(VarType(v),VarIsFloat(v),VarIsNumeric(v),VarIsOrdinal(v),VarIsStr(v),VarIsBool(v));
  writeln(FormatDateTime('yyyy-mm-dd',VarToDateTime(v)));
  writeln(VarToStrDef(Null,'def'),VarToStrDef(5,'def'),VarToWideStr('w'),VarToWideStrDef(Null,'d'),VarToUnicodeStr('u'));
  VarClear(v); writeln(VarIsEmpty(v),VarType(v)); writeln(VarType(EmptyParam),VarIsEmptyParam(EmptyParam));
  writeln(VarTypeAsText(varString),VarTypeAsText(varArray or varVariant),VarTypeAsText(varByRef or varInteger),VarTypeAsText(999));
  writeln(VarTypeIsValidArrayType(varInteger),VarTypeIsValidArrayType(varString),VarTypeIsValidArrayType(varEmpty),VarTypeIsValidElementType(varVariant),VarTypeIsValidElementType(varString));
  try v := VarArrayCreate([0,3],varString); writeln(VarType(v)) except on E: Exception do writeln(E.ClassName,' ',E.Message) end;
  try v := VarArrayCreate([0],varInteger) except on E: Exception do writeln(E.ClassName,' ',E.Message) end;
  try v := 5; writeln(VarArrayHighBound(v,1)) except on E: Exception do writeln(E.ClassName,' ',E.Message) end;
  try v := VarArrayOf([1]); writeln(VarArrayHighBound(v,2)) except on E: Exception do writeln(E.ClassName,' ',E.Message) end;
  try v := VarArrayOf([1]); s := v; writeln(s) except on E: Exception do writeln(E.ClassName,' ',E.Message) end;
  try v := VarArrayOf([1]); writeln(v+1) except on E: Exception do writeln(E.ClassName,' ',E.Message) end;
  try v := VarArrayOf([1]); writeln(v=v) except on E: Exception do writeln(E.ClassName,' ',E.Message) end;
  try v := VarArrayOf([1]); writeln(v=1) except on E: Exception do writeln(E.ClassName,' ',E.Message) end;
  try VarCheckEmpty(v); VarCheckEmpty(Unassigned) except on E: Exception do writeln(E.ClassName,' ',E.Message) end;
end.
""", """0 00: =1 <>0 <0 <=1 >0 >=1 0TRUE
0 01: =0 <>1 <1 <=1 >0 >=0 3FALSE
0 02: =0 <>1 <1 <=1 >0 >=0 3FALSE
0 03: =0 <>1 <1 <=1 >0 >=0 3FALSE
0 10: =0 <>1 <0 <=0 >1 >=1 3FALSE
0 11: =EVariantInvalidOpError:Invalid NULL variant operation <>EVariantInvalidOpError:Invalid NULL variant operation <EVariantInvalidOpError:Invalid NULL variant operation <=EVariantInvalidOpError:Invalid NULL variant operation >EVariantInvalidOpError:Invalid NULL variant operation >=EVariantInvalidOpError:Invalid NULL variant operation 0TRUE
0 12: =EVariantInvalidOpError:Invalid NULL variant operation <>EVariantInvalidOpError:Invalid NULL variant operation <EVariantInvalidOpError:Invalid NULL variant operation <=EVariantInvalidOpError:Invalid NULL variant operation >EVariantInvalidOpError:Invalid NULL variant operation >=EVariantInvalidOpError:Invalid NULL variant operation 3FALSE
0 13: =EVariantInvalidOpError:Invalid NULL variant operation <>EVariantInvalidOpError:Invalid NULL variant operation <EVariantInvalidOpError:Invalid NULL variant operation <=EVariantInvalidOpError:Invalid NULL variant operation >EVariantInvalidOpError:Invalid NULL variant operation >=EVariantInvalidOpError:Invalid NULL variant operation 3FALSE
0 20: =0 <>1 <0 <=0 >1 >=1 3FALSE
0 21: =EVariantInvalidOpError:Invalid NULL variant operation <>EVariantInvalidOpError:Invalid NULL variant operation <EVariantInvalidOpError:Invalid NULL variant operation <=EVariantInvalidOpError:Invalid NULL variant operation >EVariantInvalidOpError:Invalid NULL variant operation >=EVariantInvalidOpError:Invalid NULL variant operation 3FALSE
0 30: =0 <>1 <0 <=0 >1 >=1 3FALSE
0 31: =EVariantInvalidOpError:Invalid NULL variant operation <>EVariantInvalidOpError:Invalid NULL variant operation <EVariantInvalidOpError:Invalid NULL variant operation <=EVariantInvalidOpError:Invalid NULL variant operation >EVariantInvalidOpError:Invalid NULL variant operation >=EVariantInvalidOpError:Invalid NULL variant operation 3FALSE
1 00: =1 <>0 <0 <=1 >0 >=1 0TRUE
1 01: =0 <>1 <1 <=1 >0 >=0 3FALSE
1 02: =0 <>1 <1 <=1 >0 >=0 3FALSE
1 03: =0 <>1 <1 <=1 >0 >=0 3FALSE
1 10: =0 <>1 <0 <=0 >1 >=1 3FALSE
1 11: =0 <>1 <0 <=0 >0 >=0 0TRUE
1 12: =0 <>1 <0 <=0 >0 >=0 3FALSE
1 13: =0 <>1 <0 <=0 >0 >=0 3FALSE
1 20: =0 <>1 <0 <=0 >1 >=1 3FALSE
1 21: =0 <>1 <0 <=0 >0 >=0 3FALSE
1 30: =0 <>1 <0 <=0 >1 >=1 3FALSE
1 31: =0 <>1 <0 <=0 >0 >=0 3FALSE
2 00: =1 <>0 <0 <=1 >0 >=1 0TRUE
2 01: =0 <>1 <1 <=1 >0 >=0 3FALSE
2 02: =0 <>1 <1 <=1 >0 >=0 3FALSE
2 03: =0 <>1 <1 <=1 >0 >=0 3FALSE
2 10: =0 <>1 <0 <=0 >1 >=1 3FALSE
2 11: =1 <>0 <0 <=1 >0 >=1 0TRUE
2 12: =0 <>1 <1 <=1 >0 >=0 3FALSE
2 13: =0 <>1 <1 <=1 >0 >=0 3FALSE
2 20: =0 <>1 <0 <=0 >1 >=1 3FALSE
2 21: =0 <>1 <0 <=0 >1 >=1 3FALSE
2 30: =0 <>1 <0 <=0 >1 >=1 3FALSE
2 31: =0 <>1 <0 <=0 >1 >=1 3FALSE
0[]0.0
NULNUL
3 25
3 0
3 4
3 9
20 25
6 25
3 1
1
0
20 7766279631452241920
TRUETRUE102
4 0 3
1
213
4.50
7
9
3 12
TRUEFALSE635
TRUETRUEFALSEFALSEFALSEFALSE
7FALSEFALSEFALSEFALSEFALSE
2020-01-02
def5wdu
TRUE0
10TRUE
AnsiStringArray of VariantRef to Integer$03E7
TRUEFALSEFALSETRUEFALSE
EVariantArrayCreateError Variant array cannot be created
EVariantArrayCreateError Variant array cannot be created
EVariantInvalidArgError Invalid argument
EVariantBadIndexError Variant array bounds error
EVariantError Invalid variant type cast
EVariantInvalidOpError Invalid variant operation Array of Variant + ShortInt
EVariantInvalidOpError Invalid variant operation Array of Variant = Array of Variant
EVariantInvalidOpError Invalid variant operation Array of Variant = ShortInt
EVariantError Variant is empty
""")


def test_variant_overloads(compiler, work):
    check(compiler, work, """{$mode objfpc}{$H+}
uses variants;
type C=class end;
procedure a(x: integer); overload; begin write('integer ') end; procedure a(x: string); overload; begin write('string ') end;
procedure b(x: integer); overload; begin write('integer ') end; procedure b(x: variant); overload; begin write('variant ') end;
procedure d(x: string); overload; begin write('string ') end; procedure d(x: variant); overload; begin write('variant ') end;
procedure e(x: double); overload; begin write('double ') end; procedure e(x: int64); overload; begin write('int64 ') end; procedure e(x: boolean); overload; begin write('bool ') end;
procedure f(x: string); overload; begin write('string ') end; procedure f(x: widestring); overload; begin write('wide ') end;
procedure g(x: double); overload; begin write('double ') end; procedure g(x: variant); overload; begin write('variant ') end;
procedure h(x: byte); overload; begin write('byte ') end; procedure h(x: variant); overload; begin write('variant ') end;
procedure k(x: int64); overload; begin write('int64 ') end; procedure k(x: longint); overload; begin write('longint ') end; procedure k(x: qword); overload; begin write('qword ') end; procedure k(x: byte); overload; begin write('byte ') end;
procedure l(x: single); overload; begin write('single ') end; procedure l(x: double); overload; begin write('double ') end; procedure l(x: currency); overload; begin write('currency ') end;
procedure m(x: pchar); overload; begin write('pchar ') end; procedure m(x: variant); overload; begin write('variant ') end;
var v: variant; i: int64; s: string; o: olevariant;
begin v:=5; i:=6; s:='7'; o:=v;
 a(v);   b(i); b(5); b(v); b('5'); b(1.5);   d(s); d('x'); d('xy'); d(5); d(v);   f(v);   g(5); g(1.5); g(v); g(s); g(single(2)); g(currency(3));   h(5); h(i); h(1000);   k(v);   l(v);   m('abc'); m(s);   b(o);\x20
writeln end.
""", """integer integer integer variant variant variant string string string variant variant wide double double variant variant double double byte byte byte byte single pchar variant variant\x20
""")


def test_variant_across_units(compiler, work):
    # Link Variant support even when only Cells references the type.
    files = {
        "Cells.pas": """unit Cells;
interface
var Shared: Variant;
type TCell = record Value: Variant end;
function Half(const V: Variant): Variant;
implementation
function Half(const V: Variant): Variant;
begin Result := V / 2 end;
end.
""",
        "Plain.pas": """unit Plain;
interface
uses Cells;
function Third(var C: TCell): string;
implementation
function Third(var C: TCell): string;
begin C.Value := C.Value + 1; Result := C.Value end;
end.
""",
    }
    source = """program Main;
uses Cells, Plain;
var C: TCell; N: Integer;
begin
  Shared := 5;
  C.Value := Half(Shared);
  WriteLn(Third(C));
  if Shared > 4 then N := Shared;
  WriteLn(N, ' ', Shared = '5')
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "3.5\n5 TRUE\n", files=files, flags=flags)


def test_variant_generics(compiler, work):
    check(compiler, work, """{$mode objfpc}{$H+}
uses Generics.Collections;
type
  TCells = specialize TList<Variant>;
  TNames = specialize TDictionary<string, Variant>;
var L: TCells; D: TNames; V: Variant; I: Integer;
begin
  L := TCells.Create;
  for I := 1 to 3 do begin L.Add(I); L.Add('item') end;
  L.Delete(1);
  for V in L do Write(V, ' ');
  WriteLn(L.Count);
  D := TNames.Create;
  D.Add('a', 1.5);
  D.Add('b', 'text');
  D['a'] := D['a'] * 2;
  WriteLn(D['a'], ' ', D['b']);
  D.Free;
  L.Free
end.
""", "1 2 item 3 item 5\n3 text\n")


def test_variant_rejects(compiler, work):
    source = """{$mode objfpc}
var V: Variant; P: PChar; I: Integer; O: TObject; R: record X: Integer end;
begin
  BODY
end.
"""
    for body, message in (
        ("V := @I", "expected 'variant' but got"),
        ("V := O", "expected 'variant' but got"),
        ("V := R", "expected 'variant' but got"),
        ("P := V", "but got 'variant'"),
        ("O := V", "but got 'variant'"),
        ("V := +V", "expected numeric operand of '+'"),
        ("Inc(V)", "expected ordinal or pointer variable"),
        ("if V in [1, 2] then", "incompatible operands for 'in'"),
        ("V.Open", "needs OLE automation"),
        ("V := V is TObject", "expected operand of 'is'"),
    ):
        reject(compiler, work, source.replace("BODY", body), message)
