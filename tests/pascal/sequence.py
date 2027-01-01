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


def test_element_store_operands(compiler, work):
    # Storing through an element only reads its index, which can be a const
    # parameter or share its buffer with another string.
    source = """
program ElementStore;
{$mode delphi}
type TNames = array of AnsiString;
var A: TNames; Key, Alias: AnsiString;
function Names: TNames; begin Result := A end;
function Next: Integer; begin Result := 1 end;
procedure Mutate(var C: AnsiChar; N: Integer); begin C := 'y' end;
procedure Plain(const Key: AnsiString);
begin Names()[0][Ord(Byte(Key[1]))] := 'x' end;
{$R+}
procedure Checked(const Key: AnsiString);
begin Mutate(Names()[0][Ord(Byte(Key[1]))], Next) end;
{$R-}
begin
  SetLength(A, 1); A[0] := 'abc'; UniqueString(A[0]);
  Plain(#1); Write(A[0], ' '); Checked(#2); Write(A[0], ' ');
  Key := #3; Alias := Key; Names()[0][+Byte(Key[1])] := 'z';
  WriteLn(A[0], ' ', Pointer(Key) = Pointer(Alias));
end.
"""
    check(compiler, work, source, "xbc xyc xyz TRUE\n")


def test_method_reference_owner(compiler, work):
    # Results of a statement are released in reverse, each before its operands.
    source = """
program MethodOwner;
{$mode delphi}
{$modeswitch functionreferences}
type
  TProc = reference to procedure;
  IItem = interface procedure Show; end;
  TItem = class(TInterfacedObject, IItem)
    N: Integer;
    destructor Destroy; override;
    procedure Show;
  end;
destructor TItem.Destroy; begin WriteLn('gone ', N); inherited end;
procedure TItem.Show; begin WriteLn('show ', N) end;
function Make(N: Integer): IItem;
var O: TItem;
begin O := TItem.Create; O.N := N; Result := O end;
function Apply(P: TProc): IItem; begin P(); Result := Make(2) end;
procedure Test; begin if Apply(Make(1).Show) <> nil then WriteLn('kept') end;
begin Test end.
"""
    check(compiler, work, source, "show 1\nkept\ngone 1\ngone 2\n")


def test_string_element_access(compiler, work):
    # A var element gives the string its own buffer. Its address alone doesn't.
    source = """
program ElementAccess;
{$mode delphi}
{$delphiorder on}
var S, T: AnsiString; P: PAnsiChar;
function Same(A: Pointer; var C: AnsiChar): Boolean; begin Result := A = @C end;
begin
  S := 'abc'; UniqueString(S); T := S; WriteLn(Same(Pointer(S), S[1]), ' ', Pointer(S) = Pointer(T));
  S := 'abc'; UniqueString(S); T := S; P := @S[1]; P^ := 'x';
  WriteLn(S, ' ', T, ' ', Pointer(S) = Pointer(@S[1]))
end.
"""
    check(compiler, work, source, "TRUE FALSE\nxbc xbc TRUE\n")


def test_operands_changed_indirectly(compiler, work):
    # A local needs no temporary unless a later operand can change it.
    source = """
program Indirect;
{$mode delphi}
type TPoint = record X, Y: Integer end;
var Trace: AnsiString;
function Bump(var N: Integer): Integer; begin Inc(N); Result := N end;
function Three(A, B, C: Integer): Integer; begin Result := A * 10000 + B * 100 + C end;
function Tail: AnsiString; begin Trace := Trace + '?'; Result := 'z' end;
procedure Work;
var A, B, C, D: Integer; P: PInteger; R: TPoint; S: AnsiString; E: Integer absolute D;
  function Nested: Integer; begin Inc(B); Result := B end;
begin
  A := 1; WriteLn(Three(A, Bump(A), A));
  B := 5; WriteLn(Three(B, Nested, B));
  C := 3; P := @C; WriteLn(Three(C, Bump(P^), C));
  D := 6; WriteLn(Three(D, Bump(E), D));
  R.X := 7; R.Y := 8; with R do WriteLn(Three(R.X, Bump(X), R.Y));
  S := 'v'; WriteLn(S + Tail + S, Trace)
end;
begin Work end.
"""
    check(compiler, work, source, "10202\n50606\n30404\n60707\n70808\nvzv?\n")


