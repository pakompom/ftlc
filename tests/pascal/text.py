import re
import subprocess

from pascal.support import check, reject


def test_character_case(compiler, work):
    check(compiler, work, """
program Lookup;
{$mode objfpc}{$H+}
uses cwstring, SysUtils;
var
  cmp: function(const a,b: ShortString): SizeInt;
  s: AnsiString;
  w: WideChar;
begin
  s := 'ABC';
  w := #$410;
  writeln(ord(LowerCase(s[1])), ' ', Ord(LowerCase(w)), ' ', LowerCase(s), ' ', LowerCase('XYZ'));
  cmp := @ShortCompareText;
  writeln(cmp('xyz','XYz'), ' ', cmp('A','azb'), ' ', cmp('[','a'));
  writeln(cmp('x'#0'a', 'X'#0'X'), ' ', cmp(#255,#0));
end.
""", "97 1072 abc xyz\n0 -2 26\n-23 255\n")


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


def test_split_overloads(compiler, work):
    check(compiler, work, """
program SplitCases;
{$mode objfpc}{$H+}
uses SysUtils;
procedure Show(const Parts: TStringArray);
var I: Integer;
begin
  for I := 0 to High(Parts) do Write('[',Parts[I],']');
  WriteLn
end;
var S: string; Seps: TStringArray; Which: SizeInt;
begin
  S := '  left right'#9;
  Show(S.Trim.Split([' ']));
  S := 'x,"foo,bar",y,,z';
  Show(S.Split(',', '"', '"'));
  Show(S.Split(',', '"'));
  WriteLn(S.CountChar(','));
  S := ',a,,b,c,,';
  Show(S.Split([','],2,TStringSplitOptions.ExcludeEmpty));
  Show(S.Split(',',TStringSplitOptions.ExcludeLastEmpty));
  S := 'x{div}y+z*';
  Seps := TStringArray.Create('+','*','{div}');
  Show(S.Split(Seps));
  S := 'x={a+b}=c+d';
  Show(S.Split(['+','='], '{', '}'));
  S := '{a{b}+c}++';
  Show(S.Split(['+'],'{','}'));
  WriteLn(S.IndexOfAnyUnquoted(['+'],'{','}',0,9),' ',S.IndexOfUnquoted('++','{','}'));
  WriteLn(S.IndexOfAny(['aa','++'],0,10,Which),' ',Which);
  S := 'aa#a##b';
  Show(S.Split(['##','#']))
end.
""", """[left][right]
[x]["foo,bar"][y][][z]
[x]["foo,bar"][y][][z]
5
[a][b]
[][a][][b][c][]
[x][y][z][]
[x][{a+b}][c][d]
[{a{b}+c}][][]
8 8
8 1
[aa][a][b]
""")


def test_split_helper_scope(compiler, work):
    check(compiler, work, """
program Shadow;
{$mode delphi}
uses SysUtils;
type TCustomHelper = record helper for string
  function Split(C: Char): string;
end;
function TCustomHelper.Split(C: Char): string;
begin Result := C + Self end;
var S: string;
begin S := 'abc'; WriteLn(S.Split('!')) end.
""", """!abc
""")


def test_counted_replace(compiler, work):
    check(compiler, work, """
program Counted;
{$mode objfpc}{$H+}
uses SysUtils;
var
  Count: SizeInt;
  ShortCount: Integer;
  Original, Updated: AnsiString;
  Wide: UnicodeString;
begin
  Original := 'ab,AB,ab,zz';
  Updated := StringReplace(Original,'ab','long',[rfReplaceAll,rfIgnoreCase],Count);
  WriteLn(Count,' ',Updated,' ',Original);
  Updated := StringReplace(Original,'ab','',[],ShortCount);
  WriteLn(ShortCount,' ',Updated);
  Wide := UnicodeString('aaaaa')+#$0416;
  Wide := UnicodeStringReplace(Wide,'aa','xyz',[rfReplaceAll],Count);
  WriteLn(Count,' ',Length(Wide),' ',Ord(Wide[8]));
  Wide := WideStringReplace(Wide,'','q',[rfReplaceAll],Count);
  WriteLn(Count,' ',Length(Wide));
  Updated := StringReplace(StringOfChar('a',8193),'aa','x',[rfReplaceAll],Count);
  WriteLn(Count,' ',Length(Updated),' ',Updated[Length(Updated)])
end.
""", """3 long,long,long,zz ab,AB,ab,zz
1 ,AB,ab,zz
2 8 1046
0 8
4096 4097 a
""", flags=("--separate",))


