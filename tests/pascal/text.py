from pascal.support import check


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
