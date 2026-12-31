import os
import select
import subprocess
import termios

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


def test_keyboard_events(compiler, work):
    (work / "keys.pas").write_text("""
program Keys;
uses Keyboard;
var K: TKeyEvent;
begin
  InitKeyboard;
  K := PollKeyEvent;
  if (K = 0) or (K <> PollKeyEvent) or (K <> GetKeyEvent) then Halt(1);
  Write(GetKeyEventChar(TranslateKeyEvent(K)), ' ');
  K := TranslateKeyEvent(GetKeyEvent);
  if not IsFunctionKey(K) or (GetKeyEventCode(K) <> kbdUp) then Halt(2);
  Write(Ord(GetKeyEventChar(K)), ' ');
  K := TranslateKeyEvent(GetKeyEvent);
  if GetKeyEventCode(K) <> kbdDelete then Halt(3);
  Write(Ord(GetKeyEventChar(TranslateKeyEvent(GetKeyEvent))), ' ');
  Write(Ord(GetKeyEventChar(TranslateKeyEvent(GetKeyEvent))), ' ');
  PutKeyEvent(Ord('x'));
  WriteLn(GetKeyEventChar(GetKeyEvent), ' ', PollKeyEvent);
  DoneKeyboard
end.
""")
    subprocess.run([compiler, "-O3", "keys.pas", "-o", "keys"], cwd=work, check=True)
    data = b"a\x1b[A\x1b[3~\x7f\x1b"
    output = subprocess.check_output([work / "keys"], cwd=work, input=data, timeout=5)
    assert output == b"a 0 8 27 x 0\n", output


def test_keyboard_terminal(compiler, work):
    (work / "control.pas").write_text("""
program ControlKeys;
uses Crt;
begin
  if KeyPressed then Halt(1);
  WriteLn('ready');
  Flush(Output);
  WriteLn(Ord(ReadKey));
  WriteLn(Ord(ReadKey));
  Halt(7)
end.
""")
    subprocess.run([compiler, "-O3", "control.pas", "-o", "app"], cwd=work, check=True)
    master, slave = os.openpty()
    try:
        before = termios.tcgetattr(slave)
        with subprocess.Popen([work / "app"], cwd=work, stdin=slave, stdout=subprocess.PIPE) as p:
            try:
                assert select.select([p.stdout], [], [], 5)[0]
                assert p.stdout.readline() == b"ready\n"
                os.write(master, b"\x03\x11ab")
                output, _ = p.communicate(timeout=5)
                assert (p.returncode, output) == (7, b"3\n17\n"), (p.returncode, output)
            finally:
                if p.poll() is None:
                    p.kill()
        after = termios.tcgetattr(slave)
        flags = termios.ECHO | termios.ICANON | termios.ISIG | termios.IEXTEN
        assert before[0] == after[0] and before[3] & flags == after[3] & flags
    finally:
        os.close(master)
        os.close(slave)


def test_crt_window(compiler, work):
    check(compiler, work, """
program Viewport;
uses Crt;
begin
  Window(5, 2, 12, 4);
  if (WindMin <> 260) or (WindMax <> 779) then Halt(1);
  Write('123456789');
  if (WhereX <> 2) or (WhereY <> 2) then Halt(2);
  GotoXY(2, 3);
  WriteLn('a');
  if (WhereX <> 1) or (WhereY <> 3) then Halt(3);
  ClrScr;
  Write('xyz');
  ClrEol;
  Window(4, 3, 1, 1);
  if (WhereX <> 4) or (WhereY <> 1) then Halt(4)
end.
""", "123456789a\nxyz")


def test_video_buffer(compiler, work):
    check(compiler, work, """
program Display;
uses Video;
var M: TVideoMode; Last: Integer;
begin
  InitVideo;
  GetVideoMode(M);
  if not SetVideoMode(M) or (VideoBufSize <> M.Col*M.Row*2) then Halt(1);
  Last := M.Col*M.Row-1;
  if (VideoBuf^[0] <> $0720) or (VideoBuf^[Last] <> $0720) then Halt(2);
  SetCursorType(crBlock);
  SetCursorPos(4, 5);
  VideoBuf^[0] := Ord('X') or (Yellow shl 8);
  VideoBuf^[1] := $07C4;
  VideoBuf^[Last] := $0714;
  UpdateScreen(False);
  UpdateScreen(False);
  if OldVideoBuf^[Last] <> $0714 then Halt(3);
  if (GetCursorType <> crBlock) or (CursorX <> 4) or (CursorY <> 5) then Halt(4);
  DoneVideo;
  if (VideoBuf <> nil) or (OldVideoBuf <> nil) or (VideoBufSize <> 0) then Halt(5)
end.
""", "X─\n¶\n")
