"""Behavior of the bundled Pascal units."""

import subprocess

from pascal.support import check


def test_system_rtl_helpers(compiler, work):
    check(compiler, work, """
program LibCases;
{$mode objfpc}{$H+}
uses SysUtils;
type TMask = (none, single, both);
var
  D,M,Y,W: Word;
  T: TDateTime;
  Method: TMethod;
  P: PMethod;
  Mask: TMask;
  Flags: TReplaceFlags;
  S: string;
begin
  Method.Data := @D;
  P := @Method;
  WriteLn(P^.Data = @D,' ',Align(PtrUInt(17),16),' ',PtrUInt(Align(Pointer(33),8)));
  WriteLn(WideCompareText('Hello','HELLO'),' ',WideSameStr('AB','ab'),' ',WideSameText('AB','ab'));
  S := 'ab';
  AppendStr(S,S);
  WriteLn(S,' ',UnicodeSameText(UTF8Decode('ÉCOLE'),UTF8Decode('école')),' ',
          UnicodeSameStr('AB','ab'),' ',UnicodeCompareText('B','aa') > 0);
  Mask := both;
  Flags := TReplaceFlags(Mask);
  WriteLn(SizeOf(Flags),' ',rfReplaceAll in Flags,' ',rfIgnoreCase in Flags);
  WriteLn(DecodeDateFully(EncodeDate(2024,2,29),Y,M,D,W),' ',Y,' ',M,' ',D,' ',W);
  WriteLn(DecodeDateFully(EncodeDate(2023,2,28),Y,M,D,W),' ',Y,' ',M,' ',D,' ',W);
  if FileAge('.',T) or (FileAge('.') <> -1) then Halt(1);
  if not FileAge(ParamStr(0),T) then Halt(2);
  WriteLn(T = FileDateToDateTime(FileAge(ParamStr(0))),' ',FileAge(ParamStr(0)+'.missing',T,False))
end.
""", """TRUE 32 40
0 FALSE TRUE
abab TRUE FALSE TRUE
4 FALSE TRUE
TRUE 2024 2 29 5
FALSE 2023 2 28 3
TRUE FALSE
""")


def test_rectangles(compiler, work):
    check(compiler, work, """
program Rectangles;
uses Types, Math;
var A,B: TRect; F: TRectF; P: TPoint; D: Double; S,T: TSize;
begin
  A := Types.Rect(1,2,8,9);
  B := Rect(4,5,10,12);
  if not IntersectRect(A,A,B) then Halt(1);
  P := A.TopLeft;
  if not PtInRect(A,P) or PtInRect(A,A.BottomRight) then Halt(2);
  WriteLn(P.X, ' ', P.Y, ' ', A.Width, ' ', A.Height);
  if not IntersectRect(F,A,RectF(3,6.5,7.25,10)) then Halt(3);
  if (F.Left<>4) or (F.Top<>6.5) or (F.Right<>7.25) or (F.Bottom<>9) then Halt(4);
  A.Intersect(Bounds(4,3,2,4));
  if A.IsEmpty or (A.CenterPoint.X <> 5) or (A.CenterPoint.Y <> 6) then Halt(5);
  B := Rect(4,5,6,7);
  if (A <> B) or (P <> B.TopLeft) then Halt(6);
  Inc(B.BottomRight.Y);
  if (A = B) or EqualRect(A,B) or (B.BottomRight = A.BottomRight) then Halt(7);
  S.cx := A.Width; S.cy := A.Height; T := S;
  if S <> T then Halt(8);
  Inc(T.cx);
  if S = T then Halt(9);
  D := EnsureRange(Hypot(3,4), 1.0, 4.25);
  WriteLn(Ceil(D), ' ', Floor(-D), ' ', Min(12,Max(1,-1)));
end.
""", "4 5 4 4\n5 -5 1\n")


