import shutil
import subprocess
from pathlib import Path

from pascal.support import check, reject
from separate_support import macos, only


def test_cmem(compiler, work):
    check(compiler, work, """
program Heap;
uses CMem;
var P: PByte;
begin
  P := CAlloc(4, SizeOf(Byte));
  Write(P[3], ' ');
  P[1] := 42;
  P := ReAlloc(P, 48);
  WriteLn(P[1], ' ', MSize(P) >= 48);
  FreeMem(P);
  GetMem(P, 8);
  CMem.Free(P);
  P := Malloc(1);
  CMem.Free(P)
end.
""", "0 42 TRUE\n")


def test_native_import_name(compiler, work):
    source = """
program ImportName;
{$mode objfpc}{$H+}
function FormatBuf(Buf: PChar; N: SizeUInt; Fmt: PChar): LongInt; cdecl; varargs;
  external name 'snprintf';
var Buf: array[0..15] of Char; Fmt: AnsiString; N: Integer;
begin
  Fmt := '%04d';
  N := FormatBuf(@Buf[0], Length(Buf), PChar(Fmt), 31);
  WriteLn(N, ' ', PChar(@Buf[0]))
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "4 0031\n", flags=flags)


def test_aligned_memory(compiler, work):
    check(compiler, work, """
program Aligned;
var Buf: array[0..63] of Byte; P: PIntegerArray;
begin
  P := PIntegerArray(Align(Pointer(@Buf[1]), 32));
  Prefetch(P^[2]);
  P^[2] := 17;
  WriteLn(PtrUInt(P) mod 32, ' ', P^[2], ' ', Align(PtrUInt(19), 3))
end.
""", "0 17 21\n")


def test_native_import_data(compiler, work):
    source = """
program ImportData;
uses Streams;
begin
  WriteLn(Descriptor(CInput), ' ', Descriptor(COutput))
end.
"""
    streams = """
unit Streams;
interface
var CInput: Pointer; external 'c' name 'stdin';
    COutput: Pointer; external 'c' name 'stdout';
function Descriptor(F: Pointer): LongInt; cdecl; external 'c' name 'fileno';
implementation
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "0 1\n", flags=flags, files={"Streams.pas": streams})


def test_native_array_label(compiler, work):
    # A byte at a linker label and the C array behind it share storage.
    source = """
program ImportArray;
var First: Byte; external name 'payload';
function Change: LongInt; cdecl; external name 'change';
begin
  WriteLn(First, ' ', PByte(@First)[1]);
  First := 11;
  WriteLn(Change);
  WriteLn(First)
end.
"""
    files = {"data.c": """
unsigned char payload[] = {7, 9};
int change(void) {
    int result = payload[0] + payload[1];
    payload[0] = 42;
    return result;
}
"""}
    for flags in (("data.c",), ("--separate", "data.c")):
        check(compiler, work, source, "7 9\n20\n42\n", flags=flags, files=files)


def test_variadic_conversion(compiler, work):
    source = """
program Varargs;
{$mode objfpc}{$H+}
function Print(Fmt: PChar): LongInt; cdecl; varargs; external name 'printf';
const LabelText = 'size';
var N: LongInt; Name: array[0..7] of Char;
begin
  N := 258;
  Name := 'file';
  Print('%s %s%c %d %s'#10, 'first', LabelText, ':', Byte(N), Name)
end.
"""
    for mode in ((), ("--separate",)):
        check(compiler, work, source, "first size: 2 file\n", flags=mode)
    reject(compiler, work, source.replace("array[0..7] of Char", "AnsiString"), "incompatible types")


