from pathlib import Path

from pascal.support import check, reject
from separate_support import macos, only


@only(macos)
def test_objc_messages(compiler, work):
    source = """
program Messages;
{$mode objfpc}{$modeswitch objectivec1}
type
  TBase = objcclass external name 'NSObject'
    class function alloc: id; message 'alloc';
    procedure release; message 'release';
  end;
  TNumber = objcclass external name 'NSNumber' (TBase)
    class function make(N: Double): TNumber; message 'numberWithDouble:';
    function value: Double; message 'doubleValue';
  end;
  TText = objcclass external name 'NSString' (TBase)
    function init(S: PAnsiChar): id; message 'initWithUTF8String:';
    function length: PtrUInt; message 'length';
    function at(I: PtrUInt): Word; message 'characterAtIndex:';
  end;
function Len(S: TText): PtrUInt;
begin Result := S.length end;
var S: TText; P: id;
begin
  S := TText.alloc;
  S := S.init('hi');
  P := S;
  WriteLn(Len(P), ' ', S.at(1));
  S.release;
  S := nil;
  WriteLn(S.length, ' ', TNumber.make(1.25).value = 1.25)
end.
"""
    for mode in [(), ("--separate",)]:
        check(compiler, work, source, "2 105\n0 TRUE\n",
              flags=(*mode, "-lobjc", "-framework", "Foundation"))


@only(macos)
def test_objc_selector(compiler, work):
    reject(compiler, work, """
program BadSelector;
{$mode objfpc}{$modeswitch objectivec1}
type NSString = objcclass external
  function at(Index: PtrUInt): Word; message 'characterAtIndex';
end;
begin end.
""", "selector does not match")


@only(macos)
def test_darwin_paths(compiler, work):
    package = Path(__file__).resolve().parents[2] / "packages" / "darwin"
    check(compiler, work, """
program NativePaths;
{$mode objfpc}{$modeswitch objectivec1}
uses MacOSAll, CocoaAll;
function Absolute(S: NSString): Boolean;
begin
  Result := (S.length > 0) and (S.characterAtIndex(0) = Ord('/'))
end;
var
  Paths: NSArray;
  URL: CFURLRef;
  Path: CFStringRef;
  Buffer: array[0..4095] of AnsiChar;
begin
  Paths := NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, True);
  if Paths.count = 0 then Halt(1);
  WriteLn(Absolute(Paths.objectAtIndex(0)));
  URL := CFBundleCopyBundleURL(CFBundleGetMainBundle());
  Path := CFURLCopyFileSystemPath(URL, kCFURLPOSIXPathStyle);
  if not CFStringGetCString(Path, @Buffer[0], SizeOf(Buffer), kCFStringEncodingUTF8) then Halt(2);
  WriteLn(Buffer[0] = '/');
  CFRelease(Path);
  CFRelease(URL);
  URL := CFBundleCopyExecutableURL(CFBundleGetMainBundle());
  Path := CFURLCopyFileSystemPath(URL, kCFURLPOSIXPathStyle);
  WriteLn(CFStringGetLength(Path) > 0);
  CFRelease(Path);
  CFRelease(URL)
end.
""", "TRUE\nTRUE\nTRUE\n", flags=(f"-Fu{package}", "-lobjc", "-framework", "Cocoa",
                           "-framework", "CoreFoundation"))
