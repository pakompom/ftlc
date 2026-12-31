from pascal.support import check, reject


def test_path_delimiters(compiler, work):
    check(compiler, work, """
program PathDelimiters;
uses SysUtils;
const Delims = '/'+DriveDelim;
begin
  if ExpandFileName('../child/', '/a/b') <> '/a/child/' then Halt(1);
  if ExpandFileName('/file', '/a/b') <> '/file' then Halt(2);
  if ExpandFileName('file', 'relative') <> 'relative/file' then Halt(3);
  if ExpandFileName('', '/a/b') <> '/a/b/' then Halt(4);
  WriteLn(Length(System.DriveSeparator),' ',Length(SysUtils.DriveDelim),
          ' ',Ord(SysUtils.PathSep),' ',Ord(System.ExtensionSeparator),' ',LastDelimiter(Delims,'foo/bar'))
end.
""", "0 0 58 46 4\n")


def test_temp_file_name(compiler, work):
    check(compiler, work, """
program NameOnly;
uses SysUtils;
var S: string;
begin
  if not CreateDir('test00000.tmp') then Halt(1);
  FileClose(FileCreate('test00001.tmp'));
  S := GetTempFileName('.', 'test');
  WriteLn(S, ' ', FileExists(S));
  WriteLn(ExtractFilePath(GetTempFileName) = GetTempDir)
end.
""", "./test00002.tmp FALSE\nTRUE\n")


def test_file_name_code_page(compiler, work):
    check(compiler, work, """
program FSPage;
{$mode objfpc}{$H+}
uses cwstring, SysUtils;
var W: UnicodeString; S: RawByteString; T: TSearchRec; U: UTF8String;
begin
  SetMultiByteFileSystemCodePage(1251); SetMultiByteRTLFileSystemCodePage(1251);
  W := WideChar(1040);
  S := ToSingleByteFileSystemEncodedFileName(W);
  WriteLn(StringCodePage(S), ' ', Ord(S[1]));
  SetMultiByteFileSystemCodePage(65001);
  S := ToSingleByteFileSystemEncodedFileName(S);
  WriteLn(StringCodePage(S), ' ', Length(S), ' ', Ord(S[1]), ' ', Ord(S[2]));
  if FindFirst(S, faAnyFile, T) <> 0 then Halt(1);
  WriteLn(StringCodePage(T.Name), ' ', Length(T.Name), ' ', Ord(T.Name[1]));
  FindClose(T);
  ChDir(S);
  GetDir(0,S); GetDir(0,U); GetDir(0,W);
  WriteLn(StringCodePage(S), ' ', Ord(S[Length(S)]), ' ', StringCodePage(U), ' ',
          Ord(W[Length(W)]), ' ', StringCodePage(GetCurrentDir))
end.
""", "1251 192\n65001 2 208 144\n1251 1 192\n1251 192 1251 1040 1251\n", files={"А/marker": ""})


def test_search_directory(compiler, work):
    # The fixture directory's UTF-8 bytes C2 A9 are also a valid CP1252 path.
    source = """
program SearchDirectory;
{$mode objfpc}{$H+}
uses cwstring, SysUtils;
var F: TUnicodeSearchRec; Pattern: UnicodeString; Size: Int64;
begin
  SetMultiByteFileSystemCodePage(1252);
  Pattern := WideChar($C2) + WideChar($A9) + '/*.txt';
  if FindFirst(Pattern,faAnyFile,F) <> 0 then Halt(1);
  ChDir('other');
  repeat
    Inc(Size,F.Size)
  until FindNext(F) <> 0;
  FindClose(F);
  WriteLn(Size)
end.
"""
    for flags in [(), ("--separate",)]:
        check(compiler, work, source, "5\n", flags=flags,
              files={"©/a.txt": "12", "©/b.txt": "345", "other/marker": ""})


def test_archive_metadata(compiler, work):
    check(compiler, work, """
program ArchiveMetadata;
{$mode objfpc}{$H+}
uses BaseUnix, SysUtils;
var H: THandle; Entry: TSearchRec; Stamp: TDateTime;
begin
  H := FileCreate('data');
  if H = feInvalidHandle then Halt(1);
  WriteLn(FileSetDate(H,Int64(1700000010)));
  if FileGetDate(H) <> 1700000010 then Halt(7);
  if not FileGetDate(H,Stamp) or (DateTimeToFileDate(Stamp) <> 1700000010) then Halt(8);
  if not FileGetDateUTC(H,Stamp) or (Round((Stamp-25569)*86400) <> 1700000010) then Halt(9);
  FileClose(H);
  if FileGetDate(feInvalidHandle,Stamp) then Halt(10);
  WriteLn(FileAge('data'), ' ', FileSetDate('missing',Int64(0)) <> 0);
  if FileSetDate('data',Int64(1700000020)) <> 0 then Halt(2);
  if FpChmod('data',&644) <> 0 then Halt(3);
  if FpSymLink(PAnsiChar('data'),PAnsiChar('link')) <> 0 then Halt(4);
  WriteLn(FileGetAttr('link') and faSymLink <> 0);
  if FindFirst('link',faAnyFile,Entry) <> 0 then Halt(5);
  WriteLn(Entry.Time, ' ', Entry.Attr and faSymLink = 0);
  FindClose(Entry);
  if FindFirst('link',faAnyFile or faSymLink,Entry) <> 0 then Halt(6);
  WriteLn(Entry.Size, ' ', Entry.Attr and faSymLink <> 0);
  FindClose(Entry)
end.
""", "0\n1700000010 TRUE\nTRUE\n1700000020 TRUE\n4 TRUE\n")