def test_concatenation_order(compiler, work):
    # FPC evaluates a pair of calls right to left, and longer chains left to right.
    for order in ("off", "on"):
        source = """
program JoinOrder;
{$mode delphi}
{$delphiorder %s}
type TRow = record S: AnsiString end;
var G, Trace: AnsiString; R: TRow;
function Add(var S: AnsiString): AnsiString; begin S := S + '+'; Result := 'a' end;
function F(N: AnsiChar): AnsiString; begin Trace := Trace + N; G := G + N; Result := '<' + N + '>' end;
function Row: TRow; begin Result.S := 'r' end;
procedure Show(const S: AnsiString); begin WriteLn(S, ' ', Trace); Trace := ''; G := 'g' end;
procedure Both(const A, B: AnsiString); begin Show(A + B) end;
begin
  G := 'g';
  Show(F('1') + F('2')); Show(Concat(F('1'), F('2')));
  Show(F('1') + Concat(F('2'), F('3')));
  Show(G + F('1')); Show(F('1') + G); Show(G + F('1') + G); Show('x' + G + F('1'));
  Show(F('1') + F('2') + F('3')); G := G + F('1') + 'x'; Show(G); G := F('1') + G; Show(G);
  G := G + F('1') + G; Show(G);
  R.S := 'r'; R.S := R.S + Add(R.S) + 'x' + R.S; Show(R.S);
  Show(F('1') + 'x' + Row.S); Show(Row.S + F('1') + Row.S);
  Both(F('1'), Concat(F('2'), F('3')));
  Both(Concat(F('1'), F('2')), F('3'))
end.
""" % order
        # With Delphi ordering, the join has higher demand than a single call.
        first = "321" if order == "on" else "132"
        check(compiler, work, source, "<1><2> 21\n<1><2> 21\n<1><2><3> 123\n"
              "g1<1> 1\n<1>g1 1\ng<1>g1 1\nxg<1> 1\n<1><2><3> 123\ng<1>x 1\n<1>g1 1\n"
              "g<1>g1 1\nraxr+ \n<1>xr 1\nr<1>r 1\n"
              f"<1><2><3> {first}\n<1><2><3> 213\n")


def test_saved_append_prefix(compiler, work):
    # A second live copy of the large prefix would raise peak heap usage by at least N.
    source = """
program SavedPrefix;
{$mode objfpc}{$H+}
uses SysUtils;
const N = 131072;
var G, Saved: AnsiString; W, CopyW: UnicodeString;
    P: PAnsiString; Heap: TFPCHeapStatus; C: AnsiChar;
function Suffix: AnsiString; begin Result := 'x' end;
function Keep: AnsiString; begin Saved := G; Result := 'y' end;
function Replace: AnsiString; begin G := 'new'; Result := '/' end;
function Redirect: AnsiString; begin P := @Saved; C := 'x'; Result := '/' end;
function KeepWide: UnicodeString; begin CopyW := W; Result := 'z' end;
function Fail: AnsiString; begin G := 'changed'; raise Exception.Create('stop') end;
begin
  SetLength(G,N); G[1] := 'a';
  G := G + Suffix + ',';
  Heap := GetFPCHeapStatus;
  WriteLn(Length(G),' ',G[1],G[N+1],G[N+2],' ',Heap.MaxHeapUsed-Heap.CurrHeapUsed < N div 2);
  G := 'a'; UniqueString(G); G := G + Keep + '!'; WriteLn(G,' ',Saved);
  G := 'old'; G := G + Replace + G; WriteLn(G);
  P := @G; P^ := P^ + Redirect; WriteLn(G,' ',Saved);
  P := @G; C := 'b'; P^ := P^ + C + Redirect + '!'; WriteLn(G,' ',Saved);
  W := 'ab'; UniqueString(W); W := W + KeepWide + '!'; WriteLn(W,' ',CopyW);
  try G := G + Fail + '!' except on E:Exception do WriteLn(G,' ',E.Message) end
end.
"""
    expected = "131074 ax, TRUE\nay! a\nold/new\nold/new a/\nold/new old/newb/!\nabz! ab\nchanged stop\n"
    for flags in ((), ("--separate",)):
        check(compiler, work, source, expected, flags=flags)


