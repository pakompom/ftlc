from pascal.support import check, reject


def test_split_character(compiler, work):
    check(compiler, work, """
program Parts;
uses SysUtils;
var S: string; A: TStringArray; I: Integer;
begin
  S := '/x/y//foo/';
  A := S.Split(DirectorySeparator);
  for I := 0 to High(A) do Write('[', A[I], ']');
  writeln;
  S := '';
  writeln(Length(S.Split(['/'])))
end.
""", "[][x][y][][foo][]\n1\n")


def test_posex(compiler, work):
    check(compiler, work, """
program Position;
uses StrUtils;
var W: WideString;
begin
  W := #$03b1#10#$03b2#10;
  writeln(PosEx(#10, W, 3), ' ', PosEx('aa', 'aaaa', 2));
  writeln(PosEx('x', 'abcx'), ' ', PosEx('', 'abc', 2), ' ', PosEx('abc', 'abc', 0))
end.
""", "4 2\n4 0 0\n")


def test_strpas(compiler, work):
    check(compiler, work, """
program CStrings;
{$mode objfpc}{$H+}
uses Strings, SysUtils;
var
  A: AnsiString;
  W: UnicodeString;
  P: PAnsiChar;
  Q: PWideChar;
  Buf: array[0..3] of Char = ('a','b',#0,'c');
begin
  WriteLn(System.StrPas(Buf));
  A := StringOfChar('x', 300) + #0 + 'ignored';
  P := PAnsiChar(A);
  WriteLn(Length(System.StrPas(P)), ' ', Length(Strings.StrPas(P)), ' ', Length(StrPas(P)));
  W := 'a'#$3B2#0'b';
  Q := PWideChar(W);
  W := SysUtils.StrPas(Q);
  WriteLn(Length(W), ' ', Ord(W[2]));
  P := nil;
  WriteLn(Length(System.StrPas(P)), ' ', Length(SysUtils.StrPas(P)))
end.
""", "ab\n255 255 300\n2 946\n0 0\n")
    reject(compiler, work, """
program Invalid;
var Buf: array[1..3] of Char;
begin WriteLn(System.StrPas(Buf)) end.
""", "StrPas expects a PAnsiChar")


def test_file_uri(compiler, work):
    check(compiler, work, """
program FileURI;
uses URIParser;
begin
  writeln(FilenameToURI(''));
  writeln(FilenameToURI('/tmp/mix ?x=y#z%'));
  writeln(FilenameToURI('relative path/[]'));
  writeln(FilenameToURI('/tmp/a b?c', False));
  writeln(FilenameToURI('D:/a b'));
  writeln(FilenameToURI('/a!$&''()*+,;=:@/~_-.'));
  writeln(FilenameToURI('/caf'#$C3#$A9'.txt'))
end.
""", """file:
file:///tmp/mix%20%3Fx=y%23z%25
file:relative%20path/%5B%5D
file:///tmp/a b?c
file:///D:/a%20b
file:///a!$&'()*+,;=:@/~_-.
file:///caf%C3%A9.txt
""")


def test_mixed_code_pages(compiler, work):
    check(compiler, work, """
program CodePages;
{$mode delphi}
uses cwstring;
var A, B, C: RawByteString; W: UnicodeString;
begin
  SetMultiByteConversionCodePage(65001);
  SetLength(A, 1); A[1] := AnsiChar(192); SetCodePage(A, 1251, False);
  SetLength(B, 1); B[1] := AnsiChar(192); SetCodePage(B, 1252, False);
  WriteLn(A = B);
  C := A + B;
  W := UnicodeString(C);
  WriteLn(StringCodePage(C), ' ', Ord(W[1]), ' ', Ord(W[2]));
  A := A + B;
  W := UnicodeString(A);
  WriteLn(StringCodePage(A), ' ', Ord(W[1]), ' ', Ord(W[2]))
;
  A := AnsiString('x'); SetLength(A, 1); A[1] := AnsiChar(192); SetCodePage(A, 1251, False);
  B := UTF8Encode(WideChar(1040)); WriteLn(A = B, ' ', A < B);
  C := A; C := C + A; WriteLn(StringCodePage(C), ' ', Length(C))
end.
""", "FALSE\n65001 1040 192\n65001 1040 192\nTRUE FALSE\n1251 2\n")