def test_stream_file_errors(compiler, work):
    check(compiler, work, """
program StreamErrors;
{$mode objfpc}{$H+}
uses Classes, SysUtils, RtlConsts;
const Name = 'missing/f%.txt';
begin
  try
    TFileStream.Create(Name,fmOpenRead).Free
  except
    on E: EFOpenError do WriteLn(E.Message = Format(SFOpenError,[Name]))
  end;
  try
    TFileStream.Create(Name,fmCreate).Free
  except
    on E: EFCreateError do WriteLn(E.Message = Format(SFCreateError,[Name]))
  end
end.
""", "TRUE\nTRUE\n")


def test_closed_file_changes(compiler, work):
    check(compiler, work, """
program FileChanges;
{$mode objfpc}{$H+}{$I-}
uses SysUtils;
var F: File; T: Text;
begin
  Erase(F);
  WriteLn(IOResult);
  Assign(F,'data.bin');
  Rewrite(F,1);
  Erase(F);
  WriteLn(IOResult,' ',FileExists('data.bin'));
  Close(F);
  Erase(F);
  WriteLn(IOResult,' ',FileExists('data.bin'));
  Assign(T,'before.txt');
  Rewrite(T);
  Write(T,'pending');
  Rename(T,'after.txt');
  WriteLn(IOResult,' ',FileExists('before.txt'),' ',FileExists('after.txt'));
  Close(T);
  Rename(T,'after.txt');
  WriteLn(IOResult,' ',FileExists('before.txt'),' ',FileExists('after.txt'));
  Erase(T);
  WriteLn(IOResult,' ',FileExists('after.txt'))
end.
""", "102\n102 TRUE\n0 FALSE\n102 TRUE FALSE\n0 FALSE TRUE\n0 FALSE\n")


def test_pipe_output(compiler, work):
    # Output and StdOut have separate buffers connected to the same pipe.
    # Their writes must reach the reader in program order.
    check(compiler, work, """
program PipeOutput;
{$mode objfpc}{$H+}
var F: Text;
begin
  Write('a');
  Write(StdOut,'b');
  Write('c');
  WriteLn(StdOut,'d');
  Flush(Output);
  Flush(StdOut);
  Assign(F,'regular.txt');
  Rewrite(F);
  Write(F,'abc');
  WriteLn(TextRec(F).BufPos);
  Close(F)
end.
""", "abcd\n3\n")


def test_redirected_standard_files(compiler, work):
    files = {"source.txt": "line\n", "redirect.pas": """
unit Redirect;
interface
implementation
initialization
  Assign(StdIn, 'source.txt');
  Reset(StdIn);
  Assign(Output, 'sink.txt');
  Rewrite(Output);
finalization
  Write('end');
  Close(StdIn)
end.
"""}
    for flags in ((), ("--separate",)):
        check(compiler, work, """
program Redirected;
uses Redirect;
var S: string;
begin
  ReadLn(S);
  Write(S, ' ');
  WriteLn(StdOut, Eof)
end.
""", "TRUE\n", files=files, flags=flags)
        assert (work / "sink.txt").read_text() == "line end"


def test_output_driver(compiler, work):
    check(compiler, work, """
program Redirect;
{$mode objfpc}{$H+}
uses SysUtils;
procedure Open(var F: TTextRec);
begin F.UserData[1] := 0 end;
procedure Drain(var F: TTextRec);
var I: Integer;
begin
  if F.BufPos = 0 then Exit;
  Inc(F.UserData[1]);
  Write(StdOut, F.UserData[1], ':');
  for I := 0 to F.BufPos-1 do Write(StdOut, F.BufPtr^[I]);
  F.BufPos := 0
end;
procedure Fail(var F: TTextRec);
begin InOutRes := 101 end;
var Code: Word;
begin
  with TextRec(Output) do begin
    Mode := fmClosed;
    OpenFunc := @Open;
    InOutFunc := @Drain;
    FlushFunc := @Drain;
    CloseFunc := nil;
    Name[0] := #0
  end;
  Rewrite(Output);
  Write('a', 'b');
  WriteLn(3:4);
  TextRec(Output).FlushFunc := @Fail;
  {$I-}Write('!');{$I+}
  Code := IOResult;
  WriteLn(StdOut,Code);
  Flush(Output);
  WriteLn(StdOut)
end.
""", "1:ab2:   3\n101\n3:!\n")