@only(shutil.which("c++"))
def test_host_cpp(compiler, work):
    # Compile emitted text against the host headers and C++ runtime.
    (work / "native.pas").write_text("""
program Native;
uses BaseUnix, Unix, UnixType, Math;
type
  TCallback = function: Integer;
  TFlags = set of 8..15;
  TStorage = record case Boolean of False: (Flags: TFlags); True: (Price: Currency) end;
function Answer: Integer;
begin Result := 42 end;
procedure Run(P: Pointer);
var Callback: TCallback;
begin
  Callback := TCallback(P);
  Writeln(Callback())
end;
var Info: utsname; Data: TStorage; Flags: set of Byte; H: TFPCHeapStatus;
begin
  H := GetFPCHeapStatus;
  if H.CurrHeapUsed > H.MaxHeapUsed then Halt(1);
  if FpUname(Info) <> 0 then Halt(2);
  SetExceptionMask(GetExceptionMask);
  Data.Flags := [9];
  Flags := Data.Flags;
  if Flags <> [9] then Halt(3);
  Data.Price := 2.5;
  if (SizeOf(Data) <> 8) or (Data.Price <> 2.5) then Halt(4);
  Run(@Answer)
end.
""")
    subprocess.run([compiler, "--emit-cpp", "native.pas", "-o", "native.cpp"], cwd=work, check=True)
    command = ["c++", "-std=c++23", "native.cpp", "-o", "native"]
    if not macos:
        command += ["-ldl", "-pthread"]
    subprocess.run(command, cwd=work, check=True)
    assert subprocess.check_output([work / "native"], cwd=work, text=True) == "42\n"


def test_unix_io(compiler, work):
    check(compiler, work, """
program FileLock;
uses BaseUnix, Unix, UnixType;
var Fd, Other: Integer;
    Value, ReadBack: Cardinal;
    N: size_t;
    Info: utsname;
begin
  Fd := FpOpen('data', O_CREAT or O_RDWR or O_TRUNC, &600);
  if Fd < 0 then Halt(1);
  if FpFlock(Fd, LOCK_EX or LOCK_NB) <> 0 then Halt(2);
  Other := FpOpen('data', O_RDWR);
  if Other < 0 then Halt(3);
  if FpFlock(Other, LOCK_EX or LOCK_NB) = 0 then Halt(4);
  if FpClose(Other) <> 0 then Halt(5);
  Value := 437;
  N := SizeOf(Value);
  if FpWrite(Fd, Value, N) <> N then Halt(6);
  if FpLSeek(Fd, 0, SEEK_SET) <> 0 then Halt(7);
  if FpRead(Fd, ReadBack, N) <> N then Halt(8);
  if FpClose(Fd) <> 0 then Halt(9);
  if FpUnlink('data') <> 0 then Halt(10);
  if FpUname(Info) <> 0 then Halt(11);
  if Info.release[0] = #0 then Halt(12);
  if GetHostName <> PAnsiChar(@Info.nodename[0]) then Halt(13);
  Writeln(ReadBack)
end.
""", "437\n")


@only(macos)
def test_sysctl(compiler, work):
    check(compiler, work, """
program Kernel;
uses SysCtl, UnixType;
var Buffer: array[0..255] of AnsiChar;
    N: size_t;
begin
  N := SizeOf(Buffer);
  if FpSysCtlByName('kern.osrelease', @Buffer, @N, nil, 0) <> 0 then Halt(1);
  if (N < 2) or (Buffer[0] = #0) then Halt(2);
  WriteLn(Ord(Buffer[N-1]))
end.
""", "0\n")


def test_dynlibs(compiler, work):
    lib = "libprobe.dylib" if macos else "libprobe.so"
    flags = ["-dynamiclib"] if macos else ["-fPIC", "-shared"]
    (work / "probe.c").write_text("""
#include <fenv.h>
__attribute__((constructor)) static void init(void) { fesetround(FE_DOWNWARD); }
int twice(int value) { return 2 * value; }
""")
    subprocess.run(["cc", *flags, "probe.c", "-o", lib], cwd=work, check=True)
    check(compiler, work, """
program Loader;
{$mode delphi}
uses DynLibs, CTypes, Math;
type TOperation = function(Value: cint): cint; cdecl;
var Handle: TLibHandle;
    Twice: TOperation;
begin
  SetRoundMode(rmNearest);
  Handle := SafeLoadLibrary(ParamStr(1));
  if GetRoundMode <> rmNearest then Halt(8);
  if Handle = NilHandle then Halt(1);
  Twice := TOperation(GetProcedureAddress(Handle, 'twice'));
  if not Assigned(Twice) then Halt(2);
  Writeln(Twice(21));
  if not UnloadLibrary(Handle) then Halt(3);
  Handle := LoadLibrary(ParamStr(1));
  if Handle = NilHandle then Halt(4);
  @Twice := nil;
  if Assigned(Twice) then Halt(5);
  @Twice := GetProcAddress(Handle, 'twice');
  if not Assigned(Twice) then Halt(6);
  Writeln(Twice(12));
  if not FreeLibrary(Handle) then Halt(7)
end.
""", "42\n24\n", args=("./" + lib,), flags=() if macos else ("-ldl",))