def test_references_that_outlive_calls(compiler, work):
    # A method pointer, a const record and an overridden AfterConstruction can
    # all change a variable while other arguments are evaluated.
    source = """
program Reached;
{$mode delphi}
{$delphiorder on}
type
  TRow = record X: Integer; Padding: array[0..31] of LongInt; function Bump: Integer; end;
  TBound = function: Integer of object;
  TNode = class procedure AfterConstruction; override; end;
var P: ^TRow; G: Integer;
function TRow.Bump: Integer; begin Inc(X); Result := X end;
procedure TNode.AfterConstruction; begin G := 9 end;
procedure Remember(const R: TRow); begin P := @R end;
function BumpSaved: Integer; begin Inc(P^.X); Result := P^.X end;
procedure See(X, Y, Z: Integer); begin WriteLn(X, ' ', Y, ' ', Z) end;
procedure Built(N: TNode; V: Integer); cdecl; begin WriteLn(V, ' ', G); N.Free end;
procedure Work;
var R, Q: TRow; F: TBound;
begin
  R.X := 1; F := R.Bump; See(R.X, F(), R.X); WriteLn(R.X + F());
  Q.X := 1; Remember(Q); See(Q.X, BumpSaved, Q.X); WriteLn(Q.X + BumpSaved)
end;
begin Work; G := 1; Built(TNode.Create, G) end.
"""
    check(compiler, work, source, "2 2 2\n6\n2 2 2\n6\n1 9\n")


def test_checked_element_in_join(compiler, work):
    # The checked access is a variable too, so its text has to be saved.
    source = """
program Joined;
{$mode delphi}
uses SysUtils;
var A: array[0..1] of AnsiString; B: array[Boolean] of AnsiString; I,J: Integer;
function Mutate: AnsiString; begin A[0] := 'xyz'; Result := '!' end;
function Shift: AnsiString; begin I := 1; Result := '!' end;
function Beyond: AnsiString; begin I := 3; Result := '!' end;
begin
  A[0] := 'abc'; UniqueString(A[0]); {$R-} WriteLn(A[0] + Mutate + '?');
  A[0] := 'abc'; UniqueString(A[0]); {$R+} WriteLn(A[0] + Mutate + '?');
  A[1] := 'next'; I := 0; WriteLn(A[I] + Shift);
  I := 0; J := 0;
  try A[I] := A[I] + Beyond + A[0][8 div J] except on E:EDivByZero do WriteLn('rhs') end;
  B[I in [1, 3]] := B[I in [1, 3]] + 'x';
  B[I in [1, 3]] := B[I in [1, 3]] + 'y' + B[True];
  WriteLn(B[True], Length(B[False]))
end.
"""
    check(compiler, work, source, "abc!?\nabc!?\nnext!\nrhs\nxyx0\n")


