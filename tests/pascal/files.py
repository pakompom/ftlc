from pascal.support import check


def test_output_driver(compiler, work):
    check(compiler, work, """
program Redirect;
{$mode objfpc}{$H+}
uses SysUtils;
procedure Open(var F: TTextRec);
begin F.UserData[1] := 0 end;
procedure Drain(var F: TTextRec);
var I: Integer;
begin
  if F.BufPos = 0 then Exit;
  Inc(F.UserData[1]);
  Write(StdOut, F.UserData[1], ':');
  for I := 0 to F.BufPos-1 do Write(StdOut, F.BufPtr^[I]);
  F.BufPos := 0
end;
procedure Fail(var F: TTextRec);
begin InOutRes := 101 end;
var Code: Word;
begin
  with TextRec(Output) do begin
    Mode := fmClosed;
    OpenFunc := @Open;
    InOutFunc := @Drain;
    FlushFunc := @Drain;
    CloseFunc := nil;
    Name[0] := #0
  end;
  Rewrite(Output);
  Write('a', 'b');
  WriteLn(3:4);
  TextRec(Output).FlushFunc := @Fail;
  {$I-}Write('!');{$I+}
  Code := IOResult;
  WriteLn(StdOut,Code);
  Flush(Output);
  WriteLn(StdOut)
end.
""", "1:ab2:   3\n101\n3:!\n")


def test_text_driver(compiler, work):
    # The CR/LF pair straddles a refill boundary. Flush and Close call InOut,
    # whereas each Write and WriteLn ends with a call to FlushFunc.
    source = """
program Driver;
{$mode objfpc}{$H+}
var Calls, Data, S: AnsiString; F: Text; N: Integer; Storage: array[0..2] of Char;
procedure Open(var T: TextRec);
begin
  if T.Mode=fmInput then Calls := Calls + 'r' else Calls := Calls + 'w';
  T.UserData[1] := 0
end;
procedure InOut(var T: TextRec);
var I: Integer;
begin
  if T.Mode=fmInput then begin
    T.BufPos := 0;
    T.BufEnd := 0;
    while (T.UserData[1]<Length(Data)) and (T.BufEnd<T.BufSize) do begin
      Inc(T.UserData[1]);
      T.BufPtr^[T.BufEnd] := Data[T.UserData[1]];
      Inc(T.BufEnd)
    end
  end else begin
    Calls := Calls + 'o';
    for I := 0 to T.BufPos-1 do Data := Data + T.BufPtr^[I];
    T.BufPos := 0
  end
end;
function Finish(var T: TextRec): Integer;
begin Calls := Calls + '!'; Result := 0 end;
procedure Done(var T: TextRec);
begin Calls := Calls + 'c' end;
begin
  Assign(F,'');
  with TextRec(F) do begin
    OpenFunc := @Open;
    InOutFunc := @InOut;
    FlushFunc := @Finish;
    CloseFunc := @Done;
    LineEnd := #13#10
  end;
  SetTextBuf(F,Storage);
  Rewrite(F);
  Write(F,17,' x');
  WriteLn(F,'yz');
  Flush(F);
  WriteLn(F,'z');
  Close(F);
  SetTextBuf(F,Storage,2);
  Reset(F);
  ReadLn(F,N,S);
  WriteLn(N,':',S,':',Eof(F));
  ReadLn(F,S);
  WriteLn(S,':',Eof(F));
  Close(F);
  WriteLn(Calls)
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "17: xyz:FALSE\nz:TRUE\nwo!o!o!ocrc\n", flags=flags)