def test_vorbis_layout(compiler, work):
    # Compare the LP64 layouts against the C ABI, without requiring the
    # optional decoder library to be installed on the test machine.
    check(compiler, work, """
program Layout;
uses CTypes, Vorbis;
begin
  Writeln(SizeOf(cint), ' ', SizeOf(clong), ' ', SizeOf(csize_t));
  Writeln(SizeOf(ov_callbacks), ' ', SizeOf(vorbis_info), ' ', SizeOf(OggVorbis_File))
end.
""", "4 8 8\n32 56 944\n", flags=("-Fu", Path(__file__).resolve().parents[2] / "packages/vorbis"))


def test_heap_status(compiler, work):
    check(compiler, work, """
program Blocks;
var P: Pointer;
    Data: array of Byte;
    Initial, During, After: TFPCHeapStatus;
begin
  Initial := GetFPCHeapStatus;
  GetMem(P, 1024);
  ReallocMem(P, 8192);
  SetLength(Data, 4096);
  During := GetFPCHeapStatus;
  FreeMem(P);
  SetLength(Data, 0);
  After := GetFPCHeapStatus;
  if During.CurrHeapUsed < Initial.CurrHeapUsed + 12288 then Halt(1);
  if After.CurrHeapUsed <> Initial.CurrHeapUsed then Halt(2);
  if After.MaxHeapUsed < During.CurrHeapUsed then Halt(3);
  Writeln(After.CurrHeapSize - After.CurrHeapUsed - After.CurrHeapFree)
end.
""", "0\n")


def test_unix_timeval(compiler, work):
    check(compiler, work, """
program WallClock;
uses Unix;
var Now: TimeVal; P: PTimeVal;
begin
  P := @Now;
  if FpGetTimeOfDay(P,nil) <> 0 then Halt(1);
  if (Now.tv_sec <= 0) or (Now.tv_usec < 0) or (Now.tv_usec >= 1000000) then Halt(2);
  WriteLn(SizeOf(TTimeVal), ' ', SizeOf(Now.tv_sec), ' ', SizeOf(Now.tv_usec))
end.
""", "16 8 4\n" if macos else "16 8 8\n")


def test_runtime_target_symbols(compiler, work):
    # Select portable code in application units without changing BaseUnix.Stat.
    source = """
program Portable;
uses BaseUnix;
var Info: Stat;
begin
  {$if defined(CPUX86_64) or defined(DARWIN)}
  Halt(1);
  {$endif}
  if FpStat('.', Info) <> 0 then Halt(2);
  WriteLn(FpS_ISDIR(Info.st_mode))
end.
"""
    for mode in ((), ("--separate",)):
        check(compiler, work, source, "TRUE\n", flags=(*mode, "-UCPUX86_64", "-UDarwin"))


def test_unix_stat(compiler, work):
    (work / "link").symlink_to("data")
    check(compiler, work, """
program FileInfo;
uses BaseUnix;
var Info: Stat; Fd: Integer;
begin
  if (FpStat('missing', Info) <> -1) or (FpGetErrno = 0) then Halt(1);
  if (FpStat('link', Info) <> 0) or not FpS_ISREG(Info.st_mode) then Halt(2);
  WriteLn(Info.st_size, ' ', Info.st_nlink, ' ', Ord(Info.st_mtime > 0));
  if (FpLStat(AnsiString('link'), Info) <> 0) or not FpS_ISLNK(Info.st_mode) then Halt(3);
  WriteLn(Info.st_size, ' ', FpReadLink('link'));
  if (FpStat(AnsiString('.'), Info) <> 0) or not FpS_ISDIR(Info.st_mode) then Halt(4);
  if (FpLStat(AnsiString('link'), @Info) <> 0) or not FpS_ISLNK(Info.st_mode) then Halt(6);
  Fd := FpOpen('data', O_RDONLY);
  if (Fd < 0) or (FpFStat(Fd,Info) <> 0) or (Info.st_size <> 3) then Halt(5);
  FpClose(Fd)
end.
""", "3 1 1\n4 data\n", files={"data": "xyz"})


