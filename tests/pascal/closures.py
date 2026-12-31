"""Anonymous routines, function references and nested callbacks."""
from pascal.support import check, reject

BOTH = ((), ("--separate",))


def test_delphi_function_references(compiler, work):
    source = """
program References;
{$mode delphi}
type
  TProc = reference to procedure;
  TFunc<A, R> = reference to function(X: A): R;
  TPlain = function(X: Integer): Integer;
  TObj = class
    K: Integer;
    function Make: TFunc<Integer, Integer>;
    function Times(X: Integer): Integer;
  end;
function Counter(Start: Integer): TFunc<Integer, Integer>;
var N: Integer; S: string;
  procedure Nested;
  begin
    Result := function(X: Integer): Integer begin Inc(N, X); S := S + '.'; Result := N + Length(S) end;
  end;
begin N := Start; S := 'ab'; Nested end;
function TObj.Make: TFunc<Integer, Integer>;
begin Result := function(X: Integer): Integer begin Result := X * K end end;
function TObj.Times(X: Integer): Integer; begin Result := X * K * 10 end;
function Twice(X: Integer): Integer; begin Result := X * 2 end;
procedure Run(P: TProc); begin P() end;
function Apply(const F: TFunc<Integer, Integer>; X: Integer): Integer; begin Result := F(X) end;
procedure Test;
var A, B: TFunc<Integer, Integer>; O: TObj; P: TPlain; I: Integer; L: array[0..2] of TProc; V: TProc;
begin
  A := Counter(10); B := Counter(100);
  WriteLn(A(1), ' ', A(1), ' ', B(5), ' ', A(1));
  O := TObj.Create; O.K := 3; A := O.Make; WriteLn(A(5)); A := O.Times; WriteLn(A(5)); A := Twice; WriteLn(A(5));
  P := function(X: Integer): Integer begin Result := X + 1 end; WriteLn(P(1));
  WriteLn(Apply(function(X: Integer): Integer begin Result := X * X end, 9));
  for I := 0 to 2 do L[I] := procedure begin Write(I, ' ') end;
  I := 7; for V in L do V(); WriteLn;
  Run(procedure
    var Q: string;
    begin
      Q := 'inner';
      Run(procedure begin Q := Q + Chr(Ord(#48)+I) end);
      WriteLn(Q)
    end);
  V := nil; WriteLn(Assigned(V), ' ', Assigned(A)); V := L[0]; WriteLn(Assigned(V));
  O.Free
end;
begin Test end.
"""
    expected = """\
14 16 108 18
15
150
10
2
81
7 7 7\x20
inner7
FALSE TRUE
TRUE
"""
    for flags in BOTH:
        check(compiler, work, source, expected, flags=flags)