def test_math_transcendentals(compiler, work):
    check(compiler, work, """
program Hyperbolic;
uses Math;
var S: Single; D, Small: Double; Bits: QWord;
begin
  S := 0.75;
  D := S;
  WriteLn(SizeOf(Sinh(S)), SizeOf(Cosh(S)), SizeOf(Tanh(S)),
          SizeOf(Sinh(D)), SizeOf(Cosh(D)), SizeOf(Tanh(D)));
  WriteLn(Round(Sinh(S)*1000), ' ', Round(Cosh(S)*1000), ' ', Round(Tanh(S)*1000));
  WriteLn(Round(ArSinh(Sinh(D))*100), ' ', Round(ArcCosh(Cosh(D))*100), ' ', Round(ArTanh(Tanh(D))*100));
  if (ArcSinh(D)<>ArSinh(D)) or (ArcTanh(D)<>ArTanh(D)) or (ArcCosh(D+1)<>ArCosh(D+1)) then Halt(1);
  if (Cot(D)<>Cotan(D)) or (Sec(D)<>Secant(D)) or (Csc(D)<>Cosecant(D)) then Halt(2);
  WriteLn(Round(Cotan(Pi/4)*100), ' ', Round(Secant(Pi/3)), ' ', Round(Cosecant(Pi/6)), ' ', Round(LogN(3,81)));
  Small := 1e-20;
  if (LnXP1(Small)<>Small) or (ExpM1(Small)<>Small) then Halt(3);
  Bits := QWord(1) shl 63;
  Move(Bits,D,8);
  D := Sinh(D);
  Move(D,Bits,8);
  WriteLn(Bits shr 63)
end.
""", "444888\n822 1295 635\n75 75 75\n100 2 2 4\n1\n")


def test_math_modes(compiler, work):
    check(compiler, work, """
program MathModes;
uses Math, BaseMath;
var Flags: TArithmeticExceptions; Bits: QWord; N,Z: Double;
begin
  Flags := GetExceptionMask;
  if Flags<>SetExceptionMask(exAllArithmeticExceptions) then Halt(1);
  if GetExceptionMask<>exAllArithmeticExceptions then Halt(2);
  Bits := $7FF8000000000000;
  Move(Bits,N,SizeOf(N));
  Z := 0;
  if not IsNaN(Min(Z,N)) or (Max(N,Z)<>0) then Halt(3);
  ClearExceptions(False);
  if GetExceptions<>[] then Halt(4);
  SetExceptionMask(Flags);
  WriteLn('ok')
end.
""", "ok\n")


def test_system_codepoints_and_errors(compiler, work):
    check(compiler, work, """
program Codes;
var Chars: UCS4String; P: PUCS4Char;
begin
  SetLength(Chars, 2);
  P := @Chars[1];
  P^ := High(UCS4Char);
  WriteLn(SizeOf(P^), ' ', Chars[1], ' ', SizeOf(TRuntimeError));
  WriteLn(RuntimeErrorExitCodes[reRangeError], ' ', RuntimeErrorExitCodes[reCodesetConversion])
end.
""", "4 1114111 4\n201 234\n")


def test_conversion(compiler, work):
    check(compiler, work, """
program Conversion;
uses SysUtils;
var N: Integer; S: string; W: UnicodeString;
begin
  if TryStrToInt('2147483648', N) then Halt(1);
  if StrToIntDef('12z', 9) <> 9 then Halt(2);
  S := Trim('  BaNaNa  ');
  WriteLn(StringReplace(S, 'na', 'K', [rfReplaceAll, rfIgnoreCase]));
  WriteLn(UpperCase(S), ' ', LowerCase(S), ' ', IntToHex(42,4));
  W := 'Ёж, ёж';
  if WideStringReplace(W,'ёж','fox',[rfIgnoreCase,rfReplaceAll]) <> 'fox, fox' then Halt(4);
  if WideLowerCase(W) <> 'ёж, ёж' then Halt(5);
  try
    N := StrToInt('x');
    Halt(3)
  except
    on E: EConvertError do WriteLn(IntToStr(StrToInt('$2A')))
  end
end.
""", "BaKK\nBANANA banana 002A\n42\n")


