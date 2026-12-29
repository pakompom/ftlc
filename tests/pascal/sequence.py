from pascal.support import check, reject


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