def test_deep_expressions(compiler, work):
    # Visiting an operand twice at every level would never finish.
    depth = 60
    index = "K[Byte(" * depth + "K[1]" + ")]" * depth
    source = f"""
program Deep;
{{$mode delphi}}
type THop = class N: Integer; function Hop(A, B: Integer): THop; end;
var K: AnsiString; A: array[0..255] of AnsiString;
function THop.Hop(A, B: Integer): THop; begin N := N * 3 mod 1001 + A - B; Result := Self end;
function Make(O: THop): IInterface; begin WriteLn(O.N); Result := nil end;
procedure Work;
var I: IInterface; O: THop; S: AnsiString;
begin
  O := THop.Create; O.N := 1;
  I := Make(O{".Hop(2, 1)" * depth});
  S := {"'(' + " * depth}S; WriteLn(Length(S));
  O.Free
end;
begin
  K := #1; Work;
  A[Byte({index})] := A[Byte({index})] + '!';
  WriteLn(A[1])
end.
"""
    n = 1
    for _ in range(depth): n = n * 3 % 1001 + 1
    check(compiler, work, source, f"{n}\n{depth}\n!\n")


def test_inline_order_across_builds(compiler, work):
    # A saved inline result changes Delphi order. That can depend on where its
    # body is, but not on declarations or on what was compiled before.
    header = "unit U;\n{$mode delphi}{$delphiorder on}{$inline on}\ninterface\n"
    smaller, outer = "function Smaller(X, Y: Integer): Integer; inline;\n", "function Outer: Integer;\n"
    helpers = """implementation
var Steps, Count: Integer;
function ReadNext(Id: Integer): Integer;
begin Steps := 10 * Steps + Id; Inc(Count); Result := Count end;
function Show(X, Y: Integer): Integer; cdecl;
begin Result := Steps * 100 + 10 * X + Y end;
"""
    bodies = {
        smaller: smaller + "begin if X < Y then Result := X else Result := Y end;\n",
        outer: outer + "begin Result := Show(ReadNext(1), Smaller(ReadNext(2), ReadNext(3))) end;\n",
    }
    for declared in ((smaller, outer), (outer, smaller)):
        for defined, expected in (((smaller, outer), "12312"), ((outer, smaller), "32131")):
            unit = header + "".join(declared) + helpers + "".join(bodies[x] for x in defined) + "end.\n"
            for before in ("", "WriteLn(Smaller(2, 1)); "):
                for flags in ((), ("--separate",)):
                    check(compiler, work, "program Main;\n{$mode delphi}{$delphiorder on}{$inline on}\nuses U;\n"
                          "begin " + before + "WriteLn(Outer) end.\n", ("1\n" if before else "") + expected + "\n",
                          files={"U.pas": unit}, flags=flags)


def test_conversion_effects(compiler, work):
    # A delegated interface cast calls the getter. When two checks fail,
    # the argument order determines which exception reaches the handler.
    source = """
program Effects;
{$mode delphi}{$delphiorder on}{$Q+}{$R+}
uses SysUtils;
type
  ITalk = interface ['{0B0A3A38-7A52-4B0F-9C57-3E8C1D1B7A01}'] procedure Talk; end;
  TVoice = class(TInterfacedObject, ITalk)
    function Voice: ITalk;
    property AsTalk: ITalk read Voice implements ITalk;
  end;
var G: Integer; O: TVoice; S: AnsiString;
function TVoice.Voice: ITalk; begin S := 'changed'; G := 9; Result := nil end;
procedure See(V: Integer; const T: ITalk); cdecl; begin WriteLn(V, ' ', G) end;
procedure Two(X, Y: Int64); cdecl; begin WriteLn(X, ' ', Y) end;
procedure Raise2(I: Int64; N: Integer);
var A: array[0..1] of Byte;
begin
  A[1] := 1;
  try Two(Abs(I), A[N]) except on E: Exception do WriteLn(E.ClassName) end;
  try Two(A[N], Abs(I)) except on E: Exception do WriteLn(E.ClassName) end
end;
begin
  O := TVoice.Create; G := 1; See(G, O);
  S := 'abc'; UniqueString(S);
  WriteLn(S + AnsiChar(33 + Ord(ITalk(O) <> nil)) + '?');
  Raise2(Low(Int64), 3); Raise2(-5, 1);
  O.Free
end.
"""
    check(compiler, work, source, "9 9\nabc!?\nERangeError\nEIntOverflow\n5 1\n1 5\n")


