from pascal.support import check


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
