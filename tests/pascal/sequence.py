from pascal.support import check, reject


def test_indirect_call_order(compiler, work):
    check(compiler, work, """
program Indirect;
{$mode objfpc}
var Target: procedure(N: Integer);
procedure Old(N: Integer); begin Halt(1) end;
procedure NewTarget(N: Integer); begin WriteLn(N) end;
function Change: Integer;
begin Target := @NewTarget; Result := 42 end;
begin
  Target := @Old;
  Target(Change())
end.
""", "42\n")


def test_open_argument_order(compiler, work):
    check(compiler, work, """
program OpenArguments;
{$mode delphi}
{$delphiorder on}
type TPair = array[1..2] of Integer;
     TVector = array of Integer;
var Trace: Integer; Data: TPair;
function Step(N: Integer): Integer;
begin Trace := 10 * Trace + N; Result := N end;
function Pair(N: Integer): TPair;
begin Result[1] := Step(N); Result[2] := 42 end;
function Vector(N: Integer): TVector;
begin SetLength(Result, 2); Result[0] := Step(N); Result[1] := 43 end;
procedure Show(A: Integer; const B: array of Integer; C: Integer);
begin WriteLn(Trace, ' ', A, ' ', Length(B), ' ', B[0], ' ', C); Trace := 0 end;
function First(const A: array of Integer): Integer;
begin Result := Step(A[0]) end;
procedure Raw(A: Integer; const B; C: Integer);
begin WriteLn(Trace, ' ', A, ' ', Integer(B), ' ', C); Trace := 0 end;
begin
  Data[1] := 1; Data[2] := 12;
  Show(Step(1), [Step(2), Step(3)], Step(4));
  Show(Step(1), Data[Step(2)], Step(3));
  Show(Step(1), Pair(2), Step(3));
  Show(Step(1), Vector(2), Step(3));
  Show(Step(1), Slice(Pair(4), Step(2)), Step(3));
  Show(Step(1), Slice(Vector(4), Step(2)), Step(3));
  Raw(Step(1), Data[Step(2)], Step(3));
  Raw(Step(1), Step(2), Step(3));
  Raw(First(Data), Data[1], Step(2))
end.
""", "4231 1 2 2 4\n321 1 1 12 3\n231 1 2 2 3\n231 1 2 2 3\n"
     "3241 1 2 4 3\n3241 1 2 4 3\n321 1 12 3\n321 1 2 3\n12 1 1 2\n",
          flags=("--separate",))
    reject(compiler, work, """
procedure Show(const A: array of Integer); begin end;
begin Show([1..3]) end.
""", "expected an open array")
    reject(compiler, work, """
procedure Change(var A: array of Integer); begin A := [1,2] end;
begin end.
""", "cannot assign to an open array parameter")


def test_open_argument_storage(compiler, work):
    check(compiler, work, """
program OpenStorage;
{$mode objfpc}{$H+}
uses SysUtils;
type TPair = array[1..2] of Integer;
var Calls: Integer; Data: TPair; Saved: AnsiString;
function Step(N: Integer): Integer;
begin Inc(Calls); Result := N end;
function Text(N: Integer): string;
begin Result := 'text' + IntToStr(Step(N)) end;
function GetSaved: AnsiString;
begin Result := Saved end;
procedure Raw(const S);
begin WriteLn(Pointer(S) = Pointer(Saved)) end;
procedure ReadText(const A: array of string; N: Integer);
begin WriteLn(A[0], '/', A[1], '/', N) end;
procedure Fmt(const A: array of const; N: Integer);
begin WriteLn(Format('%s-%d', A), '/', N) end;
procedure Change(var A: array of Integer; N: Integer);
begin Inc(A[0], N); WriteLn(Length(A), ' ', A[0]) end;
begin
  Saved := Text(0); Raw(Saved); Raw(GetSaved);
  ReadText([Text(1), Text(2)], Step(3));
  Fmt([Text(4), Step(5)], Step(6));
  Data[1] := 4; Data[2] := 5;
  Change(Slice(Data, Step(1)), Step(2));
  Change(Data[Step(1)], Step(2));
  WriteLn(Data[1], ' ', Data[2], ' ', Calls)
end.
""", "TRUE\nTRUE\ntext1/text2/3\ntext4-5/6\n1 6\n1 8\n8 5 11\n")