def test_objfpc_function_references(compiler, work):
    source = """
program References;
{$mode objfpc}{$H+}{$modeswitch anonymousfunctions}{$modeswitch functionreferences}{$modeswitch nestedprocvars}
uses SysUtils;
type
  TProc = reference to procedure;
  TStr = reference to function(const S: string): string;
  generic TMap<T> = reference to function(const V: T): T;
  ILife = interface end;
  TLife = class(TInterfacedObject, ILife)
    destructor Destroy; override;
  end;
  TPlain = procedure(X: Integer);
  TNest = procedure(X: Integer) is nested;
  TCmp = reference to function(A, B: Integer): Boolean;
  TRec = record V: Integer; function Get: TProc; end;
  TWithEvent = class
    FOn: TProc; FName: string;
    constructor Create(AOn: TProc);
    property OnGo: TProc read FOn write FOn;
    procedure Go;
  end;
destructor TLife.Destroy; begin WriteLn('released'); inherited end;
function TRec.Get: TProc;
var C: TRec;
begin C := Self; Result := procedure begin Inc(C.V); WriteLn('rec ', C.V) end end;
constructor TWithEvent.Create(AOn: TProc);
begin
  FOn := AOn; FName := 'ev';
  if not Assigned(FOn) then FOn := procedure begin WriteLn('default ', FName) end;
end;
procedure TWithEvent.Go; begin if Assigned(FOn) then FOn() end;
generic function Map<T>(const A: array of T; F: specialize TMap<T>): T;
var I: Integer;
begin Result := Default(T); for I := 0 to High(A) do Result := Result + F(A[I]) end;
procedure Hold(out P: TProc; Prefix: string; L: ILife; Arr: TPlain);
var Count: Integer = 5;
begin
  P := procedure begin Inc(Count); WriteLn(Prefix, Count, L <> nil) end;
end;
procedure Plain(X: Integer); begin WriteLn('plain ', X) end;
procedure Sort(var A: array of Integer; Less: TCmp);
var I, J, T: Integer;
begin
  for I := 0 to High(A) do for J := I + 1 to High(A) do
    if Less(A[J], A[I]) then begin T := A[I]; A[I] := A[J]; A[J] := T end;
end;
function Compose(F, G: TStr): TStr;
begin Result := function(const S: string): string begin Result := G(F(S)) end end;
var P, Q: TProc; R: TRec; E: TWithEvent; Data: array[0..3] of Integer = (3, 1, 4, 1); I, Calls: Integer; G: TStr; Pl: TPlain;
begin
  Hold(P, 'n=', TLife.Create, @Plain); P(); P(); Q := P; P := nil; Q(); Q := nil; WriteLn('after');
  R.V := 4; P := R.Get(); P(); P(); WriteLn(R.V);
  E := TWithEvent.Create(nil); E.Go; E.OnGo := procedure begin WriteLn('set') end; E.Go; E.OnGo(); E.Free;
  Calls := 0;
  Sort(Data, function(A, B: Integer): Boolean begin Inc(Calls); Result := A > B end);
  for I := 0 to 3 do Write(Data[I], ' '); WriteLn(Calls);
  WriteLn(specialize Map<string>(['a', 'b'], function(const V: string): string begin Result := V + V end));
  WriteLn(specialize Map<Integer>([1, 2, 3], function(const V: Integer): Integer begin Result := V * V end));
  G := Compose(function(const S: string): string begin Result := '<' + S + '>' end, @UpperCase);
  WriteLn(G('x'));
  try
    raise Exception.Create('oops');
  except
    on X: Exception do begin P := procedure begin WriteLn('caught') end; P(); WriteLn(X.Message) end;
  end;
  Pl := procedure(X: Integer) begin WriteLn('anon plain ', X) end; Pl(3);
  P := nil;
end.
"""
    expected = """\
n=6TRUE
n=7TRUE
n=8TRUE
released
after
rec 5
rec 6
4
default ev
set
set
4 3 1 1 6
aabb
14
<X>
caught
oops
anon plain 3
"""
    for flags in BOTH:
        check(compiler, work, source, expected, flags=flags)


def test_anonymous_callbacks(compiler, work):
    source = """
program Callbacks;
{$mode objfpc}{$modeswitch anonymousfunctions}{$modeswitch nestedprocvars}{$modeswitch functionreferences}
uses Classes;
type TGet = function: Integer is nested;
     TRef = reference to procedure(Sender: TObject);
var Notify: TNotifyEvent; Get: TGet;
procedure Use(P: TNotifyEvent); overload;
begin Write('method '); P(nil) end;
procedure Use(P: TRef); overload;
begin Write('reference '); P(nil) end;
procedure Run(Value: Integer);
begin
  Use(procedure(Sender: TObject) begin WriteLn(Sender = nil) end);
  Use(procedure(Sender: TObject) begin WriteLn(Value) end)
end;
begin
  Notify := procedure(Sender: TObject) begin WriteLn(Sender = nil) end;
  Get := function: Integer begin Result := 42 end;
  Notify(nil);
  WriteLn(TMethod(Notify).Data = nil, ' ', Get());
  Run(15)
end.
"""
    for flags in BOTH:
        check(compiler, work, source, "TRUE\nTRUE 42\nmethod TRUE\nreference 15\n", flags=flags)