def test_format(compiler, work):
    check(compiler, work, """
program Formatting;
uses SysUtils;
begin
  WriteLn(Format('%s %.3d %5.2f %X %%', ['test', 7, 2.5, 255]));
  WriteLn(Format('%1:s %0:s', ['last', 'first']));
  try
    raise Exception.CreateFmt('error %d', [12])
  except
    on E: Exception do WriteLn(E.Message)
  end
end.
""", "test 007  2.50 FF %\nfirst last\nerror 12\n")


def test_list_bounds(compiler, work):
    check(compiler, work, """
program ListBounds;
uses Classes, SysUtils;
var L: TList; P: Pointer; I: Integer;
begin
  L := TList.Create;
  L.Insert(0, nil);
  for I := 1 to 4 do
    try
      case I of
        1: P := L[-1];
        2: L[1] := nil;
        3: L.Insert(2, nil);
        4: L.Delete(1)
      end;
      Halt(1)
    except
      on E: EListError do
        if E.Message <> 'List index out of bounds' then Halt(2)
    end;
  Writeln(L.Count);
  L.Free
end.
""", "1\n")


def test_lists(compiler, work):
    check(compiler, work, """
program Lists;
uses Classes, SysUtils, SyncObjs;
var A,B: Integer; L: TList; Lock: TCriticalSection; T: TThreadList;
begin
  L := TList.Create;
  Lock := TCriticalSection.Create;
  Lock.Enter;
  try
    if (L.First<>nil) or (L.Last<>nil) then Halt(3);
    A := 7; B := 8;
    L.Add(@A); L.Insert(0,@B);
    WriteLn(PInteger(L[0])^, ' ', PInteger(L.Last)^);
    L.Exchange(0,1);
    if L.Remove(@A) <> 0 then Halt(1);
    WriteLn(L.Count, ' ', PInteger(L.List^[0])^)
  finally
    Lock.Leave; Lock.Free;
    FreeAndNil(L)
  end;
  if L <> nil then Halt(2);
  T := TThreadList.Create;
  T.Add(@A);
  T.Add(@A);
  T.Duplicates := dupAccept;
  T.Add(@A);
  L := T.LockList;
  try
    if L.Count <> 2 then Halt(4)
  finally T.UnlockList end;
  T.Free
end.
""", "8 7\n1 8\n")


def test_name_value_pairs(compiler, work):
    check(compiler, work, """
program NamePairs;
uses Classes;
var L: TStrings;
begin
  L := TStringList.Create;
  L.Add('comment');
  L.Add('Mode=A=B');
  L.Values['flag'] := 'on';
  Writeln(L.IndexOfName('comment'),' ',L.Names[1],' ',L.Values['mode']);
  L.Values['MODE'] := 'quoted';
  L.Values['flag'] := '';
  L.Delete(0);
  Writeln(L.Count,' ',L[0]);
  L.NameValueSeparator := ':';
  L.Values['new'] := 'a:b';
  WriteLn(L.Names[1],' ',L.Values['NEW']);
  L.Free
end.
""", "-1 Mode A=B\n1 MODE=quoted\nnew a:b\n")


def test_output_alias(compiler, work):
    check(compiler, work, """
program TargetName;
uses Strings;
const Target = {$I %FPCTARGET%};
var F: Text; Buffer: array[0..20] of Char;
begin
  if Target <> {$I %FPCTARGETCPU%} then Halt(1);
  StrCopy(@Buffer[0],'end');
  {$I-}Rewrite(F);{$I+}
  if IOResult <> 102 then Halt(2);
  Assign(F,'');
  Rewrite(F);
  Write('end=');
  WriteLn(F,Strings.StrLen(@Buffer[0]));
  Close(F);
  WriteLn(Ord(StrEnd(@Buffer[0])^))
end.
""", "end=3\n0\n")
    # Pipes flush each Write. Redirecting both Text variables to a regular
    # file leaves Output buffered until after Close(F).
    redirected = work / "redirected.txt"
    with redirected.open("wb") as stream:
        subprocess.run([work / "app"], cwd=work, stdout=stream, check=True)
    assert redirected.read_bytes() == b"3\nend=0\n"