def test_text_file_reuses_stdin(compiler, work):
    check(compiler, work, """
program ReusedDescriptor;
{$mode objfpc}{$H+}
uses SysUtils;
var F: Text; H: THandle; Line: string;
begin
  FileClose(0);
  AssignFile(F, 'named.txt');
  Rewrite(F);
  WriteLn(F, 'hello');
  CloseFile(F);
  Reset(F);
  ReadLn(F, Line);
  CloseFile(F);
  H := FileOpen('named.txt',fmOpenRead);
  WriteLn(H,' ',Line);
  FileClose(H)
end.
""", "0 hello\n")


def test_text_driver(compiler, work):
    # The CR/LF pair straddles a refill boundary. Flush and Close call InOut,
    # whereas each Write and WriteLn ends with a call to FlushFunc.
    source = """
program Driver;
{$mode objfpc}{$H+}
var Calls, Data, S: AnsiString; F: Text; N: Integer; Storage: array[0..2] of Char;
procedure Open(var T: TextRec);
begin
  if T.Mode=fmInput then Calls := Calls + 'r' else Calls := Calls + 'w';
  T.UserData[1] := 0
end;
procedure InOut(var T: TextRec);
var I: Integer;
begin
  if T.Mode=fmInput then begin
    T.BufPos := 0;
    T.BufEnd := 0;
    while (T.UserData[1]<Length(Data)) and (T.BufEnd<T.BufSize) do begin
      Inc(T.UserData[1]);
      T.BufPtr^[T.BufEnd] := Data[T.UserData[1]];
      Inc(T.BufEnd)
    end
  end else begin
    Calls := Calls + 'o';
    for I := 0 to T.BufPos-1 do Data := Data + T.BufPtr^[I];
    T.BufPos := 0
  end
end;
function Finish(var T: TextRec): Integer;
begin Calls := Calls + '!'; Result := 0 end;
procedure Done(var T: TextRec);
begin Calls := Calls + 'c' end;
begin
  Assign(F,'');
  with TextRec(F) do begin
    OpenFunc := @Open;
    InOutFunc := @InOut;
    FlushFunc := @Finish;
    CloseFunc := @Done;
    LineEnd := #13#10
  end;
  SetTextBuf(F,Storage);
  Rewrite(F);
  Write(F,17,' x');
  WriteLn(F,'yz');
  Flush(F);
  WriteLn(F,'z');
  Close(F);
  SetTextBuf(F,Storage,2);
  Reset(F);
  ReadLn(F,N,S);
  WriteLn(N,':',S,':',Eof(F));
  ReadLn(F,S);
  WriteLn(S,':',Eof(F));
  Close(F);
  WriteLn(Calls)
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "17: xyz:FALSE\nz:TRUE\nwo!o!o!ocrc\n", flags=flags)


def test_typed_files(compiler, work):
    source = """
program TypedFiles;
{$mode objfpc}{$H+}
type
  TPair = packed record X: Word; C: Char end;
  TPairs = file of TPair;
var
  G: TPairs;
  H: file of Char;
  R,Q: TPair;
  C: Char;
  Code: Word;
procedure Test(var F: TPairs);
begin
  Assign(F,'pair.bin');
  Rewrite(F);
  R.X:=40000; R.C:='a'; Write(F,R);
  R.X:=1200; R.C:='b'; Write(F,R);
  WriteLn(FilePos(F),' ',FileSize(F),' ',Eof(F));
  Seek(F,0);
  Read(F,R,Q);
  WriteLn(R.X,' ',R.C,' ',Q.X,' ',Q.C);
  {$I-}Read(F,R);{$I+}
  Code := IOResult;
  WriteLn(Code,' ',R.X);
  Seek(F,1); Truncate(F); WriteLn(FileSize(F));
  Close(F);
  Rename(F, 'pair2.bin');
  Reset(F); Read(F,R); WriteLn(R.X,' ',Eof(F)); Close(F);
  Erase(F)
end;
begin
  Test(G);
  Assign(H,'char.bin'); Rewrite(H); Write(H,'z',#0,#10); Close(H);
  Reset(H); Read(H,C); WriteLn(C,' ',FileSize(H),' ',FilePos(H)); Close(H)
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "2 2 TRUE\n40000 a 1200 b\n100 40000\n1\n40000 TRUE\nz 3 1\n", flags=flags)
        assert (work / "char.bin").read_bytes() == b"z\0\n"


