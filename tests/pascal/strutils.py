from pascal.support import check


def test_string_join(compiler, work):
    check(compiler, work, """
program Joining;
{$H+}
uses SysUtils;
var A: array of string;
begin
  SetLength(A, 4);
  A[0] := 'a'; A[2] := 'c'; A[3] := 'd';
  WriteLn(string.Join('::', A));
  WriteLn(AnsiString.Join(',', A, 1, 2), ' ', string.Join('/', A, 2, 10));
  WriteLn('[', string.Join('-', A, 0, 0), '] [', string.Join('-', []), ']');
  try
    WriteLn(string.Join('/', A, 5, 1))
  except
    on ERangeError do WriteLn('range')
  end
end.
""", "a::::c::d\n,c c/d\n[] []\nrange\n", flags=("-Mobjfpc",))


def test_strutils_split(compiler, work):
    check(compiler, work, """
program Fields;
uses SysUtils, Types, Math, StrUtils, Delimited;
var A, B: TStringDynArray;
begin
  A := ReadFields(';left;,right,');
  B := IfThen(False, A);
  WriteLn(Length(B), ' ', Length(A), ' [', string.Join('|', A), ']');
  WriteLn(Length(SplitString('', ',')), ' ', Length(SplitString('a,b', '')));
  WriteLn(IndexText('LEFT', A), ' ', AnsiIndexStr('LEFT', A), ' ', MatchText('cat', ['dog', 'CAT']));
  WriteLn(IfThen(MatchStr('left', A), 'ok'), ' ', IfThen(True, 7, 9), ' ', RandomFrom(['only']))
end.
""", "0 5 [|left||right|]\n1 1\n1 -1 TRUE\nok 7 only\n", flags=("--separate",),
          files={"delimited.pas": """
unit Delimited;
interface
uses Types;
function ReadFields(const S: string): TRTLStringDynArray;
implementation
uses StrUtils;
function ReadFields(const S: string): TRTLStringDynArray;
begin Result := SplitString(S, ',;') end;
end.
"""})


def test_strutils_lookup(compiler, work):
    check(compiler, work, """
program Lookup;
uses StrUtils;
var W: UnicodeString; Values: array[0..1] of UnicodeString;
begin
  WriteLn(NPos('aa','aaaa',3), ' ', RPos('aa','aaaa'), ' ', RPosEx('aa','aaaa',2));
  WriteLn(RPosEx('a','aa',3), ' ', RPosEx('aa','aa',3), ' ', RPos(#0,'a'#0'b'#0));
  WriteLn(PosSet(DigitChars, 'v4.0'), ' ', PosSetEx('xz','xyz',2));
  WriteLn(AnsiStartsText('abc','AbCd'), ' ', EndsStr('CD','AbCd'), ' ', ContainsText('AbCd','bc'));
  WriteLn(StartsStr('', 'a'), ' ', EndsText('', ''), ' ', ContainsStr('a', ''));
  if not AnsiStartsText('É','étoile') or not AnsiEndsText('É','café') then Halt(1);
  W := 'ab'#$153'ab'#$153;
  WriteLn(RPos(UnicodeString('b')+#$153, W), ' ', Ord(RightStr(W,1)[1]));
  W := '.' + W + '.';
  RemovePadChars(W,['.']);
  WriteLn(Length(W), ' ', Ord(MidStr(W,3,1)[1]));
  Values[0] := #$153;
  Values[1] := W;
  WriteLn(IndexStr(W, Values), ' ', AnsiContainsStr(W, Values[0]), ' ', AnsiStartsStr(Values[0], W))
end.
""", "3 3 1\n0 1 4\n2 3\nTRUE FALSE TRUE\nTRUE TRUE FALSE\n5 339\n6 339\n1 TRUE FALSE\n")


def test_strutils_wildcards(compiler, work):
    check(compiler, work, """
program Wildcards;
uses StrUtils;
begin
  WriteLn(FindPart('a?c','zzabc'), ' ', FindPart('a*c','zzabc'), ' ', FindPart('a*c','a*c'));
  WriteLn(IsWild('alpha.PAS','*.pas',False), ' ', IsWild('alpha.PAS','a*?.pas',True));
  WriteLn(IsWild('aaaab','*aab',False), ' ', IsWild('abc','a*d',False));
  WriteLn(IsWild('','**',False), ' ', IsWild('','?',False), ' ', IsWild('','',False))
end.
""", "3 0 1\nFALSE TRUE\nTRUE FALSE\nTRUE FALSE TRUE\n")


def test_strutils_words(compiler, work):
    check(compiler, work, """
program Words;
uses SysUtils, StrUtils;
const Cuts: TSysCharSet = [',',';'];
var S: string; P: Integer; I: SizeInt;
begin
  S := ',a,,bc;d,,';
  WriteLn(WordCount(S, Cuts), ' ', WordPosition(2,S,Cuts), ' ', IsWordPresent('b',S,Cuts));
  WriteLn('[', ExtractDelimited(3,S,Cuts), '] [', ExtractWord(3,S,Cuts), ']');
  Write(ExtractWordPos(2,S,Cuts,P)); WriteLn(' ', P);
  Write(ExtractWordPos(5,S,Cuts,P)); WriteLn('missing ', P);
  I := 2;
  Write(ExtractSubstr(S,I,Cuts)); WriteLn(' ', I);
  Write(ExtractSubstr(S,I,Cuts)); WriteLn(' ', I);
  RemovePadChars(S,Cuts);
  Write(Copy2SymbDel(S,';')); WriteLn(' ', S);
  WriteLn(AnsiProperCase('A-Bc hELLo wOrLD',[' ','-']), ' ', WordCount('one/two,three',StdWordDelims))
end.
""", "3 5 FALSE\n[] [d]\nbc 5\nmissing 0\na 5\nbc 8\na,,bc d\nA-Bc Hello World 3\n")


