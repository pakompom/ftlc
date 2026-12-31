unit AnsiConsole;
interface
var
  Terminal: Boolean;
procedure TerminalSize(var Width, Height: Integer);
procedure ApplyAttr(Attr: Byte);
implementation
function IsATty(Fd: Integer): Integer; cdecl; external name 'isatty';
procedure TerminalSize(var Width, Height: Integer); external name 'ps_tty_size';
var
  CurrentAttr: Byte = 7;

procedure ApplyAttr(Attr: Byte);
const
  { DOS numbers colors BGR, ANSI numbers them RGB. }
  Digit: array[0..7] of Char = ('0','4','2','6','1','5','3','7');
begin
  if not Terminal or (CurrentAttr = Attr) then Exit;
  CurrentAttr := Attr;
  if Attr = 7 then begin Write(StdOut, #27'[0m'); Exit end;
  Write(StdOut, #27'[0');
  if Attr and 8 <> 0 then Write(StdOut, ';1');
  if Attr and $80 <> 0 then Write(StdOut, ';5');
  Write(StdOut, ';3', Digit[Attr and 7], ';4', Digit[(Attr shr 4) and 7], 'm')
end;
initialization
  Terminal := IsATty(1) = 1
end.