def test_streams(compiler, work):
    check(compiler, work, """
program Streams;
uses SysUtils, Classes;
var Lines: TStringList; A: TFileStream; B: TMemoryStream;
    Found: TRawByteSearchRec; S, Path: string;
begin
  if not ForceDirectories('nested/data') then Halt(1);
  Path := ChangeFileExt('nested/data/notes.raw','.txt');
  Lines := TStringList.Create;
  Lines.Text := 'alpha'#13#10'beta';
  Lines.SaveToFile(Path);
  Lines.Clear;
  Lines.LoadFromFile(Path);
  WriteLn(Lines.Count, ' ', Lines[1]);
  Lines.Free;
  A := TFileStream.Create(Path,fmOpenRead);
  B := TMemoryStream.Create;
  B.CopyFrom(A,0);
  A.Free;
  SetLength(S,B.Size);
  B.Position := 0;
  B.ReadBuffer(S[1],Length(S));
  B.Position := 6;
  Lines := TStringList.Create;
  Lines.LoadFromStream(B);
  if (Lines.Count<>1) or (Lines[0]<>'beta') then Halt(4);
  B.Clear;
  Lines.SaveToStream(B);
  if B.Size<>5 then Halt(5);
  Lines.Free;
  B.Free;
  Write(S);
  if FindFirst(ExtractFilePath(Path)+'*.txt',faAnyFile,Found) <> 0 then Halt(2);
  WriteLn(Found.Name, ' ', Found.Size);
  FindClose(Found);
  if not DeleteFile(Path) then Halt(3)
end.
""", "2 beta\nalpha\nbeta\nnotes.txt 11\n")


def test_raw_thread(compiler, work):
    check(compiler, work, """
program Events;
{$mode objfpc}
uses CThreads;
var E: PRTLEvent; T, ID: TThreadID; Data: LongInt;
function Worker(Param: Pointer): PtrInt;
begin
  RTLEventWaitFor(E);
  PLongInt(Param)^ := 42;
  Result := 17
end;
begin
  E := RTLEventCreate;
  RTLEventSetEvent(E);
  RTLEventSetEvent(E);
  if not RTLEventWaitFor(E, 10) then Halt(1);
  if RTLEventWaitFor(E, 1) then Halt(2);
  RTLEventSetEvent(E);
  RTLEventResetEvent(E);
  if RTLEventWaitFor(E, 1) then Halt(3);
  T := BeginThread(@Worker, @Data, ID);
  if (PtrUInt(T) = 0) or (T <> ID) or not IsMultiThread then Halt(4);
  ThreadSwitch;
  RTLEventSetEvent(E);
  WriteLn(WaitForThreadTerminate(T, 5000), ' ', Data);
  if CloseThread(T) <> 0 then Halt(5);
  RTLEventDestroy(E)
end.
""", "17 42\n")


def test_suspended_thread(compiler, work):
    source = """
program Deferred;
{$mode objfpc}
uses CThreads;
var A, B, ID, Seen: TThreadID; Runs: LongInt;
function Worker(Param: Pointer): PtrInt;
begin
  Seen := GetCurrentThreadID;
  InterlockedExchangeAdd(Runs, 1);
  Result := PtrInt(Param)
end;
begin
  A := BeginThread(@Worker, Pointer(11), ID, True);
  if (PtrUInt(A) = 0) or (A <> ID) then Halt(1);
  B := BeginThread(nil, 256*1024, @Worker, Pointer(17),
                   CREATE_SUSPENDED or STACK_SIZE_PARAM_IS_A_RESERVATION, ID);
  if (PtrUInt(B) = 0) or (B <> ID) or (A = B) then Halt(2);
  if KillThread(B) <> 0 then Halt(3);
  if ResumeThread(A) <> 1 then Halt(4);
  if ResumeThread(A) = 1 then Halt(5);
  if (WaitForThreadTerminate(A, 5000) <> 11) or (Seen <> A) then Halt(6);
  CloseThread(A);
  A := BeginThread(@Worker, Pointer(23), ID, DefaultStackSize);
  if (PtrUInt(A) = 0) or (WaitForThreadTerminate(A, 0) <> 23) then Halt(7);
  CloseThread(A);
  WriteLn(Runs)
end.
"""
    for flags in [(), ("--separate",)]:
        check(compiler, work, source, "2\n", flags=flags)


