unit URIParser;
interface
function FilenameToURI(const Filename: string; Encode: Boolean = True): string;
implementation
function IsLetter(B: Byte): Boolean;
begin
  Result := ((B >= 65) and (B <= 90)) or ((B >= 97) and (B <= 122))
end;

function FilenameToURI(const Filename: string; Encode: Boolean): string;
const
  Hex = '0123456789ABCDEF';
  PathSymbols = '-._~!$&''()*+,;=:@/';
var
  I, N: SizeInt;
  C: AnsiChar;
  B: Byte;
begin
  Result := 'file:';
  if Filename = '' then Exit;
  if Filename[1] = DirectorySeparator then Result := 'file://'
  else if (Length(Filename) > 2) and (Filename[2] = ':') and IsLetter(Byte(Filename[1])) then
    Result := 'file:///';

  // Escape UTF-8 bytes independently. Do not convert the path to UTF-16
  // or treat '#' and '?' in a local filename as URI delimiters.
  N := Length(Result);
  SetLength(Result, N + 3 * Length(Filename));
  for I := 1 to Length(Filename) do
  begin
    C := Filename[I];
    if C = DirectorySeparator then C := '/';
    B := Byte(C);
    if not Encode or IsLetter(B) or ((B >= 48) and (B <= 57)) or (Pos(C, PathSymbols) > 0) then
    begin
      Inc(N);
      Result[N] := C
    end
    else
    begin
      Result[N + 1] := '%';
      Result[N + 2] := Hex[1 + (B shr 4)];
      Result[N + 3] := Hex[1 + (B and 15)];
      Inc(N, 3)
    end
  end;
  SetLength(Result, N)
end;
end.