def test_recursive_callback_types(compiler, work):
    source = """
program Callbacks;
{$mode objfpc}{$H+}
type
  POp = ^TOp;
  TOp = function(Op: POp; N: Integer): Integer;
  PStep = ^TStep;
  TStep = function(N: Integer): PStep of object;
  TCounter = class
    Step: TStep;
    Total: Integer;
    function Add(N: Integer): PStep;
  end;
function TCounter.Add(N: Integer): PStep;
begin Inc(Total, N); Result := @Step end;
function Twice(Op: POp; N: Integer): Integer;
begin
  if Op <> nil then Result := Op^(nil, N) * 2 else Result := N
end;
var C: TCounter; Next: PStep; F: TOp;
begin
  C := TCounter.Create;
  C.Step := @C.Add;
  Next := C.Step(7);
  Next^(4);
  F := @Twice;
  WriteLn(C.Total, ' ', F(@F, C.Total), ' ', SizeOf(F), ' ', SizeOf(C.Step));
  C.Free
end.
"""
    for flags in BOTH:
        check(compiler, work, source, "11 22 8 16\n", flags=flags)


def test_nested_callbacks(compiler, work):
    source = """
program Nested;
{$mode objfpc}{$modeswitch nestedprocvars}
type TVisit = procedure(X: Integer; const S: string) is nested;
  TNum = function: Integer is nested;
procedure Each(V: TVisit); var I: Integer; begin for I := 1 to 3 do V(I, 'v') end;
procedure Global(X: Integer; const S: string); begin Write(S, X, ';') end;
procedure Outer(Base: Integer);
var Sum: Integer; T: TNum;
  procedure Add(X: Integer; const S: string); begin Sum := Sum + X * Base end;
  function Get: Integer; begin Result := Sum end;
  procedure Deep;
    procedure Inner(X: Integer; const S: string); begin Add(X, S); Write(S, Sum, ' ') end;
  begin Each(@Inner); Each(@Add); Inner(1, 'i') end;
begin
  Sum := 0; Each(@Add); WriteLn(Sum); Deep; WriteLn(Sum);
  T := @Get; WriteLn(T() + 1, ' ', Assigned(T)); T := nil; WriteLn(Assigned(T));
end;
begin Outer(2); Each(@Global); WriteLn end.
"""
    expected = """\
12
v14 v18 v24 i38 38
39 TRUE
FALSE
v1;v2;v3;
"""
    for flags in BOTH:
        check(compiler, work, source, expected, flags=flags)


def test_closure_limits(compiler, work):
    head = "program Limits;\n{$mode delphi}\ntype TProc = reference to procedure; TPlain = procedure;\n"
    reject(compiler, work, head + """
procedure Test(var X: Integer);
var P: TProc;
begin P := procedure begin Inc(X) end end;
begin end.
""", "cannot capture parameter 'x'")
    reject(compiler, work, head + """
procedure Test;
var P: TPlain; X: Integer;
begin P := procedure begin Inc(X) end end;
begin end.
""", "needs a function reference type")
    reject(compiler, work, head + """
procedure Test;
var P: TProc;
  procedure Inner; begin end;
begin P := procedure begin Inner end end;
begin end.
""", "cannot use a nested routine")


def test_method_comparison(compiler, work):
    check(compiler, work, """
{$mode objfpc}{$H+}
type
  TEvent = procedure of object;
  TNode = class
    procedure Run; virtual;
    procedure Finish;
  end;
  TLeaf = class(TNode)
    procedure Run; override;
  end;
procedure TNode.Run;
begin WriteLn(1) end;
procedure TNode.Finish;
begin WriteLn(2) end;
procedure TLeaf.Run;
begin WriteLn(3) end;
var A, B, C: TNode; Event, Other: TEvent;
begin
  A := TLeaf.Create;
  B := TLeaf.Create;
  C := TNode.Create;
  Event := @A.Run;
  Other := @B.Run;
  WriteLn(Event = @A.Run, ' ', Event = @B.Run, ' ', Event = @C.Run);
  WriteLn(@A.Finish <> Event, ' ', @A.Run = Event);
  WriteLn(Event = Other, ' ', TMethod(Event).Data = TMethod(Other).Data);
  A.Free; B.Free; C.Free
end.
""", "TRUE TRUE FALSE\nTRUE TRUE\nTRUE FALSE\n")