def test_pointer_owners(compiler, work):
    check(compiler, work, """
program PointerOwners;
uses SysUtils;
type TBytes = array of Byte;
function Bytes(N: Byte): TBytes;
begin
  SetLength(Result, 1);
  Result[0] := N
end;
function Text(N: Integer): string;
begin
  Result := 'text' + IntToStr(N)
end;
procedure Show(A: PChar; constref B: PChar; C, D: Pointer; E: PWideChar);
begin
  Writeln(A, ' ', B, ' ', PByte(C)^, ' ', PByte(D)^, ' ', Ord(E[4]))
end;
begin
  Show(PChar(Text(1)), PChar(Text(2)), Pointer(Bytes(3)), Pointer(Bytes(4)),
       PWideChar(UnicodeString(Text(5))));
  Writeln(PChar(Text(6)) + Text(7))
end.
""", "text1 text2 3 4 53\ntext6text7\n")


def test_projected_owners(compiler, work):
    check(compiler, work, """
program Projections;
{$mode delphi}
{$pointermath on}
{$delphiorder on}
var Trace: Integer;
function Step(Id: Integer): Integer;
begin Trace := Trace * 10 + Id; Result := 1 end;
function Text(Id: Integer): AnsiString;
begin
  Trace := Trace * 10 + Id;
  Result := 'abcdefg';
  Result := Result + '!'
end;
procedure Show(P: PChar; Tag: Integer);
begin WriteLn(P[0], ' ', Trace); Trace := 0 end;
procedure ReadOnly(constref C: Char; Tag: Integer);
begin WriteLn(C, ' ', Trace); Trace := 0 end;
procedure Change(var C: Char; Tag: Integer);
begin C := 'z'; WriteLn(C, ' ', Trace); Trace := 0 end;
begin
  Show(PChar(Text(1)) + 1, Step(2));
  Show(PChar(PByte(Pointer(PChar(Text(1)) + Step(2))) + Step(3)), Step(4));
  Show(Step(1) + PChar(Text(2)), Step(3));
  ReadOnly((PChar(Text(1)) + Step(2))^, Step(3));
  ReadOnly(PChar(Text(1))[Step(2)], Step(3));
  Change(PChar(Text(1))[Step(2)], Step(3));
  Show(@PChar(Text(1))[Step(2)], Step(3));
  WriteLn((PChar(Text(1)) + Step(2) - Step(3))^, ' ', Trace)
end.
""", "b 21\nc 1234\nb 123\nb 123\nb 213\nz 213\nb 213\na 123\n")


def test_managed_projection_owners(compiler, work):
    source = """
program ManagedProjections;
{$mode delphi}
{$pointermath on}
type
  TBytes = array of Byte;
  TRow = record A, B: LongInt; Data: TBytes; P: PByte end;
  PRow = ^TRow;
  TRows = array of TRow;
  TFixed = array[3..4] of LongInt;
var N: Integer;
function Bytes(X: Integer): TBytes;
begin SetLength(Result, 2); Result[0] := X; Result[1] := X + 1 end;
function Row(X: Integer): TRow;
begin
  Result.A := X; Result.B := X + 1; Result.Data := Bytes(X + 2);
  Result.P := @Result.Data[1]
end;
function Rows(X: Integer): TRows;
begin SetLength(Result, 1); Result[0] := Row(X) end;
function Fixed(X: Integer): TFixed;
begin Result[3] := X; Result[4] := X + 1 end;
function Next: Integer;
begin Result := 1 end;
procedure ReadByte(constref X: Byte; Y: Integer);
begin WriteLn(X, ' ', Y) end;
procedure ReadInt(constref X: LongInt; Y: Integer);
begin WriteLn(X, ' ', Y) end;
procedure Change(var X: LongInt; Y: Integer);
begin Inc(X, Y); WriteLn(X) end;
procedure Raw(const X; Y: Integer);
begin WriteLn(PByte(@X)^, ' ', Y) end;
procedure Addr(X: Pointer; Y: Integer);
begin WriteLn(PByte(X)^, ' ', Y) end;
procedure One(X: Pointer);
begin WriteLn(PByte(X)^) end;
begin
  ReadByte(Bytes(12)[1], Next);
  ReadInt(Rows(34)[0].B, Next);
  ReadInt(PRow(Pointer(Rows(56)))^.B, Next);
  ReadByte(Rows(70)[0].Data[1], Next);
  ReadByte(Row(80).Data[1], Next);
  ReadInt(Fixed(88)[4], Next);
  Change(Rows(90)[0].B, Next);
  Raw(Bytes(100)[1], Next);
  Addr(Pointer(PtrUInt(Pointer(Bytes(110))) + 1), Next);
  Addr(Pointer(PtrUInt(Pointer(Bytes(120))) + Next), Next);
  ReadInt(LongInt(Rows(130)[0].B), Next);
  One(Pointer(PtrUInt(Pointer(Bytes(140))) + Next));
  N := Rows(150)[0].Data[Next];
  WriteLn(N);
  ReadByte(Rows(160)[0].P^, Next);
  Addr(Pointer(@Rows(170)[0].B), Next)
end.
"""
    expected = "13 1\n35 1\n57 1\n73 1\n83 1\n89 1\n92\n101 1\n111 1\n121 1\n131 1\n141\n153\n163 1\n171 1\n"
    for order in ("", "{$delphiorder on}"):
        for ranges in ("", "{$R+}"):
            for flags in ((), ("--separate",)):
                check(compiler, work, source.replace("{$pointermath on}", "{$pointermath on}" + order + ranges),
                      expected, flags=flags, levels=("-O3",))


