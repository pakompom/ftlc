unit Strings;
{ Null-terminated strings. }
interface
function StrLen(P: PAnsiChar): SizeInt;
function StrEnd(P: PAnsiChar): PAnsiChar;
function StrCopy(Dest, Source: PAnsiChar): PAnsiChar;
function StrECopy(Dest, Source: PAnsiChar): PAnsiChar;
function StrLCopy(Dest, Source: PAnsiChar; MaxLen: SizeInt): PAnsiChar;
function StrMove(Dest, Source: PAnsiChar; Count: SizeInt): PAnsiChar;
function StrCat(Dest, Source: PAnsiChar): PAnsiChar;
function StrLCat(Dest, Source: PAnsiChar; MaxLen: SizeInt): PAnsiChar;
function StrComp(A, B: PAnsiChar): SizeInt;
function StrIComp(A, B: PAnsiChar): SizeInt;
function StrLComp(A, B: PAnsiChar; MaxLen: SizeInt): SizeInt;
function StrLIComp(A, B: PAnsiChar; MaxLen: SizeInt): SizeInt;
function StrScan(P: PAnsiChar; C: AnsiChar): PAnsiChar;
function StrRScan(P: PAnsiChar; C: AnsiChar): PAnsiChar;
function StrIScan(P: PAnsiChar; C: AnsiChar): PAnsiChar;
function StrPos(P, Part: PAnsiChar): PAnsiChar;
function StrIPos(P, Part: PAnsiChar): PAnsiChar;
function StrUpper(P: PAnsiChar): PAnsiChar;
function StrLower(P: PAnsiChar): PAnsiChar;
function StrPas(P: PAnsiChar): ShortString;
function StrPCopy(Dest: PAnsiChar; const Source: ShortString): PAnsiChar;
function StrNew(P: PAnsiChar): PAnsiChar;
function StrAlloc(Size: LongInt): PAnsiChar;
procedure StrDispose(P: PAnsiChar);
implementation
function StrLen(P: PAnsiChar): SizeInt;
begin Result := System.StrLen(P) end;
function StrEnd(P: PAnsiChar): PAnsiChar;
begin Result := P + System.StrLen(P) end;
function StrMove(Dest, Source: PAnsiChar; Count: SizeInt): PAnsiChar;
begin
  Move(Source^, Dest^, Count);
  Result := Dest
end;
function StrCopy(Dest, Source: PAnsiChar): PAnsiChar;
begin Result := StrMove(Dest, Source, System.StrLen(Source) + 1) end;
function StrECopy(Dest, Source: PAnsiChar): PAnsiChar;
begin Result := StrCopy(Dest, Source) + System.StrLen(Source) end;
function StrLCopy(Dest, Source: PAnsiChar; MaxLen: SizeInt): PAnsiChar;
var Count: SizeInt;
begin
  Count := 0;
  while (Count < MaxLen) and (Source[Count] <> #0) do Inc(Count);
  Result := StrMove(Dest, Source, Count);
  Dest[Count] := #0
end;
function StrCat(Dest, Source: PAnsiChar): PAnsiChar;
begin
  StrCopy(StrEnd(Dest), Source);
  Result := Dest
end;
function StrLCat(Dest, Source: PAnsiChar; MaxLen: SizeInt): PAnsiChar;
var Count: SizeInt;
begin
  Count := System.StrLen(Dest);
  if MaxLen > Count then StrLCopy(Dest + Count, Source, MaxLen - Count);
  Result := Dest
end;
function StrLComp(A, B: PAnsiChar; MaxLen: SizeInt): SizeInt;
var I: SizeInt;
begin
  for I := 0 to MaxLen - 1 do begin
    Result := Ord(A[I]) - Ord(B[I]);
    if (Result <> 0) or (A[I] = #0) then Exit
  end;
  Result := 0
end;
function StrComp(A, B: PAnsiChar): SizeInt;
begin Result := StrLComp(A, B, High(SizeInt)) end;
function StrLIComp(A, B: PAnsiChar; MaxLen: SizeInt): SizeInt;
var I: SizeInt;
begin
  for I := 0 to MaxLen - 1 do begin
    Result := Ord(UpCase(A[I])) - Ord(UpCase(B[I]));
    if (Result <> 0) or (A[I] = #0) then Exit
  end;
  Result := 0
end;
function StrIComp(A, B: PAnsiChar): SizeInt;
begin Result := StrLIComp(A, B, High(SizeInt)) end;
function StrScan(P: PAnsiChar; C: AnsiChar): PAnsiChar;
begin
  while (P^ <> C) and (P^ <> #0) do Inc(P);
  if P^ = C then Result := P else Result := nil
end;
function StrIScan(P: PAnsiChar; C: AnsiChar): PAnsiChar;
begin
  C := UpCase(C);
  while (UpCase(P^) <> C) and (P^ <> #0) do Inc(P);
  if UpCase(P^) = C then Result := P else Result := nil
end;
function StrRScan(P: PAnsiChar; C: AnsiChar): PAnsiChar;
var I: SizeInt;
begin
  for I := System.StrLen(P) downto 0 do
    if P[I] = C then Exit(P + I);
  Result := nil
end;
function StrPos(P, Part: PAnsiChar): PAnsiChar;
var Count: SizeInt;
begin
  Count := System.StrLen(Part);
  if (P <> nil) and (Count > 0) then begin
    P := StrScan(P, Part^);
    while P <> nil do begin
      if StrLComp(P, Part, Count) = 0 then Exit(P);
      P := StrScan(P + 1, Part^)
    end
  end;
  Result := nil
end;
function StrIPos(P, Part: PAnsiChar): PAnsiChar;
var Count: SizeInt;
begin
  Count := System.StrLen(Part);
  if (P <> nil) and (Count > 0) then
    while P^ <> #0 do begin
      if StrLIComp(P, Part, Count) = 0 then Exit(P);
      Inc(P)
    end;
  Result := nil
end;
function StrUpper(P: PAnsiChar): PAnsiChar;
begin
  Result := P;
  while P^ <> #0 do begin P^ := UpCase(P^); Inc(P) end
end;
function StrLower(P: PAnsiChar): PAnsiChar;
begin
  Result := P;
  while P^ <> #0 do begin P^ := LowerCase(P^); Inc(P) end
end;
function StrPas(P: PAnsiChar): ShortString;
begin Result := System.StrPas(P) end;
function StrPCopy(Dest: PAnsiChar; const Source: ShortString): PAnsiChar;
begin
  Result := Dest;
  if Length(Source) > 0 then Move(Source[1], Dest^, Length(Source));
  Dest[Length(Source)] := #0
end;
function StrAlloc(Size: LongInt): PAnsiChar;
begin GetMem(Result, Size) end;
function StrNew(P: PAnsiChar): PAnsiChar;
begin
  Result := nil;
  if (P = nil) or (P^ = #0) then Exit;
  Result := StrCopy(StrAlloc(System.StrLen(P) + 1), P)
end;
procedure StrDispose(P: PAnsiChar);
begin if P <> nil then FreeMem(P) end;
end.
