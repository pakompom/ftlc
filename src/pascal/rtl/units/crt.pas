unit Crt;
interface
const
  Black = 0; Blue = 1; Green = 2; Cyan = 3;
  Red = 4; Magenta = 5; Brown = 6; LightGray = 7;
  DarkGray = 8; LightBlue = 9; LightGreen = 10; LightCyan = 11;
  LightRed = 12; LightMagenta = 13; Yellow = 14; White = 15;
  Blink = 128;
type
  TCrtCoord = 1..255;
var
  TextAttr: Byte = LightGray;
  ScreenWidth: Integer = 80;
  ScreenHeight: Integer = 25;
  WindMin, WindMax: Word;
  WindMinX, WindMaxX, WindMinY, WindMaxY: Cardinal;
procedure TextColor(Color: Byte);
procedure TextBackground(Color: Byte);
procedure HighVideo;
procedure LowVideo;
procedure NormVideo;
procedure Delay(MS: Word);
procedure Window(X1,Y1,X2,Y2: Byte);
procedure GotoXY(X,Y: TCrtCoord);
function WhereX: TCrtCoord;
function WhereY: TCrtCoord;
procedure ClrScr;
procedure ClrEol;
procedure CursorOn;
procedure CursorOff;
function KeyPressed: Boolean;
function ReadKey: AnsiChar;
implementation
uses SysUtils, BaseUnix, Keyboard;
function IsATty(Fd: Integer): Integer; cdecl; external name 'isatty';
procedure TerminalSize(var Width, Height: Integer); external name 'ps_tty_size';
type
  TCell = record
    C: Char;
    Attr: Byte;
  end;
  TDrain = procedure(var F: TextRec);
var
  Terminal, CursorHidden: Boolean;
  SavedWrite: TDrain;
  Column, Row, Width, Height: Integer;
  CurrentAttr: Byte = LightGray;
  Cells: array of TCell;
  NextScan: Byte;

procedure ApplyAttr(Attr: Byte);
const
  { DOS numbers colors BGR, ANSI numbers them RGB. }
  Digit: array[0..7] of Char = ('0','4','2','6','1','5','3','7');