def test_ordered_call_unwind(compiler, work):
    check(compiler, work, """
program Unwind;
uses SysUtils;
type TRow = record Text: string; List: array of string end;
var Trace, Total: Integer; Before, After: TFPCHeapStatus;
function MakeRow(Id: Integer): TRow;
begin
  Trace := Trace * 10 + Id;
  Result.Text := 'row' + IntToStr(Id);
  SetLength(Result.List, 1);
  Result.List[0] := Result.Text
end;
function Merge(const A,B: TRow): TRow;
begin
  Result := A;
  Result.Text := A.Text + ':' + B.Text;
  Result.List[0] := B.Text
end;
function ReadRow(const Row: TRow): string;
begin
  Result := Row.Text + ':' + Row.List[0]
end;
function Fail: TRow;
begin
  Result := MakeRow(4);
  raise Exception.Create('failed')
end;
procedure Run;
var Row: TRow; I: Integer; Value: string;
begin
  Row := Merge(MakeRow(1), MakeRow(2));
  Value := ReadRow(Row) + ReadRow(Merge(MakeRow(3), MakeRow(4)));
  if Value <> 'row1:row2:row2row3:row4:row4' then Halt(1);
  if Trace <> 1234 then Halt(2);
  for I := 1 to 20 do begin
    Trace := 0;
    try
      Row := Merge(MakeRow(1), Fail);
      Halt(3)
    except
      on E: Exception do
        if E.Message = 'failed' then Inc(Total)
    end;
    if Trace <> 14 then Halt(4);
    if Row.Text <> 'row1:row2' then Halt(5)
  end
end;
begin
  Before := GetFPCHeapStatus;
  Run;
  After := GetFPCHeapStatus;
  Writeln(Total, ' ', Int64(After.CurrHeapUsed) - Int64(Before.CurrHeapUsed))
end.
""", "20 0\n")


def test_loop_labels(compiler, work):
    check(compiler, work, """
program Labels;
label Again;
var I, Total, Trace: Integer;
function Step(N: Integer): Integer;
begin
  Trace := Trace * 10 + N;
  Result := N
end;
function Add(A, B: Integer): Integer;
begin
  Result := A + B
end;
begin
  for I := 1 to 4 do begin
    Trace := 0;
  Again:
    if Add(Step(1), Step(2)) <> 3 then Halt(1);
    if Trace = 12 then goto Again;
    if Trace <> 1212 then Halt(2);
    try
      if Odd(I) then Continue;
      Inc(Total, Step(3) + Step(4))
    finally
      Inc(Total)
    end
  end;
  Writeln(Total, ' ', Trace)
end.
""", "18 121234\n")


