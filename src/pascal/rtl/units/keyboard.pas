unit Keyboard;
interface
type
  TKeyEvent = Cardinal;
  TKeyRecord = packed record
    KeyCode: Word;
    ShiftState, Flags: Byte
  end;
const
  kbASCII = 0; kbUnicode = 1; kbFnKey = 2; kbPhys = 3; kbReleased = 4;
  kbLeftShift = 1; kbRightShift = 2; kbShift = 3; kbCtrl = 4; kbAlt = 8;
  kbdF1 = $FF01; kbdF2 = $FF02; kbdF3 = $FF03; kbdF4 = $FF04;
  kbdF5 = $FF05; kbdF6 = $FF06; kbdF7 = $FF07; kbdF8 = $FF08;
  kbdF9 = $FF09; kbdF10 = $FF0A; kbdF11 = $FF0B; kbdF12 = $FF0C;
  kbdHome = $FF20; kbdUp = $FF21; kbdPgUp = $FF22; kbdLeft = $FF23;
  kbdMiddle = $FF24; kbdRight = $FF25; kbdEnd = $FF26; kbdDown = $FF27;
  kbdPgDn = $FF28; kbdInsert = $FF29; kbdDelete = $FF2A;
procedure InitKeyboard;
procedure DoneKeyboard;
function GetKeyEvent: TKeyEvent;
procedure PutKeyEvent(Key: TKeyEvent);
function PollKeyEvent: TKeyEvent;
function TranslateKeyEvent(Key: TKeyEvent): TKeyEvent;
function GetKeyEventFlags(Key: TKeyEvent): Byte;
function GetKeyEventChar(Key: TKeyEvent): AnsiChar;
function GetKeyEventCode(Key: TKeyEvent): Word;
function GetKeyEventShiftState(Key: TKeyEvent): Byte;
function IsFunctionKey(Key: TKeyEvent): Boolean;
implementation
uses SysUtils;
function SetInputMode: Pointer; external name 'ps_tty_input';
procedure RestoreInputMode(Saved: Pointer); external name 'ps_tty_restore';
function ReadByte(Timeout: Integer): Integer; external name 'ps_tty_read';

var
  Active: Boolean;
  SavedMode: Pointer;
  Pending: TKeyEvent;
  Sequence: string[16];
  Deadline: QWord;

procedure InitKeyboard;
begin
  if Active then Exit;
  SavedMode := SetInputMode;
  Active := True
end;
procedure DoneKeyboard;
begin
  if not Active then Exit;
  RestoreInputMode(SavedMode);
  SavedMode := nil;
  Active := False;
  Pending := 0;
  Sequence := ''
end;
procedure PutKeyEvent(Key: TKeyEvent);
begin Pending := Key end;
function GetKeyEventFlags(Key: TKeyEvent): Byte;
begin Result := Key shr 24 end;
function GetKeyEventChar(Key: TKeyEvent): AnsiChar;
begin
  if GetKeyEventFlags(Key) and 3 = kbASCII then Result := AnsiChar(Key)
  else Result := #0
end;
function GetKeyEventCode(Key: TKeyEvent): Word;
begin Result := Word(Key) end;
function GetKeyEventShiftState(Key: TKeyEvent): Byte;
begin Result := Byte(Key shr 16) end;
function IsFunctionKey(Key: TKeyEvent): Boolean;
begin Result := GetKeyEventFlags(Key) and 3 = kbFnKey end;

function TranslateKeyEvent(Key: TKeyEvent): TKeyEvent;
var Scan: Byte;
begin
  if GetKeyEventFlags(Key) and 3 <> kbPhys then Exit(Key);
  Result := Key and not (kbPhys shl 24);
  if Byte(Key) <> 0 then Exit;
  Scan := Byte(Key shr 8);
  case Scan of
    59..68: Result := kbdF1 + Scan - 59;
    71..73: Result := kbdHome + Scan - 71;
    75..77: Result := kbdLeft + Scan - 75;
    79..83: Result := kbdEnd + Scan - 79;
    87,88: Result := kbdF11 + Scan - 87;
    else Exit
  end;
  Result := Result or (kbFnKey shl 24) or (Key and $FCFF0000)
end;

function ScanCode(C: Char): Byte;
const
  Keys = #27'1234567890-='#8#9'QWERTYUIOP[]'#13#0'ASDFGHJKL;''`'#0'\ZXCVBNM,./'#0'*'#0' ';
begin
  if C = #0 then Exit(0);
  if C in [#1..#26] - [#8,#9,#13] then C := Chr(Ord(C) + 64);
  Result := Pos(UpCase(C), Keys)
end;

function EscapeScan: Byte;
var N: Integer;
begin
  Result := 0;
  case Sequence[Length(Sequence)] of
    'A': Result := 72;
    'B': Result := 80;
    'C': Result := 77;
    'D': Result := 75;
    'F': Result := 79;
    'H': Result := 71;
    'P'..'S': Result := 59 + Ord(Sequence[Length(Sequence)]) - Ord('P');
    '~': begin
      N := StrToIntDef(Copy(Sequence, 3, Length(Sequence)-3), 0);
      case N of
        1,7: Result := 71;
        2: Result := 82;
        3: Result := 83;
        4,8: Result := 79;
        5: Result := 73;
        6: Result := 81;
        11..15: Result := N + 48;
        17..21: Result := N + 47;
        23,24: Result := N + 64
      end
    end
  end
end;

function CharacterKey(C: Char): TKeyEvent;
begin
  if C = #127 then C := #8;
  Result := (kbPhys shl 24) or (ScanCode(C) shl 8) or Ord(C)
end;

function NextKey(Wait: Boolean): TKeyEvent;
var B, Timeout: Integer; C: Char; Scan: Byte;
begin
  if Length(Sequence) = 0 then begin
    B := ReadByte(-Ord(Wait));
    if B < 0 then Exit(0);
    if B <> 27 then Exit(CharacterKey(Chr(B)));
    Sequence := #27;
    Deadline := GetTickCount64 + 30
  end;
  { A lone Escape and a cursor key start with the same byte. Keep partial
    sequences between polls so a nonblocking check never sleeps. }
  while (Sequence[1] = #27) and (Length(Sequence) < High(Sequence)) do begin
    Timeout := Int64(Deadline) - Int64(GetTickCount64);
    if Timeout < 0 then Break;
    if not Wait then Timeout := 0;
    B := ReadByte(Timeout);
    if B < 0 then begin
      if (B = -1) and not Wait and (GetTickCount64 < Deadline) then Exit(0);
      Break
    end;
    C := Chr(B);
    Sequence := Sequence + C;
    if Length(Sequence) = 2 then begin
      if not (C in ['[','O']) then Break
    end else if C in ['@'..'~'] then begin
      Scan := EscapeScan;
      if Scan = 0 then Break;
      Sequence := '';
      Exit((kbPhys shl 24) or (Scan shl 8))
    end
  end;
  C := Sequence[1];
  Delete(Sequence, 1, 1);
  Result := CharacterKey(C)
end;
function PollKeyEvent: TKeyEvent;
begin
  if Pending = 0 then Pending := NextKey(False);
  Result := Pending
end;
function GetKeyEvent: TKeyEvent;
begin
  if Pending = 0 then Exit(NextKey(True));
  Result := Pending;
  Pending := 0
end;
finalization
  DoneKeyboard
end.