def test_unix_fdset(compiler, work):
    check(compiler, work, """
program NetworkOrder;
uses Sockets, BaseUnix;
var Fds: TFDSet; I: Integer;
begin
  if FpFD_ZERO(Fds) <> 0 then Halt(1);
  for I := 0 to 1023 do
    if I mod 3 = 0 then
      if FpFD_SET(I, Fds) <> 0 then Halt(2);
  for I := 0 to 1023 do
    if FpFD_ISSET(I, Fds) <> Ord(I mod 3 = 0) then Halt(3);
  if FpFD_CLR(1023, Fds) <> 0 then Halt(4);
  if FpFD_ISSET(1023, Fds) <> 0 then Halt(5);
  WriteLn(SizeOf(Fds), ' ', FpFD_SET(-1, Fds), ' ', FpFD_CLR(1024, Fds), ' ', FpFD_ISSET(1024, Fds));
  WriteLn(HToNS($1234), ' ', NToHL($12345678));
  WriteLn(NToHS(HToNS($ABCD)), ' ', HToNL(NToHL($ABCD1234)))
end.
""", "128 -1 -1 -1\n13330 2018915346\n43981 2882343476\n")


def test_pascal_link_libraries(compiler, work):
    for name, value in (("first", 25), ("second", 42)):
        lib = "lib" + name + (".dylib" if macos else ".so")
        flags = ["-dynamiclib", "-Wl,-install_name,@rpath/" + lib] if macos else ["-shared", "-fPIC"]
        (work / "value.c").write_text(f"int answer(void) {{ return {value}; }}")
        subprocess.run(["cc", *flags, "value.c", "-o", lib], cwd=work, check=True)

    (work / "main.pas").write_text("program Demo; uses Binding; begin Writeln(GetAnswer) end.")
    unit = work / "binding.pas"
    # Also resolve a C++ caller through the library requested by Pascal.
    (work / "bridge.cpp").write_text("""
extern "C" int answer();
extern "C" int bridge() { return answer(); }
""")
    for flags, symbol in (([], "answer"), (["--separate"], "answer"), (["--separate", "bridge.cpp"], "bridge")):
        cmd = [compiler, "--cache", *flags, "-Fl.", "-Wl,-rpath," + ("@loader_path" if macos else "$ORIGIN"),
               "main.pas", "-o", "app"]
        # Change only a directive. The IR and object code are identical.
        for name, answer in (("libfirst", "25\n"), ("second", "42\n")):
            unit.write_text(f"""unit Binding;
interface
type TMarker = LongInt;
{{$if SizeOf(TMarker) = 4}}
  {{$linklib '{name}'}}
{{$else}}
  {{$linklib missing}}
{{$endif}}
function GetAnswer: Integer; cdecl; external name '{symbol}';
implementation
end.
""")
            subprocess.run(cmd, cwd=work, check=True)
            assert subprocess.check_output([work / "app"], cwd=work, text=True) == answer
        # The unchanged source graph must still supply libraries for a fresh link.
        (work / "app").unlink()
        subprocess.run(cmd, cwd=work, check=True)
        assert subprocess.check_output([work / "app"], cwd=work, text=True) == "42\n"


@only(macos)
def test_pascal_link_framework(compiler, work):
    check(compiler, work, """
program Framework;
{$linkframework CoreFoundation}
function CFStringGetTypeID: NativeUInt; cdecl; external;
begin Writeln(CFStringGetTypeID <> 0) end.
""", "TRUE\n")


def test_external_index(compiler, work):
    source = """
program NativeImports;
const Base = 40;
function ReadValue(N: LongInt): LongInt; cdecl; external 'provider' index Base + 2;
function Original(N: LongInt): LongInt; cdecl; external 'provider' index 0;
begin WriteLn(ReadValue(5), ' ', Original(6)) end.
"""
    files = {"provider.c": """
int index_42(int n) { return n+37; }
int Original(int n) { return n-2; }
"""}
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "42 4\n", flags=(*flags, "provider.c"), files=files)
    unresolved = subprocess.run([compiler, "main.pas"], cwd=work, text=True, capture_output=True)
    assert unresolved.returncode != 0 and "index_42" in unresolved.stderr, unresolved


def test_shared_import_label(compiler, work):
    source = """
program SharedImport;
{$mode objfpc}{$H+}
function AsText: PAnsiChar; cdecl; external name 'get_name';
function AsPointer: Pointer; cdecl; external name 'get_name';
begin
  WriteLn(AsText(), ' ', AsText() = AsPointer())
end.
"""
    files = {"name.c": 'const char *get_name(void) { return "hello"; }\n'}
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "hello TRUE\n", flags=(*flags, "name.c"), files=files)