def test_strutils_edit(compiler, work):
    check(compiler, work, """
program Edits;
uses SysUtils, StrUtils;
begin
  WriteLn(StringsReplace('catdogcat',['cat','dog'],['dog','CAT'],[rfReplaceAll]));
  WriteLn(StringsReplace('xyYXyY',['xx','yy'],['x','YZ'],[rfIgnoreCase,rfReplaceAll]));
  WriteLn(StringsReplace('Aaa',['a','aa'],['Z','Q'],[rfIgnoreCase]));
  WriteLn(ReplaceStr('baaa','aa','x'), ' ', AnsiReplaceText('aAaB','a','rr'));
  WriteLn('[', TrimSet('..ab...', ['.']), '] [', DelSpace1('  lots   of  data '), ']');
  WriteLn('[', PadCenter('abc',8), '] [', AddChar('0','7',4), '] [', Tab2Space('a'#9'b',2), ']');
  WriteLn(StuffString('ABCDE',4,8,'?'), ' ', ReverseString(DupeString('ab',3)))
end.
""", "dogCATdog\nxYZXYZ\nZaa\nbxa rrrrrrB\n[ab] [ lots of data ]\n[   abc  ] [0007] [a  b]\nABC? bababa\n")


def test_string_search(compiler, work):
    check(compiler, work, """
{$mode delphi}
uses SysUtils;
var S: string;
begin
  S := 'ababa';
  WriteLn(S.Substring(1,2), ' ', S.Substring(3), ' [',S.Substring(5),']');
  WriteLn(S.IndexOf('ab'), ' ', S.IndexOf('ab', 1, 2), ' ', S.IndexOf('ab', 1, 3));
  WriteLn(S.LastIndexOf('a'), ' ', S.LastIndexOf('ab', 2), ' ', S.LastIndexOf('ab', 4, 2));
  WriteLn(S.IndexOf(''), ' ', S.LastIndexOf(''), ' ', S.StartsWith(''), ' ', S.EndsWith(''));
  WriteLn(S.StartsWith('AB'), ' ', S.StartsWith('AB', True), ' ', S.EndsWith('BA', True));
  S := 'x'#0'y';
  WriteLn(S.LastIndexOf(#0), ' ', S.EndsWith(#0'y'), ' ', S.EndsWith('xx'#0'y'))
end.
""", "ba ba []\n0 -1 2\n4 0 -1\n-1 -1 TRUE TRUE\nFALSE TRUE TRUE\n1 TRUE FALSE\n")


def test_split_command_line(compiler, work):
    check(compiler, work, """
{$mode objfpc}{$H+}
uses StrUtils;
var
  Args: TRawByteStringArray;
  Wide: TUnicodeStringArray;
  S: RawByteString;
  U: UnicodeString;
  I: Integer;
begin
  S := ' -u'#9'"two words" abc''x y'' "" "unfinished';
  Args := SplitCommandLine(S);
  for I := 0 to High(Args) do Write('[',Args[I],']');
  WriteLn(' ', Length(SplitCommandLine(RawByteString(''))), ' ', S[5]);
  U := 'a "'#$03B1' b"'; Wide := SplitCommandLine(U);
  WriteLn(Length(Wide), ' ', Length(Wide[1]), ' ', Ord(Wide[1][1]))
end.
""", '[-u][two words][abcx y][unfinished] 0 "\n2 3 945\n')


def test_sysutils_generic_helpers(compiler, work):
    check(compiler, work, """
{$mode objfpc}{$H+}
uses SysUtils;
var A, B: string;
begin
  A := 'z'; B := 'a';
  if not specialize EnsureOrder<string>(A,B) then Halt(1);
  WriteLn(A,B,' ',specialize IfThen<string>(specialize EnsureOrder<string>(A,B),A,B))
end.
""", "az z\n")


def test_hex_to_bin(compiler, work):
    check(compiler, work, """
program Decode;
{$mode objfpc}{$H+}
uses SysUtils, StrUtils;
var
  Text: AnsiString; Wide: WideString; Bytes, Raw: TBytes;
  P: PAnsiChar; N: Integer;
begin
  Text := '0eF7x0';
  Wide := 'ff0b2'; SetLength(Bytes,4);
  P := PAnsiChar(Bytes);
  N := HexToBin(PAnsiChar(Text),P,3);
  WriteLn(N,' ',Bytes[0],' ',Bytes[1],' ',Bytes[2]);
  N := HexToBin(PWideChar(Wide),Bytes[1],3);
  WriteLn(N,' ',Bytes[1],' ',Bytes[2],' ',Bytes[3]);
  Raw := BytesOf(Text);
  N := HexToBin(Raw,1,Bytes,3,7);
  WriteLn(N,' ',Bytes[3]);
  N := HexToBin(PWideChar(Wide),2,Bytes,0,3);
  WriteLn(N,' ',Bytes[0]);
end.
""", "2 14 247 0\n2 255 11 0\n1 239\n1 11\n")