def test_assignment_target_order(compiler, work):
    # The right side changes the index of the target. The generated C++ relies
    # on operator= evaluating its right operand first.
    check(compiler, work, """
program Target;
{$mode objfpc}{$H+}
type
  TNames = array of string;
  TRow = record S: string end;
var
  I: Integer;
  Names: array[0..2] of TNames;
  Texts: array[0..2] of string;
function Next(const S: string): TRow;
begin Inc(I); Result.S := S end;
begin
  Names[I] := TNames.Create(Next('a').S, Next('b').S);
  WriteLn(Length(Names[0]), Length(Names[1]), Length(Names[2]));
  I := 0;
  Texts[I] := Next('c').S;
  WriteLn('[', Texts[0], '][', Texts[1], ']')
end.
""", "002\n[][c]\n")


def test_array_element_conversions(compiler, work):
    # The rightmost argument runs first. Even a list of literals can call
    # a conversion operator when bound to an array parameter.
    check(compiler, work, """
program Elements;
{$mode delphi}{$delphiorder on}
type
  TItem = record
    N: Integer;
    class operator Implicit(X: Integer): TItem;
  end;
  TItems = array of TItem;
var G: Integer; A, B: TItems;
class operator TItem.Implicit(X: Integer): TItem;
begin G := G * 10 + X; A := nil; Result.N := X end;
procedure OpenItems(X: Integer; const V: array of TItem); cdecl;
begin WriteLn(X, ' ', G, ' ', V[0].N) end;
procedure DynamicItems(X: Integer; const V: TItems); cdecl;
begin WriteLn(X, ' ', G, ' ', V[0].N) end;
begin
  G := 1; OpenItems(G, [2]);
  G := 3; DynamicItems(G, [4]);
  {$delphiorder off}
  A := [5]; B := A + [6]; WriteLn(Length(B), ' ', B[0].N);
  A := [7]; B := Concat(A, [8]); WriteLn(Length(B), ' ', B[0].N)
end.
""", "12 12 2\n34 34 4\n1 6\n1 8\n")


def test_interface_argument_conversions(compiler, work):
    # An interface upcast reuses the handle. A Variant takes a reference
    # and can call _AddRef before the next argument reads G.
    check(compiler, work, """
program InterfaceArgs;
{$mode delphi}{$delphiorder on}
uses SysUtils, Variants;
type
  IChild = interface ['{0B0A3A38-7A52-4B0F-9C57-3E8C1D1B7AAA}'] end;
  TObj = class(TObject, IInterface, IChild)
    function QueryInterface(constref IID: TGUID; out Obj): LongInt; cdecl;
    function _AddRef: LongInt; cdecl;
    function _Release: LongInt; cdecl;
  end;
var G: Integer; O: TObj; I: IChild; J: IInterface;
function TObj.QueryInterface(constref IID: TGUID; out Obj): LongInt; cdecl;
begin if GetInterface(IID, Obj) then Result := S_OK else Result := E_NOINTERFACE end;
function TObj._AddRef: LongInt; cdecl;
begin G := 9; Result := -1 end;
function TObj._Release: LongInt; cdecl;
begin Result := -1 end;
procedure See(X: Integer; const V: IInterface); cdecl;
begin WriteLn(X, ' ', G) end;
procedure SeeVariant(X: Integer; const V: Variant); cdecl;
begin WriteLn(X, ' ', G) end;
begin
  O := TObj.Create; I := O; J := O;
  G := 1; See(G, I);
  G := 1; See(G, IInterface(I));
  G := 1; SeeVariant(G, I);
  G := 1; SeeVariant(G, J);
  I := nil; J := nil; O.Free
end.
""", "1 1\n1 1\n9 9\n9 9\n")
