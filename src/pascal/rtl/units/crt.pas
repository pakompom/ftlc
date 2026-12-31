unit Crt;
interface
const
  Black = 0; Blue = 1; Green = 2; Cyan = 3;
  Red = 4; Magenta = 5; Brown = 6; LightGray = 7;
  DarkGray = 8; LightBlue = 9; LightGreen = 10; LightCyan = 11;
  LightRed = 12; LightMagenta = 13; Yellow = 14; White = 15;
  Blink = 128;
var
  TextAttr: Byte = LightGray;
procedure TextColor(Color: Byte);
procedure TextBackground(Color: Byte);
procedure HighVideo;
procedure LowVideo;
procedure NormVideo;
procedure Delay(MS: Word);
implementation
uses SysUtils;
function IsATty(Fd: Integer): Integer; cdecl; external name 'isatty';
var Terminal: Boolean;

procedure SetAttr(Attr: Byte);
const
  { DOS numbers colors BGR, ANSI numbers them RGB. }
  Digit: array[0..7] of Char = ('0','4','2','6','1','5','3','7');
begin
  if TextAttr = Attr then Exit;
  TextAttr := Attr;
  if not Terminal then Exit;
  Write(#27'[0');
  if Attr and 8 <> 0 then Write(';1');
  if Attr and Blink <> 0 then Write(';5');
  Write(';3', Digit[Attr and 7], ';4', Digit[(Attr shr 4) and 7], 'm')
end;
procedure TextColor(Color: Byte);
begin SetAttr((TextAttr and $70) or (Color and $8F)) end;
procedure TextBackground(Color: Byte);
begin SetAttr((TextAttr and $8F) or ((Color and 7) shl 4)) end;
procedure HighVideo;
begin SetAttr(TextAttr or 8) end;
procedure LowVideo;
begin SetAttr(TextAttr and $F7) end;
procedure NormVideo;
begin SetAttr(LightGray) end;
procedure Delay(MS: Word);
begin Sleep(MS) end;
initialization
  Terminal := IsATty(1) = 1
finalization
  if Terminal and (TextAttr <> LightGray) then Write(#27'[0m')
end.
