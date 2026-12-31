from pascal.support import check


def test_crt_colors(compiler, work):
    # Redirected output contains the text without terminal control codes.
    check(compiler, work, """
program Palette;
uses Crt;
begin
  Write(TextAttr, ' ');
  TextColor(White);
  TextBackground(Red);
  Write(TextAttr, ' ');
  TextBackground(Blue + 8);
  TextColor(White + Blink);
  Write(TextAttr, ' ');
  LowVideo;
  Write(TextAttr, ' ');
  HighVideo;
  Write(TextAttr, ' ');
  TextColor(Yellow);
  Write(TextAttr, ' ');
  NormVideo;
  WriteLn(TextAttr)
end.
""", "7 79 159 151 159 30 7\n")


def test_dos_search(compiler, work):
    check(compiler, work, """
program Search;
uses SysUtils, Dos;
var
  F: SearchRec;
  D: DirStr;
  N: NameStr;
  E: ExtStr;
  T: DateTime;
  Stamp: LongInt;
  Count, Total: Integer;
begin
  FSplit('data/sub.name.txt', D, N, E);
  WriteLn(D, ' ', N, ' ', E);
  WriteLn(FSearch('b.txt', 'no;data'));
  FindFirst('data/*.txt', 0, F);
  while DosError = 0 do begin
    Inc(Count);
    Inc(Total, F.Size);
    FindNext(F)
  end;
  FindClose(F);
  WriteLn(Count, ' ', Total, ' ', DosError);
  FindFirst('data/b.txt', AnyFile, F);
  WriteLn(F.Name, ' ', F.Size, ' ', DosError);
  FindNext(F);
  WriteLn(DosError);
  FindClose(F);
  FindFirst('data/nothing', AnyFile, F);
  WriteLn(DosError);
  FindFirst('data', Directory, F);
  if (DosError <> 0) or (F.Attr and Directory = 0) then Halt(1);
  FindClose(F);
  T.Year := 2050; T.Month := 4; T.Day := 15;
  T.Hour := 19; T.Min := 31; T.Sec := 27;
  PackTime(T, Stamp);
  UnpackTime(Stamp, T);
  WriteLn(T.Year, '/', T.Month, '/', T.Day, ' ', T.Hour, ':', T.Min, ':', T.Sec);
  WriteLn(GetAppConfigDir(True))
end.
""", "data/ sub.name .txt\ndata/b.txt\n2 5 18\nb.txt 3 0\n18\n18\n2050/4/15 19:31:26\n/etc/app/\n",
          files={"data/a.txt": "12", "data/b.txt": "345", "data/.hidden.txt": "6"})
