"""TStrings and TStringList behavior across parser, storage and object operations."""

from pascal.support import check


def test_strings_delimited(compiler, work):
    for flags in ((), ("--separate",)):
        check(compiler, work, """
program Delimited;
{$mode delphi}
uses Classes;
var L: TStrings;
procedure Dump;
var I: Integer;
begin
  Write(L.Count);
  for I := 0 to L.Count-1 do Write('[',L[I],']');
  WriteLn(' ',L.DelimitedText)
end;
begin
  L := TStringList.Create;
  L.CommaText := ' one '#9'two, "a,b" , "c""d",, ';
  Dump;
  L.CommaText := '""';
  Dump;
  L.CommaText := '';
  Dump;
  L.Delimiter := ';'; L.QuoteChar := '|'; L.StrictDelimiter := True;
  L.DelimitedText := 'a b;|a;b|;|q||r|; ;;';
  Dump;
  WriteLn(L.CommaText);
  L.AlwaysQuote := True;
  WriteLn(L.DelimitedText);
  L.AlwaysQuote := False;
  L.CommaText := 'x y,"z z"';
  L.AddDelimitedText('k|l:m',':',True);
  L.AddDelimitedText('|unterminated');
  Dump;
  L.QuoteChar := #0;
  L.DelimitedText := '|x;y|;;';
  Dump;
  L.Free
end.
""", "6[one][two][a,b][c\"d][][] one,two,\"a,b\",\"c\"\"d\",,\n"
     "1[] \"\"\n"
     "0 \n"
     "6[a b][a;b][q|r][ ][][] a b;|a;b|;|q||r|; ;;\n"
     "\"a b\",a;b,q|r,\" \",,\n"
     "|a b|;|a;b|;|q||r|;| |;||;||\n"
     "5[x y][z z][k|l][m][unterminated] x y;z z;|k||l|;m;unterminated\n"
     "4[|x][y|][][] |x;y|;;\n", flags=flags)


def test_strings_lines(compiler, work):
    check(compiler, work, """
program LineOps;
{$mode delphi}
uses Classes, Types;
var A: TStringList; B: TStrings; Values: TStringDynArray; M: TMemoryStream;
begin
  A := TStringList.Create;
  A.Text := 'one'#13'two'#10#13#10'three'#13#10;
  A.LineBreak := '<>';
  WriteLn(A.Count,' ',A.Text);
  A.SkipLastLineBreak := True;
  A.Text := '<>ab<><>end<>';
  A.AddText('tail<>last');
  WriteLn(A.Count,' ',A.Text,' ',A.TrailingLineBreak);
  M := TMemoryStream.Create;
  A.SaveToStream(M);
  M.Position := 0;
  B := TStringList.Create;
  B.Assign(A);
  B.Clear;
  B.LoadFromStream(M);
  WriteLn(B.Text,' ',B.Equals(A));
  M.Free;
  Values := B.ToStringArray(1,3);
  A.SetStrings(Values);
  A.AddStrings(['more','more']);
  A.Append('last');
  WriteLn(A.Text,' ',A.IndexOf('MORE',-2),' ',A.LastIndexOf('more'));
  B.AddStrings(A,True);
  WriteLn(B.Shift,' ',B.Pop,' ',B.Text);
  A.Free; B.Free
end.
""", "4 one<>two<><>three<>\n"
     "6 <>ab<><>end<>tail<>last FALSE\n"
     "<>ab<><>end<>tail<>last TRUE\n"
     "ab<><>end<>more<>more<>last 4 4\n"
     "ab last <>end<>more<>more\n")


def test_strings_line_break_style(compiler, work):
    check(compiler, work, """
program LineBreaks;
uses Classes;
var A, B: TStringList;
begin
  A := TStringList.Create;
  Write(Ord(A.TextLineBreakStyle), ' ');
  DefaultTextLineBreakStyle := tlbsCR;
  B := TStringList.Create;
  WriteLn(Ord(B.TextLineBreakStyle));
  A.TextLineBreakStyle := tlbsCRLF;
  A.Text := 'a'#10'b'#13'c';
  A.SkipLastLineBreak := True;
  WriteLn(A.Count, ' ', A.Text = 'a'#13#10'b'#13#10'c');
  B.Assign(A);
  WriteLn(B.Text = A.Text, ' ', B.LineBreak = LineEnding);
  B.LineBreak := '|';
  B.TextLineBreakStyle := tlbsLF;
  WriteLn(B.Text);
  A.Free;
  B.Free
end.
""", "0 2\n3 TRUE\nTRUE TRUE\na|b|c\n")