def test_show_exception(compiler, work):
    check(compiler, work, """
program ReportException;
uses SysUtils;
procedure Report(Msg: ShortString);
begin WriteLn('callback ', Msg) end;
var E: Exception;
begin
  E := EConvertError.Create('invalid value');
  ShowException(E, Pointer($1234));
  IsConsole := False;
  OnShowException := @Report;
  E.Message := 'invalid value.';
  ShowException(E, nil);
  E.Free
end.
""", "Exception at 0000000000001234: EConvertError:\ninvalid value.\n"
     "callback Exception at 0000000000000000: EConvertError:\ninvalid value.\n")


def test_raw_thread_exception(compiler, work):
    source = """
program ThreadError;
{$mode objfpc}
uses CThreads, SysUtils;
function Fail(Arg: Pointer): PtrInt;
begin
  raise Exception.Create('worker failed')
end;
begin
  WaitForThreadTerminate(BeginThread(@Fail), 0);
  Halt(1)
end.
"""
    for flags in [(), ("--separate",)]:
        check(compiler, work, source, status=217, stderr="Unhandled exception Exception: worker failed\n", flags=flags)


def test_current_thread_wrappers(compiler, work):
    source = """
program ThreadWrappers;
{$mode objfpc}{$H+}
uses cthreads, Classes, SysUtils;
var ParentThread: TThread; Failures,I: Integer; Before: PtrUInt;
    Workers: array[1..16] of TThreadID;
function Worker(Arg: Pointer): PtrInt;
var Me: TThread;
begin
  Me := TThread.CurrentThread;
  if (Me <> TThread.CurrentThread) or (Me.ThreadID <> GetCurrentThreadID) or
     (Me = ParentThread) or (ParentThread.ThreadID <> MainThreadID) then
    InterlockedIncrement(Failures);
  Result := 0
end;
begin
  ParentThread := TThread.CurrentThread;
  Before := GetFPCHeapStatus.CurrHeapUsed;
  for I := Low(Workers) to High(Workers) do begin
    Workers[I] := BeginThread(@Worker);
    if PtrUInt(Workers[I]) = 0 then Halt(1)
  end;
  for I := Low(Workers) to High(Workers) do begin
    if WaitForThreadTerminate(Workers[I], 5000) <> 0 then Halt(2);
    CloseThread(Workers[I])
  end;
  WriteLn(Failures,' ',GetFPCHeapStatus.CurrHeapUsed = Before)
end.
"""
    for flags in [(), ("--separate",)]:
        check(compiler, work, source, "0 TRUE\n", flags=flags)


def test_worker(compiler, work):
    check(compiler, work, """
program Workers;
uses cthreads, Classes, SysUtils;
type
  TWorker = class(TThread)
    Input: Integer;
    procedure Execute; override;
  end;
procedure TWorker.Execute;
begin
  if not IsMultiThread or (TThread.CurrentThread <> Self) or (GetCurrentThreadID = MainThreadID) then Halt(1);
  if Input < 0 then raise Exception.Create('background exception');
  ReturnValue := Input * 2
end;
var W: TWorker;
begin
  if (TThread.CurrentThread.ThreadID <> MainThreadID) or IsMultiThread then Halt(4);
  W := TWorker.Create(True);
  if not IsMultiThread or not InitMultiThreading then Halt(5);
  W.Input := 21;
  W.Start;
  WriteLn(W.WaitFor);
  if not W.Finished then Halt(2);
  W.Free;
  W := TWorker.Create(True);
  W.Input := -1;
  W.Start;
  W.WaitFor;
  if W.FatalException = nil then Halt(3);
  WriteLn(Exception(W.FatalException).Message);
  W.Free
end.
""", "42\nbackground exception\n")


