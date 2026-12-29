unit Strings;
interface
function StrEnd(P: PAnsiChar): PAnsiChar;
function StrCopy(Dest, Source: PAnsiChar): PAnsiChar;
implementation
function StrEnd(P: PAnsiChar): PAnsiChar;
begin Result := P + StrLen(P) end;
function StrCopy(Dest, Source: PAnsiChar): PAnsiChar;
begin
  Move(Source^, Dest^, StrLen(Source) + 1);
  Result := Dest
end;
end.