def test_strings_sorted(compiler, work):
    check(compiler, work, """
program SortOps;
{$mode delphi}
uses Classes,SysUtils;
function ByLength(L: TStringList; I,J: Integer): Integer;
begin Result := Length(L[I])-Length(L[J]) end;
var A: TStringList; I: Integer; Found: Boolean;
begin
  A := TStringList.Create;
  A.AddStrings(['bbb','a','cc']);
  A.CustomSort(ByLength);
  WriteLn(A.CommaText,' ',A.Sorted);
  try A.Find('cc',I) except on E:EListError do WriteLn(E.Message) end;
  A.Sorted := True;
  I := A.Add('A');
  WriteLn(A.CommaText,' ',I);
  Found := A.Find('b',I);
  WriteLn(Found,' ',I);
  A.Duplicates := dupAccept;
  A.Add('A');
  Found := A.Find('a',I);
  WriteLn(A.CommaText,' ',Found,' ',I,' ',A.IndexOf('a',1));
  A.CaseSensitive := True;
  WriteLn(A.CommaText,' ',A.IndexOf('a'),' ',A.IndexOf('A'));
  A.Duplicates := dupError;
  try A.Add('A') except on E:EStringListError do WriteLn(E.Message) end;
  try A.Insert(0,'x') except on E:EStringListError do WriteLn(E.Message) end;
  try A[1] := 'x' except on E:EStringListError do WriteLn(E.Message) end;
  try A.Delete(20) except on E:EStringListError do WriteLn(E.Message) end;
  A.Free
end.
""", "a,cc,bbb FALSE\n"
     "Cannot use method \"Find\" on unsorted list\n"
     "a,bbb,cc 0\n"
     "FALSE 1\n"
     "A,a,bbb,cc TRUE 0 1\n"
     "A,a,bbb,cc 1 0\n"
     "String list does not allow duplicates\n"
     "Operation not allowed on sorted list\n"
     "Operation not allowed on sorted list\n"
     "List index (20) out of bounds\n")


def test_strings_owned(compiler, work):
    for flags in ((), ("--separate",)):
        check(compiler, work, """
program Owned;
{$mode delphi}
uses Classes, Types;
type
  TItem = class
    ID: Integer;
    constructor Create(N: Integer);
    destructor Destroy; override;
  end;
  TWatch = class
    procedure Before(Sender: TObject);
    procedure After(Sender: TObject);
  end;
constructor TItem.Create(N: Integer);
begin inherited Create; ID := N end;
destructor TItem.Destroy;
begin Write(ID); inherited Destroy end;
procedure TWatch.Before(Sender: TObject);
begin Write('<',TStrings(Sender).Count) end;
procedure TWatch.After(Sender: TObject);
begin Write('>',TStrings(Sender).Count) end;
var A,B: TStringList; W: TWatch; Detached: TItem;
    Items: TObjectDynArray;
begin
  A := TStringList.Create(True);
  B := TStringList.Create;
  W := TWatch.Create;
  A.OnChanging := W.Before;
  A.OnChange := W.After;
  A.BeginUpdate;
  A.AddObject('%s',['c'],TItem.Create(3));
  A.InsertObject(0,'a',TItem.Create(1));
  A.InsertObject(1,'b',TItem.Create(2));
  A.EndUpdate;
  A.Move(2,0);
  A.Exchange(1,2);
  B.Assign(A);
  Items := B.ToObjectArray;
  if (Length(Items) <> 3) or (Items[1] <> A.Objects[1]) then Halt(1);
  WriteLn(' ',B.CommaText,' ',B.IndexOfObject(A.Objects[1]),' ',B.OwnsObjects);
  B.Free;
  A.Delete(0);
  Detached := TItem(A.Objects[0]);
  A.Objects[0] := TItem.Create(4);
  Detached.Free;
  A.Capacity := 1;
  A.Clear;
  A.AddObject('end',TItem.Create(5));
  A.Free;
  W.Free;
  WriteLn
end.
""", "<0>3<3>3<3>3 c,b,a 1 FALSE\n"
     "<33>2<2>221<14>0<0>15\n", flags=flags)