def test_worker_auto_free(compiler, work):
    check(compiler, work, """
program Detached;
uses cthreads, Classes, SysUtils;
type TWorker = class(TThread)
  ShouldFail: Boolean;
  constructor Create(RaiseError: Boolean);
  destructor Destroy; override;
  procedure Execute; override;
end;
var Released, Errors, Tries: Integer;
constructor TWorker.Create(RaiseError: Boolean);
begin
  inherited Create(True);
  ShouldFail := RaiseError;
  FreeOnTerminate := True;
  Start
end;
procedure TWorker.Execute;
begin
  if ShouldFail then raise Exception.Create('background exception')
end;
destructor TWorker.Destroy;
begin
  if not FreeOnTerminate then Halt(1);
  if TThread.CurrentThread <> Self then Halt(2);
  if FatalException <> nil then InterlockedIncrement(Errors);
  inherited Destroy;
  InterlockedIncrement(Released)
end;
begin
  TWorker.Create(False);
  TWorker.Create(True);
  for Tries := 1 to 2000 do
  begin
    if InterlockedCompareExchange(Released, 0, 0) = 2 then Break;
    Sleep(1)
  end;
  WriteLn(Released, ' ', Errors)
end.
""", "2 1\n")


def test_dates_and_separators(compiler, work):
    check(compiler, work, """
program Dates;
uses SysUtils, DateUtils;
var D: TDateTime; Year,Month,Day: Word; Settings: TFormatSettings;
begin
  if TryEncodeDate(1900,2,29,D) then Halt(1);
  D := EncodeDate(2000,2,29) + EncodeTime(13,4,7,8);
  DecodeDate(D,Year,Month,Day);
  if (Year <> 2000) or (Month <> 2) or (Day <> 29) then Halt(2);
  WriteLn(FormatDateTime('yyyy-mm-dd hh:nn:ss.zzz',D));
  WriteLn(DateTimeToUnix(UnixToDateTime(-1)), ' ', CompareDateTime(D,UnixToDateTime(0)));
  Settings := DefaultFormatSettings;
  DecimalSeparator := ',';
  WriteLn(FloatToStrF(StrToFloat('1,25'),ffFixed,1,2));
  WriteLn(Round(StrToFloatDef('3.5',0,Settings)*10))
end.
""", "2000-02-29 13:04:07.008\n-1 1\n1,25\n35\n")


def test_system_routines(compiler, work):
    check(compiler, work, """program Routines;
{$mode objfpc}{$H+}
uses sysutils;
var f: text; s: string; i: longint; ss: shortstring; g: file;
begin
  writeln(hexstr(255,4),' ',octstr(8,4),' ',binstr(5,8),' ',hexstr($123456789ABCDEF0,16));
  writeln(hi(word($1234)),' ',lo(word($1234)),' ',swap(word($1234)),' ',swapendian(longint($12345678)));
  i:=$12345678; writeln(hi(i),' ',lo(i), ' ', rordword(i,8),' ',popcnt(dword(i)), ' ', beton(i));
  assign(f,'zz_q.txt'); rewrite(f); writeln(f,'hello'); close(f);
  rename(f,'zz_r.txt'); erase(f);
  {$I-} erase(f); {$I+} writeln(ioresult);
  {$I-} mkdir('nonexist/a'); {$I+} writeln(ioresult);
  try erase(f) except on e: einouterror do writeln(e.classname,' ',e.errorcode) end;
  ss := space(3); writeln('[',ss,']'); writeln(lowercase('ABC'), stringrefcount(s));
  i:=5; writeln(interlockedexchange(i,7),interlockedexchangeadd(i,2),i);
  writeln(length(utf8tostring('abc')));
  assign(g,'zz_s'); rewrite(g,1); blockwrite(g,i,4); blockwrite(g,i,4); seek(g,4); truncate(g); writeln(filesize(g)); close(g); erase(g);
end.
""", "00FF 0010 00000101 123456789ABCDEF0\n18 52 13330 2018915346\n4660 22136 2014458966 13 2018915346\n"
     "2\n2\nEInOutError 2\n[   ]\nabc0\n579\n3\n4\n")


