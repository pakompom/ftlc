unit Video;
interface
type
  TVideoMode = record
    Col, Row: Word;
    Color: Boolean
  end;
  TVideoCell = Word;
  PVideoCell = ^TVideoCell;
  TVideoBuf = array[0..32759] of TVideoCell;
  PVideoBuf = ^TVideoBuf;
const
  Black = 0; Blue = 1; Green = 2; Cyan = 3;
  Red = 4; Magenta = 5; Brown = 6; LightGray = 7;
  DarkGray = 8; LightBlue = 9; LightGreen = 10; LightCyan = 11;
  LightRed = 12; LightMagenta = 13; Yellow = 14; White = 15;
  Blink = 128;
  crHidden = 0; crUnderLine = 1; crBlock = 2; crHalfBlock = 3;
var
  ScreenWidth, ScreenHeight, CursorX, CursorY: Word;
  VideoBuf, OldVideoBuf: PVideoBuf;
  VideoBufSize: LongInt;
procedure InitVideo;
procedure DoneVideo;
procedure GetVideoMode(var Mode: TVideoMode);
function SetVideoMode(const Mode: TVideoMode): Boolean;
procedure SetCursorPos(NewCursorX, NewCursorY: Word);
procedure SetCursorType(NewType: Word);
function GetCursorType: Word;
procedure UpdateScreen(Force: Boolean);
implementation
uses AnsiConsole;
var
  Shape: Word;

procedure GetVideoMode(var Mode: TVideoMode);
begin
  Mode.Col := ScreenWidth;
  Mode.Row := ScreenHeight;
  Mode.Color := True
end;
function SetVideoMode(const Mode: TVideoMode): Boolean;
begin
  { The terminal controls the dimensions. }
  Result := Mode.Color and (Mode.Col = ScreenWidth) and (Mode.Row = ScreenHeight)
end;
procedure SetCursorPos(NewCursorX, NewCursorY: Word);
begin
  CursorX := NewCursorX;
  CursorY := NewCursorY;
  if Terminal then Write(StdOut, #27'[', CursorY + 1, ';', CursorX + 1, 'H')
end;
procedure SetCursorType(NewType: Word);
begin
  Shape := NewType;
  if Terminal then
    case Shape of
      crHidden: Write(StdOut, #27'[?25l');
      crBlock: Write(StdOut, #27'[?25h'#27'[2 q');
      else Write(StdOut, #27'[?25h'#27'[4 q')
    end
end;
function GetCursorType: Word;
begin Result := Shape end;

procedure InitVideo;
var W, H, I: Integer;
begin
  if VideoBuf <> nil then Exit;
  W := 80;
  H := 25;
  if Terminal then TerminalSize(W, H);
  if SizeInt(W) * H > High(LongInt) div SizeOf(TVideoCell) then Exit;
  ScreenWidth := W;
  ScreenHeight := H;
  VideoBufSize := W * H * SizeOf(TVideoCell);
  GetMem(VideoBuf, VideoBufSize);
  GetMem(OldVideoBuf, VideoBufSize);
  for I := 0 to W*H - 1 do VideoBuf^[I] := $0720;
  Move(VideoBuf^, OldVideoBuf^, VideoBufSize);
  if Terminal then Write(StdOut, #27'[?1049h'#27'[2J');
  SetCursorType(crUnderLine);
  SetCursorPos(0,0)
end;
procedure DoneVideo;
begin
  if VideoBuf = nil then Exit;
  ApplyAttr(7);
  SetCursorType(crUnderLine);
  if Terminal then Write(StdOut, #27'[?1049l');
  FreeMem(OldVideoBuf);
  FreeMem(VideoBuf);
  OldVideoBuf := nil;
  VideoBuf := nil;
  VideoBufSize := 0
end;


{ A video cell contains a PC display glyph, including in the byte ranges
  that would control the terminal if sent as raw characters. }
function Glyph(C: Byte): WideChar;
const
  Control: array[0..31] of Word = (
    $0020,$263A,$263B,$2665,$2666,$2663,$2660,$2022,$25D8,$25CB,
    $25D9,$2642,$2640,$266A,$266B,$263C,$25BA,$25C4,$2195,$203C,
    $00B6,$00A7,$25AC,$21A8,$2191,$2193,$2192,$2190,$221F,$2194,
    $25B2,$25BC);
  Extended: array[127..255] of Word = (
    $2302,$00C7,$00FC,$00E9,$00E2,$00E4,$00E0,$00E5,$00E7,$00EA,
    $00EB,$00E8,$00EF,$00EE,$00EC,$00C4,$00C5,$00C9,$00E6,$00C6,
    $00F4,$00F6,$00F2,$00FB,$00F9,$00FF,$00D6,$00DC,$00A2,$00A3,
    $00A5,$20A7,$0192,$00E1,$00ED,$00F3,$00FA,$00F1,$00D1,$00AA,
    $00BA,$00BF,$2310,$00AC,$00BD,$00BC,$00A1,$00AB,$00BB,$2591,
    $2592,$2593,$2502,$2524,$2561,$2562,$2556,$2555,$2563,$2551,
    $2557,$255D,$255C,$255B,$2510,$2514,$2534,$252C,$251C,$2500,
    $253C,$255E,$255F,$255A,$2554,$2569,$2566,$2560,$2550,$256C,
    $2567,$2568,$2564,$2565,$2559,$2558,$2552,$2553,$256B,$256A,
    $2518,$250C,$2588,$2584,$258C,$2590,$2580,$03B1,$00DF,$0393,
    $03C0,$03A3,$03C3,$00B5,$03C4,$03A6,$0398,$03A9,$03B4,$221E,
    $03C6,$03B5,$2229,$2261,$00B1,$2265,$2264,$2320,$2321,$00F7,
    $2248,$00B0,$2219,$00B7,$221A,$207F,$00B2,$25A0,$00A0);
begin
  case C of
    0..31: Result := WideChar(Control[C]);
    127..255: Result := WideChar(Extended[C]);
    else Result := WideChar(C)
  end
end;

procedure UpdateScreen(Force: Boolean);
var
  Y, I, J, First, Limit: Integer;
  Run: UnicodeString;
  Attr: Byte;
  Changed: Boolean;
begin
  if VideoBuf = nil then Exit;
  for Y := 0 to ScreenHeight-1 do begin
    I := Y * ScreenWidth;
    Limit := I + ScreenWidth;
    Changed := False;
    while I < Limit do begin
      if not Force and (VideoBuf^[I] = OldVideoBuf^[I]) then begin Inc(I); Continue end;
      Changed := True;
      First := I;
      Attr := VideoBuf^[I] shr 8;
      repeat
        OldVideoBuf^[I] := VideoBuf^[I];
        Inc(I)
      until (I = Limit) or (VideoBuf^[I] shr 8 <> Attr)
            or (not Force and (VideoBuf^[I] = OldVideoBuf^[I]));
      if Terminal then Write(StdOut, #27'[', Y+1, ';', First mod ScreenWidth + 1, 'H');
      ApplyAttr(Attr);
      SetLength(Run, I-First);
      for J := First to I-1 do Run[J-First+1] := Glyph(Byte(VideoBuf^[J]));
      Write(StdOut, UTF8Encode(Run))
    end;
    if Changed and not Terminal then WriteLn(StdOut)
  end;
  if Terminal then SetCursorPos(CursorX,CursorY)
end;
finalization
  DoneVideo
end.