def test_strings_pairs(compiler, work):
    check(compiler, work, """
program Pairs;
{$mode delphi}
uses Classes;
var A: TStringList; Name,Value: string;
begin
  A := TStringList.Create;
  A.NameValueSeparator := ':';
  A.AddPair('Key','A:B').AddPair('flag','');
  A.Add('comment');
  A.GetNameValue(0,Name,Value);
  WriteLn(Name,' ',Value,' ',A.ContainsName('key'),' ',A.Contains('FLAG:'));
  A.ValueFromIndex[0] := 'replaced';
  A.CaseSensitive := True;
  WriteLn(A.CommaText,' ',A.IndexOfName('key'),' ',A.ValueFromIndex[2]);
  A.MissingNameValueSeparatorAction := mnvaName;
  WriteLn(A.Names[2],' ',A.ExtractName(A[0]));
  A.MissingNameValueSeparatorAction := mnvaError;
  try Value := A.ValueFromIndex[2] except on E:EStringListError do WriteLn(E.Message) end;
  A.ValueFromIndex[1] := '';
  A.Add('id:%d',[7]);
  WriteLn(A.CommaText);
  A.Free
end.
""", "Key A:B TRUE TRUE\n"
     "Key:replaced,flag:,comment -1 comment\n"
     "comment Key\n"
     "No name=value pair at position 2\n"
     "Key:replaced,comment,id:7\n")


def test_strings_encoding(compiler, work):
    for flags in ((), ("--separate",)):
        check(compiler, work, """
program LoadStrings;
{$mode objfpc}{$H+}
uses SysUtils, Classes;
var S: TStringList; M: TMemoryStream; Data: string;
begin
  S := TStringList.Create;
  M := TMemoryStream.Create;
  Data := #$EF#$BB#$BF'abc';
  M.WriteBuffer(Data[1],Length(Data));
  M.SaveToFile('text.txt');
  S.LoadFromFile('text.txt',TEncoding.ANSI);
  WriteLn(Length(S[0]),' ',Ord(S[0][1]));
  S.LoadFromFile('text.txt',TEncoding.UTF8);
  WriteLn(S[0]);
  M.Clear;
  Data := #$FF#$FE'a'#0#10#0'b'#0;
  M.WriteBuffer(Data[1],Length(Data));
  M.Position := 0;
  S.LoadFromStream(M);
  WriteLn(S.Count,' ',S[0],S[1]);
  M.Position := 2;
  S.LoadFromStream(M,TEncoding.Unicode);
  WriteLn(S.Count,' ',S[0],S[1]);
  S.Free; M.Free
end.
""", "6 239\nabc\n2 ab\n2 ab\n", flags=flags)


def test_strings_virtual_save(compiler, work):
    check(compiler, work, """
program SaveHooks;
{$mode objfpc}{$H+}
uses Classes;
type
  TListWriter = class(TStringList)
    procedure SaveToFile(const FileName: string); override;
    procedure SaveToStream(Stream: TStream); override;
  end;
procedure TListWriter.SaveToFile(const FileName: string);
begin WriteLn(FileName) end;
procedure TListWriter.SaveToStream(Stream: TStream);
begin WriteLn(Stream.Size) end;
var S: TStrings; Stream: TMemoryStream;
begin
  S := TListWriter.Create;
  Stream := TMemoryStream.Create;
  Stream.Size := 5;
  S.SaveToFile('virtual');
  S.SaveToStream(Stream);
  Stream.Free;
  S.Free
end.
""", "virtual\n5\n")


def test_strings_save_encoding(compiler, work):
    check(compiler, work, """
program SaveEncoding;
{$mode objfpc}{$H+}
uses cwstring, Classes, SysUtils;
var
  T: TStringList; M: TMemoryStream; E: TEncoding;
procedure Bytes;
var I: Integer;
begin
  Write(M.Size, ':');
  for I := 0 to M.Size-1 do Write(' ', PByte(M.Memory)[I]);
  WriteLn
end;
begin
  T := TStringList.Create;
  M := TMemoryStream.Create;
  T.Add('X');
  E := TEncoding.GetEncoding(1200);
  T.DefaultEncoding := E;
  E.Free;
  T.SaveToStream(M);
  Bytes;
  M.Clear;
  T.WriteBOM := True;
  T.SaveToStream(M,TEncoding.BigEndianUnicode);
  Bytes;
  T.WriteBOM := False;
  M.Position := 0;
  T.LoadFromStream(M);
  WriteLn(T.Encoding.CodePage, ' ', T.DefaultEncoding.CodePage, ' ', T.WriteBOM);
  M.Clear;
  T.SaveToStream(M);
  Bytes;
  T.Options := T.Options - [soPreserveBOM,soWriteBOM,soTrailingLineBreak];
  M.Position := 0;
  T.LoadFromStream(M);
  WriteLn(T.WriteBOM, ' ', T.Text);
  T.Free;
  M.Free
end.
""", "4: 88 0 10 0\n6: 254 255 0 88 0 10\n1201 1200 TRUE\n6: 254 255 0 88 0 10\nFALSE X\n")