def test_projection_operations(compiler, work):
    source = """
program ProjectionOperations;
{$mode delphi}
{$pointermath on}
type TInts = array of Integer;
     TStrings = array of AnsiString;
     PText = ^AnsiString;
     TChars = array of Char;
     TCharTable = array[Char] of Integer;
var Text: AnsiString; Table: TCharTable;
function Ints: TInts;
begin SetLength(Result,1); Result[0]:=7 end;
function Strings: TStrings;
begin SetLength(Result,1); Result[0]:=Text end;
function Chars: TChars;
begin SetLength(Result,1); Result[0]:=#255 end;
function Next: Integer;
begin Result:=1 end;
procedure See(X,Y: Integer);
begin Writeln(X,' ',Y) end;
procedure Change(var X: Char; N: Integer);
begin X:='x'; Writeln(X,' ',N) end;
procedure PutOne(out X: AnsiString);
begin X:='one'; Writeln(X) end;
procedure Put(out X: AnsiString; N: Integer);
begin X:='new'; Writeln(X,' ',N) end;
procedure Raw(out X; N: Integer);
begin PText(@X)^:='raw'; Writeln(PText(@X)^,' ',N) end;
procedure Address(P: PChar; N: Integer);
begin Writeln(P^,' ',N) end;
begin
  Text:='old';
  See(-Ints[0],Next);
  See(not Ints[0],Next);
  See(-Ints[0]+Next,Next);
  See(ShortInt(-Ints[0]),Next);
  See(+ShortInt(Ints[0]),Next);
  Writeln(-Ints[0],' ',not Ints[0]);
  Change(Strings[0][1],Next);
  Address(@Strings()[0][1],Next);
  PutOne(Strings[0]);
  Put(Strings[0],Next);
  Raw(Strings[0],Next);
  Table[#255]:=42;
  See(Table[Chars[0]],Next);
  Writeln(Text)
end.
"""
    expected = "-7 1\n-8 1\n-6 1\n-7 1\n7 1\n-7 -8\nx 1\no 1\none\nnew 1\nraw 1\n42 1\nold\n"
    for order in ("", "{$delphiorder on}"):
        for ranges in ("", "{$R+}"):
            for flags in ((), ("--separate",)):
                check(compiler, work, source.replace("{$mode delphi}", "{$mode delphi}" + order + ranges),
                      expected, flags=flags, levels=("-O3",))


def test_projection_statement_owners(compiler, work):
    source = """
program ProjectionStatements;
{$mode delphi}
{$delphiorder on}
type TFixed = array[0..1] of Integer;
  TRow = record N: Integer; Data: TFixed end;
  TRows = array of TRow;
var P: ^Integer; I: Integer;
function Rows: TRows;
begin SetLength(Result,1); Result[0].N:=7; Result[0].Data[0]:=8; Result[0].Data[1]:=9; P:=@Result[0].N end;
function Next: Integer;
begin Writeln(P^); Result:=1 end;
begin
  Rows[0].N := Next;
  with Rows[0] do begin Inc(N); Writeln(N, ' ', Data[0]) end;
  for I in Rows[0].Data do Writeln(I)
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "7\n8 8\n8\n9\n", flags=flags, levels=("-O3",))
        # Compound assignment binds the destination before its RHS too.
        check(compiler, work, source.replace("Rows[0].N := Next", "Rows[0].N += Next"),
              "7\n8 8\n8\n9\n", flags=flags, levels=("-O3",))


def test_projection_receiver_owners(compiler, work):
    source = """
program ProjectionReceivers;
{$mode delphi}
{$delphiorder on}
type TProc = procedure(X: Integer);
     TRow = record
       N: Integer;
       Fn: TProc;
       procedure Show(A,B: Integer);
       function ReadN: Integer;
       property Value: Integer read ReadN;
     end;
     TRows = array of TRow;