def test_wide_buffers(compiler, work):
    check(compiler, work, """
program WideBuffer;
{$mode objfpc}{$H+}
uses SysUtils;
procedure See(B:TBytes);
var I: Integer;
begin
  Write(Length(B),' ');
  for I:=0 to High(B) do Write(IntToHex(B[I],2));
  WriteLn
end;
var P:PWideChar; S:UnicodeString;
begin
  S := 'A'#$03B1;
  See(BytesOf(S));
  See(BytesOf(S[2]));
  See(WideBytesOf(S));
  P := WideStrAlloc(4);
  StrCopy(P,PWideChar(S));
  WriteLn(StrBufSize(P),' ',Ord(P[1]),' ',StrLen(P));
  StrDispose(P);
  P := StrNew(PWideChar(S));
  WriteLn(StrBufSize(P),' ',Ord(P[2]));
  StrDispose(P)
end.
""", "3 41CEB1\n2 CEB1\n4 4100B103\n8 945 2\n6 0\n")


def test_sysutils_slices(compiler, work):
    check(compiler, work, """
program Slices;
uses SysUtils;
var N: Integer;
begin
  for N := -1 to 4 do WriteLn('[',LeftStr('abc',N),'][',RightStr('abc',N),']')
end.
""", "[][]\n[][]\n[a][c]\n[ab][bc]\n[abc][abc]\n[abc][abc]\n")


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
""", "expected 'pchar' but got")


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


def test_ascii_encoding(compiler, work):
    check(compiler, work, """