begin
  if not Terminal or (CurrentAttr = Attr) then Exit;
  CurrentAttr := Attr;
  if Attr = LightGray then begin Write(StdOut, #27'[0m'); Exit end;
  Write(StdOut, #27'[0');
  if Attr and 8 <> 0 then Write(StdOut, ';1');
  if Attr and Blink <> 0 then Write(StdOut, ';5');
  Write(StdOut, ';3', Digit[Attr and 7], ';4', Digit[(Attr shr 4) and 7], 'm')
end;
procedure TextColor(Color: Byte);
begin TextAttr := (TextAttr and $70) or (Color and $8F) end;
procedure TextBackground(Color: Byte);
begin TextAttr := (TextAttr and $8F) or ((Color and 7) shl 4) end;
procedure HighVideo;
begin TextAttr := TextAttr or 8 end;
procedure LowVideo;
begin TextAttr := TextAttr and $F7 end;
procedure NormVideo;
begin TextAttr := LightGray end;
procedure Delay(MS: Word);
begin Sleep(MS) end;

function KeyPressed: Boolean;
begin
  InitKeyboard;
  Result := (NextScan <> 0) or (PollKeyEvent <> 0)
end;
function ReadKey: AnsiChar;
var K: TKeyEvent;
begin
  if NextScan <> 0 then begin
    Result := Chr(NextScan);
    NextScan := 0;
    Exit
  end;
  InitKeyboard;
  K := GetKeyEvent;
  Result := AnsiChar(K);
  if Result = #0 then NextScan := Byte(K shr 8)
end;
procedure CursorOn;
begin
  CursorHidden := False;
  if Terminal then Write(StdOut, #27'[?25h')
end;
procedure CursorOff;
begin
  CursorHidden := True;
  if Terminal then Write(StdOut, #27'[?25l')
end;

procedure MoveCursor(X,Y: Integer);
begin
  if not Terminal then Exit;
  if Length(Cells) = 0 then SetLength(Cells, SizeInt(ScreenWidth) * ScreenHeight);
  Write(StdOut, #27'[', WindMinY + Y - 1, ';', WindMinX + X - 1, 'H')
end;
procedure GotoXY(X,Y: TCrtCoord);
begin
  if (X < 1) or (X > Width) or (Y < 1) or (Y > Height) then Exit;
  Column := X;
  Row := Y;
  MoveCursor(Column, Row)
end;
function WhereX: TCrtCoord;
begin Result := Column end;
function WhereY: TCrtCoord;
begin Result := Row end;
procedure SetWindow(X1,Y1,X2,Y2: Integer);
begin
  WindMinX := X1; WindMinY := Y1;
  WindMaxX := X2; WindMaxY := Y2;
  WindMin := Word((X1 - 1) or ((Y1 - 1) shl 8));
  WindMax := Word((X2 - 1) or ((Y2 - 1) shl 8));
  Width := X2 - X1 + 1;
  Height := Y2 - Y1 + 1;
  Column := 1;
  Row := 1
end;
procedure Window(X1,Y1,X2,Y2: Byte);
begin
  if (X1 = 0) or (Y1 = 0) or (X2 > ScreenWidth) or (Y2 > ScreenHeight)
     or (X2 < X1) or (Y2 < Y1) then Exit;
  SetWindow(X1,Y1,X2,Y2);
  MoveCursor(1,1)
end;
function CellIndex(X,Y: Integer): Integer;
begin Result := (Y + WindMinY - 2) * ScreenWidth + X + WindMinX - 2 end;

procedure ClearLine(X,Y: Integer);
var I: Integer;
begin
  ApplyAttr(TextAttr);
  MoveCursor(X,Y);
  Write(StdOut, #27'[', Width-X+1, 'X');
  for I := CellIndex(X,Y) to CellIndex(Width,Y) do begin
    Cells[I].C := ' ';
    Cells[I].Attr := TextAttr
  end
end;
procedure ClrEol;
begin if Terminal then ClearLine(Column, Row) end;
procedure ClrScr;
var I: Integer;
begin
  if Terminal then
    for I := 1 to Height do ClearLine(1,I);
  GotoXY(1,1)
end;

{ A terminal scroll moves entire rows. Redraw narrow windows from the
  saved cells to keep the text on either side of the window intact. }
procedure Scroll;
var X, Y, I: Integer;
begin
  for Y := 1 to Height-1 do begin
    I := CellIndex(1,Y);
    Move(Cells[I+ScreenWidth], Cells[I], Width*SizeOf(TCell));
    if Width = ScreenWidth then Continue;
    MoveCursor(1,Y);
    for X := 1 to Width do begin
      ApplyAttr(Cells[I].Attr);
      if Cells[I].C = #0 then Write(StdOut,' ') else Write(StdOut,Cells[I].C);
      Inc(I)
    end
  end;
  if Width = ScreenWidth then Write(StdOut, #27'[',WindMinY,';',WindMaxY,'r'#27'[S'#27'[r');
  ClearLine(1,Height)
end;
procedure SendRun(var F: TextRec; Start, Count: SizeInt);
begin
  if (Count > 0) and (FpWrite(F.Handle, PChar(F.BufPtr)[Start], Count) <> Count) then InOutRes := 101
end;
procedure ScreenWrite(var F: TextRec);
var I, Start, J: SizeInt; C: Char; Screen, Control: Boolean;
begin
  if F.BufPos = 0 then Exit;
  { Until a cursor operation, leave normal console scrolling to the terminal. }
  Screen := Length(Cells) <> 0;
  ApplyAttr(TextAttr);
  Start := 0;
  for I := 0 to F.BufPos-1 do begin
    C := PChar(F.BufPtr)[I];
    Control := C in [#8,#10,#13];
    if not Control then begin
      if Screen then begin
        J := CellIndex(Column, Row);
        Cells[J].C := C;
        Cells[J].Attr := TextAttr
      end;
      if Column < Width then begin Inc(Column); Continue end
    end;
    if Screen then begin
      SendRun(F, Start, I - Start + Ord(not Control));
      Start := I+1
    end;
    if C = #8 then begin
      if Column > 1 then Dec(Column)
    end else begin
      Column := 1;
      if C <> #13 then begin
        if Row < Height then Inc(Row)
        else if Screen then Scroll
      end
    end;
    if Screen then MoveCursor(Column,Row)
  end;
  if Screen then begin
    SendRun(F, Start, F.BufPos - Start);
    F.BufPos := 0
  end else SavedWrite(F)
end;
initialization
  Terminal := IsATty(1) = 1;
  if Terminal then TerminalSize(ScreenWidth, ScreenHeight);
  SetWindow(1,1,ScreenWidth,ScreenHeight);
  SavedWrite := TDrain(TextRec(Output).InOutFunc);
  TextRec(Output).InOutFunc := @ScreenWrite;
  TextRec(Output).FlushFunc := @ScreenWrite
finalization
  if CursorHidden then CursorOn;
  ApplyAttr(LightGray)
end.