var Trace: Integer;
procedure TRow.Show(A,B: Integer);
begin Writeln(N,' ',A,' ',B,' ',Trace); Trace:=0 end;
function TRow.ReadN: Integer;
begin Result:=N end;
procedure Print(X: Integer);
begin Writeln(X,' ',Trace); Trace:=0 end;
function Rows: TRows;
begin Trace:=Trace*10+1; SetLength(Result,1); Result[0].N:=7; Result[0].Fn:=Print end;
function Step(N: Integer): Integer;
begin Trace:=Trace*10+N; Result:=N end;
function Pick(A,B: Integer): Integer;
begin Trace:=Trace*10+4; Result:=0 end;
procedure Pair(A,B: Integer);
begin Writeln(A,' ',B,' ',Trace); Trace:=0 end;
begin
  Rows[Pick(0,0)].Show(Step(2),Step(3));
  Pair(Rows[0].Value,Step(2));
  Rows[Pick(0,0)].Fn(Step(2))
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "7 2 3 4132\n7 2 21\n2 412\n", flags=flags, levels=("-O3",))


def test_projection_order(compiler, work):
    source = """
program ProjectionOrder;
{$mode delphi}
type TInts = array of Integer;
     TRow = record Data: TInts end;
     TRows = array of TRow;
var Trace: Integer;
function Step(N: Integer): Integer;
begin Trace:=Trace*10+N; Result:=0 end;
function Rows(N: Integer): TRows;
begin Step(N); SetLength(Result,1); SetLength(Result[0].Data,1); Result[0].Data[0]:=7 end;
procedure See(constref N: Integer; X: Integer);
begin Writeln(N,' ',Trace); Trace:=0 end;
begin
  See(Rows(1)[Step(2)].Data[Step(3)],Step(4));
  Writeln(Rows(1)[Step(2)].Data[Step(3)]+Step(4),' ',Trace); Trace:=0;
  Writeln(Step(1)+Rows(2)[Step(3)].Data[Step(4)],' ',Trace)
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "7 1234\n7 1234\n7 1234\n", flags=flags, levels=("-O3",))
        check(compiler, work, source.replace("{$mode delphi}", "{$mode delphi}{$delphiorder on}"),
              "7 2134\n7 2134\n7 3241\n", flags=flags, levels=("-O3",))


def test_deep_projection_owners(compiler, work):
    depth = 18
    types = "T0 = Integer;\n" + "".join(f"T{i} = array of T{i-1};\n" for i in range(1, depth + 1))
    init = "".join("SetLength(Result" + "[0]" * i + ",1);\n" for i in range(depth))
    path = "[0]" * depth
    source = f"""
program DeepProjection;
{{$mode delphi}}
type {types}
function Make: T{depth};
begin {init} Result{path} := 42 end;
procedure See(constref N: Integer; X: Integer);
begin WriteLn(N, ' ', X) end;
function Next: Integer;
begin Result := 1 end;
begin
  WriteLn(Make{path});
  See(Make{path}, Next)
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "42\n42 1\n", flags=flags, levels=("-O3",))


def test_dynamic_array_joins(compiler, work):
    # Evaluate constructor elements once before subsequent operands.
    check(compiler, work, """
program Twice;
{$mode delphi}
type TA = array of Integer;
var A: TA; N: Integer;
function Next: Integer;
begin Inc(N); Result := N end;
function Rest: TA;
begin Inc(N); Result := [N * 10] end;
procedure Show(const A: TA);
var I: Integer;
begin
  Write(N, ':');
  for I in A do Write(' ', I);
  WriteLn;
  N := 0
end;
begin
  A := [4]; A := [Next] + A; Show(A);
  A := [Next] + Rest; Show(A);
  A := Rest + [Next, Next]; Show(A);
  A := Concat([Next], Rest, [Next]); Show(A)
end.
""", "1: 1 4\n2: 1 20\n3: 10 2 3\n3: 1 20 3\n")
    # Concatenating with an empty array shares the nonempty array's buffer.
    check(compiler, work, """
program Sharing;
{$mode delphi}
type TA = array of Integer;
var A, B, E: TA; P: ^TA;
begin
  E := nil;
  A := [4]; B := A + E; B[0] := 5; WriteLn(A[0]);
  A := [4]; B := Concat(E, A); B[0] := 5; WriteLn(A[0]);
  A := [4]; B := Concat(E, A, E); B[0] := 5; WriteLn(A[0]);
  A := [4]; B := A + []; B[0] := 5; WriteLn(A[0]);
  A := [4]; B := A + A; B[0] := 5; WriteLn(A[0]);
  P := @B;
  WriteLn(Length(Concat(P^)), ' ', Concat(P^)[1])
end.
""", "5\n5\n5\n5\n4\n2 4\n")