program Encoding;
{$mode objfpc}{$H+}
uses cwstring, SysUtils;
var A: TEncoding; W: UnicodeString; B: TBytes;
begin
  A := TEncoding.ASCII;
  WriteLn(A.CodePage, ' ', TEncoding.IsStandardEncoding(A), ' ', Length(A.GetPreamble));
  W := 'A'#0#127#128;
  B := A.GetBytes(W);
  WriteLn(Length(B), ' ', B[0], ' ', B[1], ' ', B[2], ' ', B[3]);
  B[2] := 255;
  WriteLn(A.GetString(B) = 'A'#0'??');
  A := TEncoding.GetEncoding(CP_ASCII);
  WriteLn(A.CodePage, ' ', TEncoding.IsStandardEncoding(A));
  A.Free
end.
""", "20127 TRUE 0\n4 65 0 127 63\nTRUE\n20127 FALSE\n")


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


def test_default_code_page(compiler, work):
    # Wide string assignment uses the selected code page. UTF8Encode and
    # UTF8Decode explicitly target and read UTF-8, respectively.
    check(compiler, work, """
program Pages;
{$mode delphi}
uses cwstring;
var W: UnicodeString; S: AnsiString; A: RawByteString; T: UTF8String;
procedure Show(const X: RawByteString);
var C: AnsiChar;
begin Write(StringCodePage(X)); for C in X do Write(' ', Ord(C)); WriteLn end;
begin
  SetMultiByteConversionCodePage(1251);
  W := WideChar(1040); W := W + WideChar(8984);
  S := W; Show(S); T := UTF8Encode(W); Show(T); A := T; S := A; Show(S);
  WriteLn(Ord(UnicodeString(S)[1]));
  SetMultiByteConversionCodePage(65001);
  S := W; Show(S);
  SetLength(A, 1); A[1] := AnsiChar(192); SetCodePage(A, 1251, False);
  Show(UTF8Encode(A));
  A := UTF8Encode(WideChar(1040)); SetCodePage(A, 1251, False);
  W := UTF8Decode(A); Write(Length(W), ' ', Ord(W[1]), ' ');
  W := UnicodeString(A); WriteLn(Length(W), ' ', Ord(W[1]), ' ', StringCodePage(A))
end.
""", """1251 192 63
65001 208 144 226 140 152
65001 208 144 226 140 152
1040
65001 208 144 226 140 152
65001 208 144
1 1040 2 1056 1251
""")


def test_byte_string_types(compiler, work):
    check(compiler, work, """
program ByteStrings;
{$mode objfpc}{$H+}
uses cwstring, TypInfo;
procedure Pick(const S: AnsiString); overload;
begin Write('A') end;
procedure Pick(const S: UTF8String); overload;
begin Write('U') end;
procedure Pick(const S: RawByteString); overload;
begin Write('R') end;
var A: AnsiString; U, T: UTF8String; R: RawByteString; W: UnicodeString;
begin
  WriteLn(GetTypeData(TypeInfo(AnsiString))^.CodePage, ' ',
          GetTypeData(TypeInfo(UTF8String))^.CodePage, ' ',
          GetTypeData(TypeInfo(RawByteString))^.CodePage);
  SetMultiByteConversionCodePage(1251);
  SetLength(U,1); SetLength(R,1);
  WriteLn(StringCodePage(U), ' ', StringCodePage(R));
  W := WideChar(1040); U := W; A := U; R := U;
  Pick(A); Pick(U); Pick(R); Pick(UTF8Encode(W)); Pick(Copy(U,1,1));
  Pick(A + U); Pick(Concat(R,A)); Pick(AnsiString(U)); WriteLn;
  WriteLn(StringCodePage(A), ' ', Ord(A[1]), ' ', StringCodePage(R));
  U := A;
  WriteLn(StringCodePage(U), ' ', Length(U), ' ', Ord(U[1]), ' ', Ord(U[2]));
  U := WideChar(8984); T := WideChar(8985); WriteLn(U = T);
  A := R; WriteLn(StringCodePage(A), ' ', Length(A));
  DefaultUnicodeCodePage := 1200; W := ''; SetLength(W,2); WriteLn(StringCodePage(W))
end.
""", """0 65001 65535
65001 1251
AURRUURA
1251 192 65001
65001 2 208 144
FALSE
65001 2
1200
""")
    reject(compiler, work, """
program WrongCodePage;
{$mode objfpc}{$H+}
procedure Change(var S: AnsiString);
begin end;
var U: UTF8String;
begin Change(U) end.
""", "wrong variable type")


def test_literal_lengths(compiler, work):
    check(compiler, work, """
program Lengths;
{$mode delphi}
uses cwstring;
type TCode = string[3];
var W: UnicodeString; S: UTF8String; C: TCode;
begin
  W := #$0410#$0411; S := UTF8Encode(W);
  WriteLn(Length(UTF8Encode(#$0410#$0411)), ' ', Length(S), ' ', UTF8Encode(#$0410#$0411) = S);
  WriteLn(Length(UTF8Encode(WideChar(1040))), ' ', Length(UTF8Encode(#$0410#$0411) + '!'), ' ', Length(S + '!'));
  C := TCode('ABCDE');
  WriteLn(Length(TCode('ABCDE')), ' ', Length(C), ' ', TCode('ABCDE') = C, ' ', TCode('ABC') = C, ' ', C < TCode('ABCDE'))
end.
""", "4 4 TRUE\n2 5 5\n5 3 FALSE TRUE TRUE\n")


def test_sum_order(compiler, work):
    # Binary concatenation reads a simple left variable last. Longer chains save it first.
    source = """
program Order;
{$mode delphi}
var S: AnsiString; W: UnicodeString;
function Change: AnsiString; begin S := 'new'; Result := '!' end;
function ChangeWide: UnicodeString; begin W := 'new'; Result := '!' end;
begin
  S := 'old'; Write(S + Change, ' ');
  S := 'old'; Write(Concat(S, Change), ' ');
  S := 'old'; Write(S + Change + '.', ' ');
  S := 'old'; Write(Concat(S, Change, '.'), ' ');
  S := 'old'; Write(Concat('>', S, Change), ' ');
  S := 'old'; S := S + Change; Write(S, ' ');
  S := 'old'; Write(Change + S, ' ');
  W := 'old'; W := W + ChangeWide; WriteLn(W);
  S := 'ab'; WriteLn(Concat(S, S, S, S, S, S))
end.
"""
    check(compiler, work, source, "new! new! old!. old!. >old! new! !new new!\nabababababab\n")
    cpp = subprocess.check_output([compiler, "--emit-cpp", "main.pas"], cwd=work, text=True)
    # Six operands are joined at once, without intermediate strings.
    assert re.search(r"ps_concat<char>\(\{+(\w+)(,\1){5},?\}+\)", cpp), re.findall("ps_concat[^;]*", cpp)[-4:]


def test_constant_text_runs(compiler, work):
    check(compiler, work, """
program Runs;
{$mode objfpc}{$H+}
const Prefix = '' + #65#66 + 'cd' + #0#69 + 'fg';
var S: AnsiString; W: UnicodeString;
begin
  S := 'xy';
  WriteLn(Length(Prefix), ' ', Ord(Prefix[5]), ' ', Prefix[8]);
  WriteLn('ab' + 'cd' + 'ef' = 'abcdef', ' ', 'ab' + 'cd' + S + 'ef');
  WriteLn(Concat('ab', 'cd', 'ef', S, 'gh'));
  W := 'ab' + #$410#$411 + 'cd' + 'ef';
  WriteLn(Length(W), ' ', Ord(W[3]), ' ', Ord(W[8]))
end.
""", "8 0 g\nTRUE abcdxyef\nabcdefxygh\n8 1040 102\n")


def test_character_tables(compiler, work):
    # Initialize a character array constant from concatenated strings.
    check(compiler, work, """
program Tables;
const
  Table: array[0..1, 1..6] of AnsiChar = ('ab'#0'c'+'de', 'x'+
    'y'#13);
  Letter: array[1..2] of AnsiChar = 'q';
begin
  WriteLn(Ord(Table[0,3]), Table[0,6], Table[1,2], Ord(Table[1,3]), Ord(Table[1,6]), Letter[1], Ord(Letter[2]))
end.
""", "0ey130q0\n")


def test_resize_in_place(compiler, work):
    check(compiler, work, """program Resize;
{$mode objfpc}{$H+}
uses SysUtils;
var S, T: string; W: UnicodeString; I: Integer;
begin
  S := 'abc'; UniqueString(S);
  SetLength(S, 5); WriteLn(Length(S), Ord(S[4]), Ord(S[5]), StrLen(PChar(S)));
  SetLength(S, 2); WriteLn(S, StrLen(PChar(S)));
  T := S; SetLength(S, 3); S[3] := 'z'; WriteLn(S, T);
  S := ''; for I := 1 to 1000 do begin SetLength(S, I); S[I] := Chr(97 + I mod 26) end;
  T := ''; for I := 1 to 1000 do T := T + Chr(97 + I mod 26); WriteLn(S = T);
  SetLength(S, 0); WriteLn(S = '');
  W := 'ab'; UniqueString(W); SetLength(W, 4); W[4] := 'd'; WriteLn(Ord(W[3]), W[4], Length(W));
  // Unchanged results share storage until the first write.
  S := 'low er'; UniqueString(S); T := LowerCase(S); T[1] := 'L'; WriteLn(S, '|', T);
  T := Trim(S); T[1] := 'T'; WriteLn(S, '|', T);
  WriteLn(UpperCase('aZ[z{1'), LowerCase('Az[Z@1'), Trim('  '), '|')
end.
""", "5003\nab2\nabzab\nTRUE\nTRUE\n0d4\nlow er|Low er\nlow er|Tow er\nAZ[Z{1az[z@1|\n")


def test_short_string_stores(compiler, work):
    # A ShortString behind a pointer can have less memory than its type. Only
    # its length and characters may be written.
    source = """
program ShortStores;
{$mode objfpc}{$H+}
uses SysUtils;
type TRec = record N: Integer; S: ShortString end; PRec = ^TRec;
var Buf: array[0..299] of Byte; P, Q: PShortString; R: PRec; A: array[0..1] of ShortString; I: Integer;
procedure Guard; begin WriteLn(Buf[3], ' ', Buf[4], ' ', Buf[20], ' ', Buf[255]); FillChar(Buf, SizeOf(Buf), 7) end;
function Swap: ShortString; begin P := Q; Result := 'new' end;
procedure Change(var S: ShortString); begin S := 'var' end;
begin
  FillChar(Buf, SizeOf(Buf), 7); P := @Buf; Q := @A[0]; R := @Buf;
  P^ := 'abc'; Guard; Change(P^); Guard;
  R^.S := 'field'; WriteLn(Buf[9], ' ', Buf[10], ' ', R^.S); FillChar(Buf, SizeOf(Buf), 7);
  P^ := Swap; WriteLn(A[0], ' ', Buf[0]);
  I := 0; A[I + 1] := A[I] + '!'; WriteLn(Format('%s %s', [A[1], P^]))
end.
"""
    check(compiler, work, source, "99 7 7 7\n114 7 7 7\n100 7 field\nnew 7\nnew! new\n")


def test_short_string_places(compiler, work):
    # The same holds for every way to reach and change such a string.
    source = """
program ShortPlaces;
{$mode delphi}{$H+}{$pointermath on}
type TRec = record N: Integer; S: ShortString end; PRec = ^TRec; TBuf = array[0..599] of Byte;
var Buf: TBuf; P: PShortString; R: PRec; D: array of ShortString; I: Integer;
procedure Guard(const W: ShortString); begin WriteLn(W, ' ', Buf[3], ' ', Buf[4], ' ', Buf[20], ' ', Buf[255], ' ', Buf[270]); FillChar(Buf, SizeOf(Buf), 7) end;
procedure Local; var L: PShortString; begin L := @Buf; L[0] := 'abc'; Guard('local'); (L + 0)^ := 'abc'; Guard('sum') end;
procedure Param(Q: PShortString); begin Q[0] := 'abc'; Guard('param') end;
begin
  FillChar(Buf, SizeOf(Buf), 7); P := @Buf; R := @Buf;
  P[0] := 'abc'; Guard('index'); I := 0; P[I] := 'abc'; Guard('var index');
  R[0].S := 'x'; Guard('field'); Local; Param(P);
  with R^ do S := 'y'; Guard('with');
  SetLength(D, 2); D[1] := 'dyn'; WriteLn(D[1]);
  P^ := 'ab'; P^ := P^ + 'c'; Guard('append'); P^ := 'abc'; SetLength(P^, 2); WriteLn(P^); P^[1] := 'z'; Guard('char');
  P^ := ''; Insert('ab', P^, 1); Guard('insert'); P^ := 'abcd'; Delete(P^, 1, 1); Guard('delete'); Str(42, P^); Guard('str'); Str(4.5:0:1, P^); WriteLn(P^); SetString(P^, PAnsiChar('xyz'), 3); Guard('setstring')
end.
"""
    check(compiler, work, source, """index 99 7 7 7 7
var index 99 7 7 7 7
field 7 1 7 7 7
local 99 7 7 7 7
sum 99 7 7 7 7
param 99 7 7 7 7
with 7 1 7 7 7
dyn
append 99 7 7 7 7
ab
char 99 7 7 7 7
insert 7 7 7 7 7
delete 100 100 7 7 7
str 7 7 7 7 7
4.5
setstring 122 7 7 7 7
""")


def test_string_builder(compiler, work):
    check(compiler, work, """
{$mode delphi}
uses SysUtils;
var B: TStringBuilder; Saved: string; C: Char;
begin
  B := TStringBuilder.Create(0);
  B.Append('x').Append('bc').AppendFormat('-%d',[17]);
  Saved := B.ToString;
  B[0] := 'a';
  B.Replace('b','XYZ').Remove(4,1);
  WriteLn(Saved,' ',B.Length);
  for C in B do Write(C);
  B.Clear;
  B.ToString(True);
  WriteLn(' ',B.Append('ok').ToString);
  B.Free
end.
""", "xbc-17 7\naXYZ-17 ok\n", flags=("--separate",))