def test_typed_file_width(compiler, work):
    check(compiler, work, """
program Records;
type TWords = file of Word;
var F: array[0..1] of TWords; Values: array[0..3] of Word; Calls: Integer; N: LongInt;
function Index: Integer;
begin Inc(Calls); Result := 0 end;
procedure Select(var Data: File);
begin Seek(Data,1) end;
begin
  Assign(F[0],'data.bin');
  Rewrite(F[0]);
  Write(F[Index],2,510,2000);
  WriteLn(Calls,' ',FileSize(F[0]),' ',FilePos(F[0]));
  Seek(F[0],0);
  Read(F[Index],Values[0],Values[Values[0]]);
  WriteLn(Calls,' ',Values[0],' ',Values[2]);
  Select(F[0]);
  BlockRead(F[0],Values,4,N);
  WriteLn(N,' ',Values[0],' ',Values[1],' ',Eof(F[0]));
  Close(F[0]);
  Reset(F[0],1);
  Read(F[0],Values[3]);
  WriteLn(Values[3],' ',FileSize(F[0]),' ', FilePos(F[0]));
  Close(F[0])
end.
""", "1 3 3\n2 2 510\n2 510 2000 TRUE\n2 6 2\n")


def test_typed_file_checks(compiler, work):
    reject(compiler, work, "type R=record S:AnsiString end; var F:file of R; begin end.", "managed values")
    prefix = "var F:file of Byte; G:file of Word; N:Word; begin "
    for statement, error in [
        ("F:=G", "incompatible types"),
        ("Read(F,N)", "variable of type 'byte'"),
        ("Write(F,N:5)", "cannot format"),
        ("WriteLn(F,N)", "requires a text file"),
    ]:
        reject(compiler, work, prefix + statement + " end.", error)


def test_file_line_endings(compiler, work):
    source = """
program Endings;
var F: Text;
begin
  DefaultTextLineBreakStyle := tlbsCRLF;
  AssignFile(F,'endings.txt');
  DefaultTextLineBreakStyle := tlbsLF;
  Rewrite(F);
  WriteLn(F,'one');
  SetTextLineEnding(F,#13);
  WriteLn(F,'two');
  SetTextLineEnding(F,'abcd');
  WriteLn(F,'three');
  SetTextLineEnding(F,'');
  WriteLn(F,'four');
  Close(F)
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, flags=flags)
        assert (work / "endings.txt").read_bytes() == b"one\r\ntwo\rthreeabcfour"


def test_text_code_page(compiler, work):
    check(compiler, work, """
program Encoding;
{$mode objfpc}{$H+}
uses CWString;
var F: Text; A: RawByteString; W: UnicodeString; C: AnsiChar;
begin
  SetMultiByteConversionCodePage(CP_UTF8);
  SetLength(A, 1);
  A[1] := AnsiChar(192);
  SetCodePage(A, 1251, False);
  AssignFile(F, 'encoded.txt');
  SetTextCodePage(F, CP_UTF8);
  Rewrite(F);
  WriteLn(F, A:2);
  SetTextCodePage(F, 1251);
  WriteLn(F, WideChar(1040));
  WriteLn(F, UTF8Encode(WideChar(1040)));
  Close(F);
  Reset(F);
  WriteLn(GetTextCodePage(F));
  SetTextCodePage(F, CP_ACP);
  ReadLn(F, W);
  WriteLn(GetTextCodePage(F), ' ', Length(W), ' ', Ord(W[2]));
  ReadLn(F, C);
  SetTextCodePage(F, 1251);
  ReadLn(F, A);
  WriteLn(Ord(C), ' ', Length(A), ' ', Ord(A[1]), ' ', Ord(A[2]));
  Close(F)
end.
""", "1251\n65001 2 1040\n192 2 208 144\n")


def test_file_record(compiler, work):
    check(compiler, work, """
program FileState;
{$mode objfpc}{$H+}
uses SysUtils;
var F: File of Word; W: Word;
begin
  AssignFile(F, 'sample.dat');
  with TFileRec(F) do
    WriteLn(SizeOf(F), ' ', Mode = fmClosed, ' ', RecSize, ' ', Ord(Name[0]), ' ', FullName = nil);
  Rewrite(F);
  Write(F, 54321);
  CloseFile(F);
  FileMode := 0;
  Reset(F);
  with TFileRec(F) do
  begin
    if FileRead(Handle,W,SizeOf(W)) <> SizeOf(W) then Halt(1);
    WriteLn(Mode = fmInput, ' ', RecSize, ' ', W, ' ', FilePos(F))
  end;
  CloseFile(F);
  Erase(F)
end.
""", "632 TRUE 0 115 TRUE\nTRUE 2 54321 1\n")