def test_list_assign(compiler, work):
    check(compiler, work, """
{$mode objfpc}{$H+}
uses Classes;
var A, B, D: TList;
    Op: TListAssignOp;
procedure Dump;
var I: Integer;
begin
  for I:=0 to D.Count-1 do Write(PtrUInt(D[I]));
  WriteLn
end;
begin
  A:=TList.Create; B:=TList.Create; D:=TList.Create;
  A.Add(Pointer(1)); A.Add(Pointer(2)); A.Add(Pointer(2)); A.Add(Pointer(3)); A.Add(Pointer(1));
  B.Add(Pointer(2)); B.Add(Pointer(4)); B.Add(Pointer(4)); B.Add(Pointer(1));
  for Op:=Low(Op) to High(Op) do begin
    Write(Ord(Op),' ');
    D.Clear; D.Add(Pointer(7)); D.Assign(A,Op,B); Dump;
    D.Assign(A); D.Assign(B,Op); Dump
  end;
  D.Free; B.Free; A.Free
end.
""", "0 2441\n2441\n1 1221\n1221\n2 122314\n122314\n3 344\n344\n4 3\n3\n5 44\n44\n")


def test_owning_list_alias(compiler, work):
    check(compiler, work, """
program OwnedLists;
{$mode objfpc}{$H+}
uses Classes, Contnrs;
type
  TEntry = class
    destructor Destroy; override;
  end;
var A: TObjectList; B: TList; Freed: Integer;
destructor TEntry.Destroy;
begin Inc(Freed); inherited Destroy end;
begin
  A := TObjectList.Create(True);
  B := TList.Create;
  A.Add(TEntry.Create);
  B.Add(TEntry.Create);
  A.Assign(A,laOr,B);
  WriteLn(Freed,' ',A.Count,' ',A[0] = TObject(B[0]));
  A.Free;
  WriteLn(Freed);
  B.Clear;
  B.Add(Pointer(1));
  B.Assign(B);
  WriteLn(B.Count);
  B.Free
end.
""", "1 1 TRUE\n2\n0\n")


def test_safe_format(compiler, work):
    check(compiler, work, """
program Diagnostics;
uses SysUtils;
begin
  WriteLn(SafeFormat('n=%d',[12]));
  WriteLn(SafeFormat('n=%d',['xyz']));
  try
    raise Exception.CreateHelp('Failed',42)
  except
    on E: Exception do WriteLn(E.Message, ' ', E.HelpContext)
  end
end.
""", """n=12
Error "EConvertError" during format('n=%d',[{xyz}]) : Invalid argument index in format "n=%d"
Failed 42
""")


def test_list_callbacks(compiler, work):
    check(compiler, work, """
program Callbacks;
{$mode objfpc}{$H+}
uses SysUtils, Classes, RTLConsts;
type TCounter = class
    Sum: PtrInt;
    procedure Count(Data, Arg: Pointer);
  end;
procedure TCounter.Count(Data, Arg: Pointer);
begin Inc(Sum,PtrInt(Data)*PtrInt(Arg)) end;
procedure Echo(Data, Arg: Pointer);
begin Write(PtrUInt(Data)+PtrUInt(Arg),' ') end;
var L: TFPList; C: TCounter;
begin
  L := TFPList.Create;
  C := TCounter.Create;
  L.Add(Pointer(12)); L.Add(nil); L.Add(Pointer(33));
  L.ForEachCall(@Echo,Pointer(2));
  L.ForEachCall(@C.Count,Pointer(3));
  WriteLn(C.Sum);
  try TFPList.Error(SListIndexError,42)
  except on E: EListError do WriteLn(E.Message) end;
  C.Free;
  L.Free
end.
""", "14 35 135\nList index (42) out of bounds\n")


def test_sysutils_scalar_helpers(compiler, work):
    check(compiler, work, """
program ScalarHelpers;
{$mode objfpc}{$H+}
uses SysUtils;
var X: Double;
begin
  X := Double.Epsilon;
  WriteLn(X > 0, ' ', X < 1E-308, ' ', Double.MinValue = -Double.MaxValue);
  WriteLn(StrToTimeDef('13-20',-1,'-') = EncodeTime(13,20,0,0), ' ',
          StrToTimeDef('invalid',-1,'-') = -1)
end.
""", "TRUE TRUE TRUE\nTRUE TRUE\n")
